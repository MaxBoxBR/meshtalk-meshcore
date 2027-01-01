"""Create a source-only distribution. Never recursively archive a working checkout."""
import hashlib
from pathlib import Path
import re
import zipfile

ROOT = Path(__file__).resolve().parent
FILES = """
.gitattributes .gitignore .github/workflows/check.yml
LICENSE UPSTREAM README.md README.en.md SECURITY.md CONTRIBUTING.md CHANGELOG.md
prepare.py test_prepare.py platformio.template.ini meshcore.patch package.py
home-assistant/termica/README.md home-assistant/termica/painel.yaml home-assistant/termica/sensores.yaml
home-assistant/sos.yaml home-assistant/alerta-chip.yaml docs/INSTALACAO.md docs/OPERACAO.md docs/SERVIDOR.md
overlay/src/helpers/TrackProtocol.h
overlay/variants/heltec_tracker/LocalMonitor.cpp
overlay/variants/heltec_tracker/LocalMonitor.h
overlay/variants/heltec_tracker/TrackerOta.inc
overlay/variants/heltec_tracker/TrackerMqtt.inc
overlay/variants/t1000-e/TrackJournal.cpp
overlay/variants/t1000-e/TrackJournal.h
collector/.env.example collector/.dockerignore collector/compose.yaml collector/Dockerfile
collector/collector.py collector/test_collector.py collector/test_http.py collector/map.html collector/maps-sp.sh
""".split()


def package():
    folder = ROOT / "output"
    folder.mkdir(exist_ok=True)
    target = folder / "meshtalk-meshcore-source.zip"
    entries = {}
    for name in sorted(FILES):
        path = ROOT / name
        if not path.resolve().is_relative_to(ROOT) or path.is_symlink():
            raise ValueError(f"Unexpected path: {name}")
        data = path.read_bytes().replace(b"\r\n", b"\n")
        source = data.decode("utf-8").replace("192.168.0.0/16", "PRIVATE_NETWORK")
        if re.search(r"(?i)(?:[a-f0-9]{64}|[a-z]:[\\/]users[\\/]|/home/[a-z0-9._-]+/|-----BEGIN [A-Z ]*PRIVATE KEY-----|192\.168\.\d+\.\d+)", source):
            raise ValueError(f"Review identifiers or local addresses: {name}")
        if name == "collector/.env.example":
            for line in source.splitlines():
                if line and not line.startswith("#") and line.split("=")[0] not in ("TRACK_BIND_IP", "MQTT_PORT"):
                    if not line.endswith("="):
                        raise ValueError("Example must not contain installation data")
        entries[name] = data
    with zipfile.ZipFile(target, "w") as archive:
        for name, data in entries.items():
            info = zipfile.ZipInfo(name)
            info.external_attr = 0o100644 << 16
            info.create_system = 3
            archive.writestr(info, data, compress_type=zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(target) as archive:
        if archive.testzip() or set(archive.namelist()) != set(FILES):
            raise ValueError("Invalid ZIP")
    checksum = hashlib.sha256(target.read_bytes()).hexdigest()
    target.with_suffix(".zip.sha256").write_text(f"{checksum}  {target.name}\n", encoding="ascii")
    print(f"{target.name}: {len(entries)} files, SHA-256 {checksum}")


if __name__ == "__main__":
    package()
