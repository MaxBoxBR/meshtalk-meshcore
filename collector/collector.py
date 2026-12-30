"""Local, single-tracker collector. Acknowledge only after a durable SQLite commit."""
import base64
import hashlib
import hmac
import json
import mimetypes
import os
import re
import sqlite3
import struct
import time
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Thread


def hex_value(value, length):
    if not isinstance(value, str) or len(value) != length * 2:
        raise ValueError("invalid hexadecimal field")
    raw = bytes.fromhex(value)
    if len(raw) != length:
        raise ValueError("invalid hexadecimal field")
    return raw


def validate(payload, expected_sender):
    sender = hex_value(payload["sender"], 32).hex().upper()
    if sender != expected_sender:
        raise ValueError("unauthorized sender")
    records = payload["records"]
    if not isinstance(records, list) or not 1 <= len(records) <= 6:
        raise ValueError("invalid batch size")
    raw = bytearray((0xE1, 1, len(records)))
    rows = []
    for record in records:
        key = hex_value(record["id"], 8)
        kind = record["kind"]
        ts, lat, lon = (record[k] for k in ("timestamp", "latitude_e6", "longitude_e6"))
        fix = record["has_fix"]
        if kind not in ("position", "sos") or type(fix) is not bool or any(type(x) is not int for x in (ts, lat, lon)):
            raise ValueError("invalid record")
        if fix:
            if not 1700000000 <= ts <= 0xFFFFFFFF or not -90000000 <= lat <= 90000000 or not -180000000 <= lon <= 180000000:
                raise ValueError("invalid position")
        elif kind != "sos" or (ts, lat, lon) != (0, 0, 0):
            raise ValueError("invalid non-GPS record")
        raw.extend(struct.pack("<8sIiiBB", key, ts, lat, lon, 1 if kind == "position" else 2, int(fix)))
        rows.append((sender, key.hex().upper(), kind, ts, lat, lon, int(fix)))
    token = hashlib.sha256(raw).hexdigest()[:32].upper()
    if hex_value(payload["batch"], 16).hex().upper() != token:
        raise ValueError("batch checksum mismatch")
    return token, rows


def connect_db(path):
    db = sqlite3.connect(path, timeout=10)
    db.execute("PRAGMA journal_mode=WAL")
    db.execute("PRAGMA synchronous=FULL")
    db.execute("""CREATE TABLE IF NOT EXISTS records (
      sender TEXT NOT NULL, id TEXT NOT NULL, kind TEXT NOT NULL,
      timestamp INTEGER NOT NULL, latitude INTEGER NOT NULL, longitude INTEGER NOT NULL,
      has_fix INTEGER NOT NULL, received INTEGER NOT NULL, PRIMARY KEY(sender,id))""")
    return db


def store_batch(db, rows):
    new_sos = []
    with db:  # rollback on any conflicting ID or write error
        for row in rows:
            existing = db.execute("SELECT sender,id,kind,timestamp,latitude,longitude,has_fix FROM records WHERE sender=? AND id=?", row[:2]).fetchone()
            if existing:
                if existing != row:
                    raise ValueError("record ID was reused with different data")
                continue
            db.execute("INSERT INTO records VALUES (?,?,?,?,?,?,?,?)", (*row, int(time.time())))
            if row[2] == "sos":
                new_sos.append(row[1])
    return new_sos


def iso(timestamp):
    return datetime.fromtimestamp(timestamp, timezone.utc).isoformat()


def route(db, sender, hours=24):
    # Use the original GPS time, never the MQTT arrival time.
    return [dict(id=row[0], timestamp=row[1], latitude=row[2] / 1e6, longitude=row[3] / 1e6, kind=row[4])
            for row in db.execute("SELECT id,timestamp,latitude,longitude,kind FROM records WHERE sender=? AND has_fix=1 AND timestamp>=? ORDER BY timestamp,id", (sender, int(time.time()) - hours * 3600))]


def state(db, sender):
    last = db.execute("SELECT timestamp,latitude,longitude FROM records WHERE sender=? AND has_fix=1 ORDER BY timestamp DESC,id DESC LIMIT 1", (sender,)).fetchone()
    sos = db.execute("SELECT id,received,timestamp,latitude,longitude,has_fix FROM records WHERE sender=? AND kind='sos' ORDER BY received DESC,rowid DESC LIMIT 1", (sender,)).fetchone()
    count = db.execute("SELECT COUNT(*) FROM records WHERE sender=?", (sender,)).fetchone()[0]
    sos_count = db.execute("SELECT COUNT(*) FROM records WHERE sender=? AND kind='sos'", (sender,)).fetchone()[0]
    return last, sos, count, sos_count


