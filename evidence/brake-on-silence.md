# Brake on silence: our drive device's own result

What was tested: the drive device in this repo (`src/drive/main.c`), running in the QNX 8.0 quick start image inside the QEMU emulator on a desktop PC, started fresh by `src/drive/t3.sh`.

Result: when fresh commands stop, our drive device brakes by itself, with no reply from the world and with the sender gone. Slow and stop limit both axes, and a release cannot bring back an expired command. All drive checks passed.

This is a check of how our own device behaves (it brakes when its command runs out). It is not a measurement of QNX and it makes no claim about QNX timing. The raw test output is [src/drive/t3-after.txt](../src/drive/t3-after.txt).
