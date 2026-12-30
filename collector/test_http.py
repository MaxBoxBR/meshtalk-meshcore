"""Test the same HTTP paths used by the map, without requiring a broker."""
import base64
from pathlib import Path
import tempfile
import unittest
from urllib.error import HTTPError
from urllib.request import Request, urlopen

from collector import connect_db, start_http


class MapTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        db = Path(tmp.name) / "track.sqlite3"
        connect_db(db).close()
        self.maps = db.parent / "maps"
        self.maps.mkdir()
        self.server = start_http(db, "AB" * 32, "test", "unit", 0)
        self.addCleanup(self.server.server_close)
        self.addCleanup(self.server.shutdown)

    def get(self, path, auth=True, **headers):
        if auth:
            headers["Authorization"] = "Basic " + base64.b64encode(b"test:unit").decode()
        return urlopen(Request(f"http://127.0.0.1:{self.server.server_port}{path}", headers=headers), timeout=5)

    def test_offline_and_auth(self):
        with self.get("/") as response:
            self.assertIn(b"<svg", response.read())
        for url in ["/", "/route.json", "/maps/test.js"]:
            with self.assertRaises(HTTPError) as caught:
                self.get(url, auth=False)
            self.assertEqual(caught.exception.code, 401)

    def test_range_and_traversal(self):
        (self.maps / "carcara-SP.pmtiles").write_bytes(b"abcdefgh")
        with self.get("/") as response:
            self.assertIn(b"maplibre-gl.js", response.read())
        with self.get("/maps/carcara-SP.pmtiles", Range="bytes=2-4") as response:
            self.assertEqual(response.status, 206)
            self.assertEqual(response.headers["Content-Range"], "bytes 2-4/8")
            self.assertEqual(response.read(), b"cde")
        (self.maps.parent / "private.json").write_text("{}")
        for url, status in [("/maps/%2e%2e/private.json", 404), ("/maps/carcara-SP.pmtiles", 416)]:
            with self.assertRaises(HTTPError) as caught:
                self.get(url, Range="bytes=10-")
            self.assertEqual(caught.exception.code, status)