ROUTE_HTML = """<!doctype html><html lang=pt-BR><meta charset=utf-8><meta name=viewport content="width=device-width,initial-scale=1"><title>Trajeto T1000-E</title><style>body{font:16px system-ui;color:#e5edf7;background:#101b25;margin:24px}svg{width:100%;height:65vh;background:#203342;border-radius:12px}button{margin:4px;padding:8px}a{color:#8edbcc}#info{margin:12px 0}</style><h1>Trajeto T1000-E</h1><button onclick="load(24)">24 h</button><button onclick="load(168)">7 dias</button><a id=download href="/route.geojson">GeoJSON</a><p id=info></p><svg id=map viewBox="0 0 800 480" aria-label="Trajeto GPS sem mapa externo"></svg><p>Projeção local do trajeto, sem mapas externos. Verde: início; azul: última posição; vermelho: SOS com GPS.</p><script>async function load(h){const r=await fetch('/route.json?hours='+h);if(!r.ok)return;const pts=await r.json();download.href='/route.geojson?hours='+h;const svg=document.getElementById('map');svg.replaceChildren();if(!pts.length){info.textContent='Nenhum ponto registrado no período';return}const lat0=pts[0].latitude, lon0=pts[0].longitude, c=Math.cos(lat0*Math.PI/180);const p=pts.map(x=>[(x.longitude-lon0)*c,(x.latitude-lat0)]);let minx=Math.min(...p.map(x=>x[0])),maxx=Math.max(...p.map(x=>x[0])),miny=Math.min(...p.map(x=>x[1])),maxy=Math.max(...p.map(x=>x[1]));let scale=Math.min(740/Math.max(maxx-minx,0.00001),420/Math.max(maxy-miny,0.00001));let xy=p.map(([x,y])=>[400+(x-(minx+maxx)/2)*scale,240-(y-(miny+maxy)/2)*scale]);function el(tag,attrs){let n=document.createElementNS('http://www.w3.org/2000/svg',tag);for(let [k,v] of Object.entries(attrs))n.setAttribute(k,v);svg.append(n);return n}el('polyline',{points:xy.map(x=>x.join(',')).join(' '),fill:'none',stroke:'#82dec8','stroke-width':2});for(let i=0;i<pts.length;i++){if(i===0||i===pts.length-1||pts[i].kind==='sos'){let n=el('circle',{cx:xy[i][0],cy:xy[i][1],r:6,fill:pts[i].kind==='sos'?'#ff6565':i===0?'#88e273':'#74b6ff'});let title=document.createElementNS('http://www.w3.org/2000/svg','title');title.textContent=new Date(pts[i].timestamp*1000).toLocaleString('pt-BR');n.append(title)}}info.textContent=pts.length+' pontos · '+new Date(pts[0].timestamp*1000).toLocaleString('pt-BR')+' — '+new Date(pts.at(-1).timestamp*1000).toLocaleString('pt-BR')}load(24)</script></html>"""


def start_http(path, sender, username, password, port):
    credentials = "Basic " + base64.b64encode(f"{username}:{password}".encode()).decode()

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if not hmac.compare_digest(self.headers.get("Authorization", ""), credentials):
                self.send_response(401)
                self.send_header("WWW-Authenticate", 'Basic realm="MeshTalk local"')
                self.end_headers()
                return
            from urllib.parse import urlsplit, parse_qs, unquote
            url = urlsplit(self.path)
            if url.path.startswith('/maps/'):
                root = (path.parent / 'maps').resolve()
                relative = unquote(url.path[len('/maps/'):])
                asset = (root / relative).resolve()
                if not asset.is_relative_to(root) or not asset.is_file() or asset.suffix not in ('.pmtiles', '.pbf', '.png', '.json', '.js', '.css'):
                    self.send_error(404)
                    return
                size = asset.stat().st_size
                start, end = 0, size - 1
                requested = self.headers.get('Range')
                if requested:
                    match = re.fullmatch(r'bytes=(\d+)-(\d*)', requested)
                    if not match or int(match[1]) >= size or (match[2] and int(match[2]) < int(match[1])):
                        self.send_response(416)
                        self.send_header('Content-Range', f'bytes */{size}')
                        self.end_headers()
                        return
                    start = int(match[1])
                    end = min(end, int(match[2])) if match[2] else end
                elif asset.suffix == '.pmtiles':
                    self.send_error(400, 'Range required')
                    return
                self.send_response(206 if requested else 200)
                self.send_header('Accept-Ranges', 'bytes')
                self.send_header('Content-Type', mimetypes.guess_type(asset.name)[0] or 'application/octet-stream')
                self.send_header('Content-Length', str(end - start + 1))
                self.send_header('Cache-Control', 'private, max-age=3600')
                if requested:
                    self.send_header('Content-Range', f'bytes {start}-{end}/{size}')
                self.end_headers()
                with asset.open('rb') as stream:
                    stream.seek(start)
                    remaining = end - start + 1
                    while remaining:
                        chunk = stream.read(min(remaining, 65536))
                        if not chunk:
                            break
                        self.wfile.write(chunk)
                        remaining -= len(chunk)
                return
            if url.path == "/" and (path.parent / "maps" / "carcara-SP.pmtiles").is_file():
                body, content_type = Path(__file__).with_name("map.html").read_text(encoding="utf-8"), "text/html; charset=utf-8"
            elif url.path in ("/", "/offline"):
                body, content_type = ROUTE_HTML, "text/html; charset=utf-8"
            elif url.path in ("/route.json", "/route.geojson"):
                try:
                    hours = min(168, max(1, int(parse_qs(url.query).get("hours", [24])[0])))
                except ValueError:
                    hours = 24
                with connect_db(path) as db:
                    points = route(db, sender, hours)
                if url.path.endswith("geojson"):
                    body = json.dumps({"type": "FeatureCollection", "features": [
                        {"type": "Feature", "geometry": {"type": "Point", "coordinates": [p["longitude"], p["latitude"]]},
                         "properties": {"id": p["id"], "timestamp": iso(p["timestamp"]), "kind": p["kind"]}} for p in points]})
                else:
                    body = json.dumps(points)
                content_type = "application/json"
            else:
                self.send_error(404)
                return
            body = body.encode()
            self.send_response(200)
            self.send_header("Content-Type", content_type)
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    server = ThreadingHTTPServer(("0.0.0.0", port), Handler)
    Thread(target=server.serve_forever, daemon=True).start()
    return server


