"""Send a fixed joystick stream and record replies in arrival order."""

import argparse
import select
import socket
import time


def joystick(sequence):
    return sequence % 2001 - 1000, 1000 - (sequence * 3) % 2001


def joystick_packet(sequence):
    x, y = joystick(sequence)
    return f"J {sequence} {x} {y}".encode("ascii")


class ReplyCapture:
    def __init__(self, cycles, output):
        self.cycles = cycles
        self.output = output
        self.replies = {}
        self.duplicates = 0
        self.invalid = 0

    @property
    def received(self):
        return len(self.replies)

    def record(self, packet):
        try:
            tag, *fields = packet.split()
            cycle, timestamp, sequence, output = map(int, fields)
            if (
                tag != b"R"
                or not 1 <= cycle <= self.cycles
                or timestamp <= 0
                or not 1 <= sequence <= self.cycles
            ):
                raise ValueError
            x, y = joystick(sequence)
            if output != x - y:
                raise ValueError
            reply = (timestamp, sequence, output)
            if cycle in self.replies:
                if self.replies[cycle] != reply:
                    raise ValueError
                self.duplicates += 1
            self.replies[cycle] = reply
            self.output.write(f"{cycle}\t{timestamp}\t{sequence}\t{output}\n")
        except ValueError:
            self.invalid += 1

    def check(self):
        if self.invalid:
            raise ValueError(f"{self.invalid} invalid replies")
        last_timestamp = last_sequence = 0
        for cycle in sorted(self.replies):
            timestamp, sequence, _ = self.replies[cycle]
            if timestamp < last_timestamp:
                raise ValueError(f"timestamp moved backwards at cycle {cycle}")
            if sequence < last_sequence:
                raise ValueError(f"sequence moved backwards at cycle {cycle}")
            last_timestamp, last_sequence = timestamp, sequence


def exchange(address, rate, cycles, capture):
    period = 1_000_000_000 // rate
    sent = late_sends = 0
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as connection:
        connection.connect(address)
        connection.setblocking(False)
        deadline = time.monotonic_ns()
        end = deadline + period * cycles + 3_000_000_000
        while True:
            now = time.monotonic_ns()
            if now >= end:
                break
            if sent < cycles and now >= deadline:
                late_sends += now - deadline >= period
                connection.send(joystick_packet(sent + 1))
                sent += 1
                deadline += period
            wake = deadline if sent < cycles else end
            wait = max(0, wake - time.monotonic_ns()) / 1_000_000_000
            readable, _, _ = select.select([connection], [], [], wait)
            if readable:
                capture.record(connection.recv(256))
    return sent, late_sends


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host")
    parser.add_argument("port", type=int)
    parser.add_argument("rate", type=int, choices=(100, 200))
    parser.add_argument("cycles", type=int)
    parser.add_argument("replies")
    args = parser.parse_args()
    if args.cycles <= 0:
        parser.error("cycles must be positive")
    with open(args.replies, "x", encoding="ascii") as replies:
        replies.write("cycle\tguest_monotonic_ns\tinput_sequence\toutput\n")
        capture = ReplyCapture(args.cycles, replies)
        sent, late_sends = exchange(
            (args.host, args.port), args.rate, args.cycles, capture
        )
    print(
        f"host_sent={sent} host_sends_late_by_a_period={late_sends} "
        f"host_unique_replies={capture.received} "
        f"host_missing_replies={args.cycles - capture.received} "
        f"host_duplicate_replies={capture.duplicates} "
        f"host_invalid_replies={capture.invalid}",
        flush=True,
    )
    capture.check()
    if sent != args.cycles or not capture.received:
        raise SystemExit("incomplete packet exchange")


if __name__ == "__main__":
    main()
