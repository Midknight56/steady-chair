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


def check_fall(binary, course):
    with subprocess.Popen(
        [binary, "127.0.0.1", course, "42", "--approach", "-0.8", "0.8"],
        stdout=subprocess.PIPE, text=True,
    ) as server:
        try:
            assert server.stdout.readline().strip() == "world ready"
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
                sock.connect(("127.0.0.1", PORT))
                sock.settimeout(0.2)
                for tick in range(1, 101):
                    sock.send(step(tick, 2, 0))
                    _, _, _, left_drop, right_drop, _, _, left, right = struct.unpack(
                        "<IIQffffff", reply(sock)
                    )
                    if tick == 1:
                        assert 0.78 < min(left_drop, right_drop) < 0.8
                        assert left == right == 2
                    if min(left_drop, right_drop) == 0:
                        assert left == right == 0
                        break
                else:
                    raise AssertionError(f"{course}: no fall")
                sock.send(step(tick + 1, 2, 0))
                reply(sock)
        finally:
            if server.poll() is None:
                server.terminate()
            output, _ = server.communicate(timeout=2)
        assert output.splitlines() == ["world fall"], f"{course}: {output!r}"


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
    for course in ("stair", "kerb"):
        check_fall(sys.argv[1], course)
    print("Link PASS: length, tick, time, wheel reply, duplicates and one fall per crossing")


if __name__ == "__main__":
    try:
        main()
    except (AssertionError, OSError, struct.error) as error:
        sys.exit(f"Link FAIL: {error}")