def main():
    import paho.mqtt.client as mqtt

    sender = hex_value(os.environ["TRACK_PUBLIC_KEY"], 32).hex().upper()
    base = f"meshtalk/track/{sender}"
    device_id = "meshtalk_t1000_" + sender[:12].lower()
    path = Path(os.environ.get("TRACK_DB", "/data/track.sqlite3"))
    path.parent.mkdir(parents=True, exist_ok=True)
    db = connect_db(path)
    host = os.environ["MQTT_HOST"]
    import ipaddress
    address = ipaddress.IPv4Address(host)
    if not any(address in ipaddress.IPv4Network(net) for net in ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16")):
        raise ValueError("MQTT_HOST must be a private IPv4 address")
    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=device_id + "_collector")
    client.username_pw_set(os.environ["MQTT_USER"], os.environ["MQTT_PASSWORD"])
    client.will_set(base + "/collector", "offline", qos=1, retain=True)

    def publish(topic, value, retain=True):
        return client.publish(topic, json.dumps(value) if not isinstance(value, str) else value, qos=1, retain=retain)

    def discovery():
        device = {"identifiers": [device_id], "name": "MeshTalk T1000-E", "manufacturer": "MeshTalk", "model": "T1000-E"}
        configs = {
            ("device_tracker", "gps"): {"name": "Posição GPS", "source_type": "gps", "json_attributes_topic": base + "/location"},
            ("sensor", "last_fix"): {"name": "Último GPS", "device_class": "timestamp", "state_topic": base + "/last_fix"},
            ("sensor", "last_sos"): {"name": "Último SOS recebido", "device_class": "timestamp", "state_topic": base + "/last_sos"},
            ("sensor", "records"): {"name": "Registros armazenados", "state_topic": base + "/count"},
            ("sensor", "sos_count"): {"name": "Total de SOS", "state_topic": base + "/sos_count"},
        }
        for (component, key), config in configs.items():
            config.update(unique_id=f"{device_id}_{key}", device=device, availability_topic=base + "/collector")
            publish(f"homeassistant/{component}/{device_id}/{key}/config", config)

    def publish_state():
        last, sos, count, sos_count = state(db, sender)
        if last:
            publish(base + "/location", {"latitude": last[1] / 1e6, "longitude": last[2] / 1e6, "recorded_at": iso(last[0])})
            publish(base + "/last_fix", iso(last[0]))
        if sos:
            publish(base + "/last_sos", iso(sos[1]))
        publish(base + "/count", str(count))
        publish(base + "/sos_count", str(sos_count))

    def on_connect(client, userdata, flags, reason, properties):
        if reason.is_failure:
            print(f"MQTT connection refused: {reason}", flush=True)
            return
        print("MQTT connected; subscribing to tracker", flush=True)
        client.subscribe(base + "/ingest", qos=1)
        discovery()
        publish_state()
        publish(base + "/collector", "online")

    def on_message(client, userdata, message):
        if message.topic != base + "/ingest" or len(message.payload) > 4096:
            return
        try:
            token, rows = validate(json.loads(message.payload), sender)
            new_sos = store_batch(db, rows)
            publish_state()
            for record_id in new_sos:
                publish(base + "/sos_event", {"id": record_id, "received": iso(int(time.time()))}, retain=False)
            publish(base + "/ack", token, retain=False)
            print(f"Stored {len(rows)} record(s); new SOS: {len(new_sos)}", flush=True)
        except (ValueError, KeyError, TypeError, sqlite3.Error, struct.error) as exc:
            print(f"Rejected batch: {type(exc).__name__}", flush=True)

    client.on_connect = on_connect
    client.on_message = on_message
    if os.environ.get("TRACK_HTTP_USER") and os.environ.get("TRACK_HTTP_PASSWORD"):
        start_http(path, sender, os.environ["TRACK_HTTP_USER"], os.environ["TRACK_HTTP_PASSWORD"], 8091)
    client.connect(host, int(os.environ.get("MQTT_PORT", "1883")), 60)
    print("Collector running locally", flush=True)
    client.loop_forever()


if __name__ == "__main__":
    main()
