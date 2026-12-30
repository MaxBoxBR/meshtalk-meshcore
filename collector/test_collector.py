import hashlib
import struct
import tempfile
import time
import unittest
from pathlib import Path

from collector import connect_db, route, state, store_batch, validate


KEY = "12" * 32


def batch(records):
    data = bytearray((0xE1, 1, len(records)))
    for record in records:
        data.extend(struct.pack("<8sIiiBB", bytes.fromhex(record["id"]), record["timestamp"],
                                record["latitude_e6"], record["longitude_e6"],
                                2 if record["kind"] == "sos" else 1, record["has_fix"]))
    return {"sender": KEY, "batch": hashlib.sha256(data).hexdigest()[:32], "records": records}


def point(id_, timestamp, kind="position", fix=True):
    return {"id": id_ * 8, "timestamp": timestamp if fix else 0, "kind": kind,
            "latitude_e6": -23123456 if fix else 0, "longitude_e6": -47123456 if fix else 0, "has_fix": fix}


class CollectorTest(unittest.TestCase):
    def test_retry_restart_and_out_of_order(self):
        now = int(time.time())
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "test.sqlite3"
            first = batch([point("11", now), point("22", now - 60, "sos")])
            with connect_db(path) as db:
                _, rows = validate(first, KEY)
                self.assertEqual(store_batch(db, rows), ["22" * 8])
            db.close()
            with connect_db(path) as db:
                self.assertEqual(store_batch(db, rows), [])
                _, earlier = validate(batch([point("33", now - 120)]), KEY)
                store_batch(db, earlier)
                last, sos, count, sos_count = state(db, KEY)
                self.assertEqual((last[0], count, sos_count), (now, 3, 1))
                self.assertEqual([p["timestamp"] for p in route(db, KEY)], [now-120, now-60, now])
            db.close()

    def test_sos_without_fix_and_invalid_batch(self):
        payload = batch([point("44", 0, "sos", False)])
        _, rows = validate(payload, KEY)
        self.assertEqual(rows[0][-1], 0)
        payload["batch"] = "00" * 16
        with self.assertRaises(ValueError):
            validate(payload, KEY)
        payload = batch([point("44", 0, "sos", False)])
        with self.assertRaises(ValueError):
            validate(payload, "AB" * 32)

    def test_conflict_rolls_back_entire_batch(self):
        now = int(time.time())
        with tempfile.TemporaryDirectory() as tmp:
            db = connect_db(Path(tmp) / "test.sqlite3")
            _, rows = validate(batch([point("11", now)]), KEY)
            store_batch(db, rows)
            _, conflict = validate(batch([point("22", now), point("11", now-60)]), KEY)
            with self.assertRaises(ValueError):
                store_batch(db, conflict)
            self.assertEqual(state(db, KEY)[2], 1)
            db.close()


if __name__ == "__main__":
    unittest.main()
