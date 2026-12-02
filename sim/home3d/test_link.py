"""Check the film world's packet exchange on the host loopback."""

import csv
from pathlib import Path
import socket
import struct
import subprocess
import sys


def check(binary):
    with subprocess.Popen(
        [binary, "live", "127.0.0.1", "stair", "8", "0"],
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
    ) as world:
        try:
            ready = world.stderr.readline().split()
            assert ready[:2] == ["world", "ready"], ready
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as client:
                client.connect(("127.0.0.1", int(ready[2])))
                client.settimeout(0.1)
                client.send(struct.pack("<IIQ IffI", 2, 0, 10_000_000, 2, 1, 0, 50))
                try:
                    client.recv(40)
                    raise AssertionError("tick gap received a reply")
                except TimeoutError:
                    pass
                client.settimeout(2)
                for tick in range(1, 9):
                    packet = struct.pack("<IIQ IffI", tick, 0, tick * 5_000_000, tick, 1, 0, 50)
                    client.send(packet)
                    reply = client.recv(41)
                    sensors = struct.unpack("<IIQ6f", reply)
                    assert sensors[:3] == (tick, 0, tick * 5_000_000)
                    assert sensors[-2:] == (1, 1)
                    if tick == 1:
                        client.send(packet)
                        assert client.recv(41) == reply
            output, errors = world.communicate(timeout=5)
            assert world.returncode == 0, errors
            row, = csv.DictReader(output.splitlines())
            assert int(row["tick"]) == 8 and float(row["x"]) > 1
            for key, value in zip(
                ("drop_left", "drop_right", "pitch", "roll", "wheel_left", "wheel_right"),
                sensors[3:],
            ):
                assert abs(float(row[key]) - value) < 1e-7, key
        finally:
            if world.poll() is None:
                world.kill()
    print("PASS: world link rejects a gap, repeats the same reply and records the live sensors.")


if __name__ == "__main__":
    binary = Path(sys.argv[1]).resolve()
    if not binary.is_file():
        sys.exit("FAIL: film world executable is absent")
    check(binary)
