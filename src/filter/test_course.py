import math
import subprocess
import unittest


def course(name, samples, seeds=1):
    result = subprocess.run(
        ["build/host/chair-loop-t4", "--course", str(len(samples.splitlines())), str(seeds), name],
        input=samples, text=True, capture_output=True,
    )
    if result.returncode:
        raise AssertionError(result.stderr.strip())
    return [tuple(map(float, line.split())) for line in result.stdout.splitlines()]


class DoorwayTest(unittest.TestCase):
    def test_clearance_and_wobble(self):
        # Vary steering only after the chair has come to rest.
        straight = "0\n" * 1100 + "1\n-1\n"
        wide = course("doorway", straight)
        narrow = course("doorway-narrow", straight, seeds=64)
        self.assertEqual([row[0] for row in wide], [0, 1, 2])
        self.assertEqual([row[0] for row in narrow], [0, 1, 2])
        for _, hits, passes, clearance, wobble in wide:
            self.assertEqual((hits, passes), (0, 1))
            self.assertAlmostEqual(clearance, 60, places=2)
            self.assertAlmostEqual(wobble, 0, places=6)
        for _, hits, passes, clearance, _ in narrow:
            self.assertGreater(hits, 0)
            self.assertGreater(passes, 0)
            self.assertLess(passes, 64)
            self.assertEqual(clearance, 0)

        wave = "".join(f"{math.sin(2 * math.pi * 6 * i / 100)}\n" for i in range(900))
        moving = course("doorway", wave)
        self.assertGreater(moving[0][4], 0)
        self.assertLess(moving[1][4], moving[0][4])


if __name__ == "__main__":
    unittest.main()
