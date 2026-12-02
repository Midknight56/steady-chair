import json
import math
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest
from urllib.error import HTTPError
from urllib.parse import urlencode
from urllib.request import Request, urlopen

import clinic


ROOT = Path(__file__).resolve().parents[2]
TOOL = ROOT / "build/host/chair-clinic-tool"


def sample():
    for tick in range(6000):
        time = tick / 200
        x = 0.2 * math.sin(math.tau * 6 * time) + 0.1 * math.sin(math.tau * time)
        yield f"{tick} {x:.8f} 0.3\n"


class T7(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.trace = clinic.read_trace(sample())
        cls.spectrum = clinic.spectrum(cls.trace)

    def test_spectrum_and_fit(self):
        self.assertEqual(len(self.trace), 6000)
        self.assertAlmostEqual(max(self.spectrum, key=lambda row: row[1])[0], 6)
        with self.assertRaises(ValueError):
            clinic.read_trace(list(sample())[:-1])
        broken = list(sample())
        broken[100] = "101 nan 0.3\n"
        with self.assertRaises(ValueError):
            clinic.read_trace(broken)
        with self.assertRaises(ValueError):
            clinic.read_trace(list(sample()) + ["6000 0 0"])

    def test_bad_model_output_and_profile_limits(self):
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / "approved.json"
            flow = clinic.Proposals(dest)
            normal = clinic.model(self.spectrum)
            pending = flow.propose("room", self.spectrum)
            self.assertFalse(dest.exists())
            for bad in (
                "broken JSON", "[]", '{"kind":1,"kind":1}',
                json.dumps(dict(json.loads(normal), max_speed_mps=30)),
                json.dumps(dict(json.loads(normal), tremor_max_hz=1000)),
                json.dumps(dict(json.loads(normal), tremor_min_hz=10, tremor_max_hz=5)),
                json.dumps(dict(json.loads(normal), adaptation_gain=True)),
                json.dumps(dict(json.loads(normal), adaptation_gain=float("nan"))),
            ):
                with self.subTest(bad=bad), self.assertRaises(ValueError):
                    flow.propose("room", self.spectrum, lambda _: bad)
            with self.assertRaises(ValueError):
                flow.approve(pending.revision)
            self.assertFalse(dest.exists())
            with self.assertRaises(ValueError):
                flow.propose("race", self.spectrum)
            room = flow.propose("room", self.spectrum)
            self.assertAlmostEqual(room.settings["max_speed_mps"], 0.4)
            travel = flow.propose("travel", self.spectrum)
            self.assertAlmostEqual(travel.settings["max_speed_mps"], 0.8)
            with self.assertRaises(ValueError):
                flow.approve(room.revision)
            self.assertFalse(dest.exists())
            flow.approve(travel.revision)
            self.assertEqual(json.loads(dest.read_text()), dict(travel.settings))
            self.assertEqual(dest.stat().st_mode & 0o777, 0o600)
            with self.assertRaises(ValueError):
                flow.approve(travel.revision)

    def test_clinic_page_and_approval(self):
        with tempfile.TemporaryDirectory(dir="/tmp") as tmp:
            root = Path(tmp)
            trace = root / "trace.txt"
            trace.write_text("".join(sample()))
            state = root / "state.json"
            state.write_text(json.dumps({
                "seq": 37, "speed_mps": -0.5, "turn_radps": 0.1, "valid_ms": 100,
                "braked": 0, "reason": 0, "veto_level": 1, "veto_reason": 3,
                "sensor_tick": 9, "sensor_time_ns": 45000000, "drop_left_m": 0.8,
                "drop_right_m": 0.9, "pitch_rad": 0.1, "roll_rad": 0,
                "left_mps": -0.6, "right_mps": -0.4,
            }))
            approved = root / "approved.json"
            with subprocess.Popen(
                ["python3", "-B", str(ROOT / "src/clinic/clinic.py"), "--port", "0",
                 "--trace", str(trace), "--state", str(state), "--approved", str(approved)],
                stdout=subprocess.PIPE, text=True,
            ) as server:
                try:
                    url = server.stdout.readline().strip()
                    self.assertTrue(url.startswith("http://127.0.0.1:"))

                    def page():
                        with urlopen(url, timeout=5) as response:
                            return response.read().decode()

                    def post(action, **fields):
                        request = Request(url + action, urlencode(fields).encode())
                        with urlopen(request, timeout=5) as response:
                            return response.read().decode()

                    before = page()
                    for marker in ("Joystick spectrum", "6.0 Hz", "30 second fit",
                                   "6,000 readings at 200 Hz",
                                   "Room", "Travel", "Measured drive report",
                                   "57.08 / 31.17", "Stop distance", "0.330 m",
                                   "World tick 9", "Chair time", "Drop ahead",
                                   "research prototype, not a medical device"):
                        self.assertTrue(marker in before, f"Clinic page is missing {marker!r}")
                    token = re.search(r'name="token" value="([^"]+)"', before)[1]
                    with self.assertRaises(HTTPError) as rejected:
                        post("propose", token="wrong", profile="room")
                    self.assertEqual(rejected.exception.code, 403)
                    review = post("propose", token=token, profile="room")
                    self.assertIn("Approve these settings", review)
                    self.assertIn("Filtered steering amplitude", review)
                    for marker in ("6,000 readings at 200 Hz", "Reading rate"):
                        self.assertTrue(marker in review, f"Clinic review is missing {marker!r}")
                    filtered = re.search(r"Filtered steering amplitude at peak</td><td>([0-9.]+)", review)
                    self.assertLess(float(filtered[1]), 0.2)
                    self.assertFalse(approved.exists())
                    revision = re.search(r'name="revision" value="([^"]+)"', review)[1]
                    self.assertIn("Settings approved", post("approve", token=token, revision=revision))
                    settings = json.loads(approved.read_text())
                    self.assertEqual(settings["sample_hz"], 200)
                    self.assertEqual(settings["max_speed_mps"], 0.4)
                    self.assertEqual(settings["valid_ms"], 100)
                    self.assertEqual(settings["kind"], 2)
                    self.assertIn("0.330", subprocess.check_output(
                        [TOOL, "stop", "-0.6", "0.10", "2.0", "0.18"], text=True))
                finally:
                    server.terminate()
                    server.wait(timeout=5)


if __name__ == "__main__":
    if sys.argv[1:] == ["--sample"]:
        sys.stdout.writelines(sample())
    else:
        unittest.main(verbosity=2)
