import socket
import struct
import subprocess
import sys


STEP_NS = 5_000_000
PORT = 14106


def step(tick, speed, turn, time_ns=None):
    return struct.pack("<IIQIffI", tick, 0, time_ns or tick * STEP_NS,
                       tick, speed, turn, 20)


def reply(sock):
    return sock.recv(41)


def discard(sock, packet):
    sock.send(packet)
    try:
        reply(sock)
    except TimeoutError:
        return
    raise AssertionError("unexpected reply")


def main():
    with subprocess.Popen(
        [sys.argv[1], "127.0.0.1", "doorway", "42"],
        stdout=subprocess.PIPE, text=True,
    ) as server:
        try:
            assert server.stdout.readline().strip() == "world ready", "server did not start"
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
                sock.connect(("127.0.0.1", PORT))
                sock.settimeout(0.2)
                first = step(1, 0, 1)
                discard(sock, first + b"\0")
                discard(sock, first[:-1])
                discard(sock, step(2, 0, 1))
                discard(sock, step(1, 0, 1, STEP_NS + 1))
                sock.send(first)
                sample = reply(sock)
                tick, reserved, time_ns, _, _, _, _, left, right = struct.unpack(
                    "<IIQffffff", sample
                )
                assert (tick, reserved, time_ns) == (1, 0, STEP_NS)
                assert left < 0 < right
                sock.send(first)
                assert reply(sock) == sample
                discard(sock, step(1, 0, -1))
                sock.send(step(2, 0, 0))
                assert struct.unpack("<IIQffffff", reply(sock))[:3] == (2, 0, 2 * STEP_NS)
        finally:
            if server.poll() is None:
                server.terminate()
    print("Link PASS: length, tick, time, wheel reply and duplicate handling")


if __name__ == "__main__":
    try:
        main()
    except (AssertionError, OSError, struct.error) as error:
        sys.exit(f"Link FAIL: {error}")
