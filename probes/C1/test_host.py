import io
import unittest

from host import ReplyCapture, joystick_packet


class HostTests(unittest.TestCase):
    def test_joystick_packet_has_sequence_and_signed_pair(self):
        self.assertEqual(joystick_packet(1), b"J 1 -999 997")
        self.assertEqual(joystick_packet(1001), b"J 1001 1 -2")

    def test_capture_records_timestamp_and_counts_unique_cycles(self):
        output = io.StringIO()
        capture = ReplyCapture(4, output)
        capture.record(b"R 3 15000000 3 -1988")
        capture.record(b"R 1 5000000 1 -1996")
        capture.record(b"R 3 15000000 3 -1988")
        self.assertEqual(capture.received, 2)
        self.assertEqual(capture.duplicates, 1)
        self.assertEqual(
            output.getvalue(),
            "3\t15000000\t3\t-1988\n1\t5000000\t1\t-1996\n3\t15000000\t3\t-1988\n",
        )
        capture.check()

    def test_capture_rejects_invalid_replies(self):
        capture = ReplyCapture(4, io.StringIO())
        for invalid in (
            b"R 0 5000000 1 -1996",
            b"R 5 5000000 1 -1996",
            b"R 1 5000000 5 -1996",
            b"R 1 5000000 1 0",
            b"R 1 0 1 -1996",
            b"bad data",
        ):
            capture.record(invalid)
        self.assertEqual(capture.invalid, 6)
        self.assertEqual(capture.received, 0)
        with self.assertRaisesRegex(ValueError, "invalid"):
            capture.check()

    def test_capture_detects_time_and_input_moving_backwards(self):
        for second, message in (
            (b"R 2 4000000 3 -1988", "timestamp"),
            (b"R 2 6000000 1 -1996", "sequence"),
        ):
            with self.subTest(message=message):
                capture = ReplyCapture(4, io.StringIO())
                capture.record(b"R 1 5000000 2 -1992")
                capture.record(second)
                with self.assertRaisesRegex(ValueError, message):
                    capture.check()


if __name__ == "__main__":
    unittest.main()
