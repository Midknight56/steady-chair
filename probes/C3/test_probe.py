import math
import unittest
from pathlib import Path

from probe import arm_subject_count, peak_hz, read_finger


class ProbeTest(unittest.TestCase):
    def test_known_peak(self):
        rate = 100
        samples = [
            2 + math.sin(math.tau * 6 * i / rate) for i in range(400)
        ]
        self.assertAlmostEqual(peak_hz(samples, rate), 6)

    def test_physionet_record(self):
        path = Path(__file__).parent / "data" / "v4rof.rit"
        samples = read_finger(path)
        self.assertGreater(len(samples), 5000)
        self.assertEqual(samples[:2], [-0.18, -0.176])
        self.assertTrue(3 <= peak_hz(samples, 100) <= 12)


    def test_zenodo_record(self):
        path = Path(__file__).parent / "data" / "database.mat"
        self.assertEqual(arm_subject_count(path), 37)


if __name__ == "__main__":
    unittest.main()
