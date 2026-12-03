# Build Steady Chair 0.1

Use Ubuntu 24.04 in WSL with the QNX 8.0 development kit for x86_64. The host needs GCC, Make and Bash. The target needs the stock QNX 8.0 x86_64 quick start image. Keep the kit, image and all build products outside version control.

Open the project folder in PowerShell. Enter Ubuntu in that same folder.

```powershell
wsl.exe -d Ubuntu-24.04 -- bash -l
```

Build both sets of programs and run the host checks.

```bash
source ~/qnx800/qnxsdp-env.sh
./scripts/build.sh
make test
```

| Command | Result |
| --- | --- |
| `make host` | Builds the C tests, the flat world server and the bench fixture under `build/host/`. |
| `make qnx` | Builds input, filter, drive, world server and test reader under `build/qnx/`. Uses `qcc -Vgcc_ntox86_64`. |
| `make test` | Runs the host contract and world tests, package tests and the bench fixture. |
| `build/host/chair-bench` | Runs a moving step and a stop step as a quick self test. The filter comparison on 101 real tremor recordings is `bash bench/report.sh`; its result is [bench/report.md](bench/report.md). |

## Guest test

The tests start QNX machines with `tools/qvm`, a copy kept inside this repo. It needs no root and no systemd, and it runs without KVM when KVM is missing (slower). Install its packages and point it at the quick start image:

```bash
sudo apt install qemu-system-x86 qemu-utils sshpass python3-pil
export QVM_IMG="$HOME/qsti/qemu/output"   # the folder that holds ifs.bin and disk-qemu
```

Each check that uses the named machine pool starts a fresh machine with its own disk overlay and stops it when the check ends. Set `CHAIR_GUEST_NAME` to choose its name. A full pool retries every 30 seconds for up to one hour.

```bash
export CHAIR_GUEST_NAME=your-worker-1
bash tests/target/s0_skeleton.sh
bash scripts/gate.sh
```

The gate runs ten rows, in this order: S0, T1, T2, T3, T4, T5, T5 load, T6, T7 and T8. T5 load counts falls and stop reasons while busy loops hold the processors; T8 boots a fresh machine from the chair image, reads that the image started the base stack at boot with the brake held, then starts the guard and sees the chair move. Each row that needs QNX starts its own fresh machine. T4 downloads the PhysioNet tremor archive (about 3.7 MB) and checks it against its published SHA256 list. The gate writes its table to `evidence/gate-<time>.md`. It exits 0 only when all ten rows pass, and 1 when any row is red. S0 on its own exits 0 when the sample and brake checks pass.

To skip `tools/qvm`, set `CHAIR_GUEST_BACKEND=qemu`, install `qemu-system-x86_64`, `sshpass`, OpenSSH and `ss`, and enable KVM for the current user. Set `QNX_IMAGE_DIR` to the folder containing `ifs.bin` and the raw `disk-qemu` file. The helper boots a snapshot and uses SSH on local port 2222. It uses the stock guest login. Set `CHAIR_GUEST_PASSWORD` if the image password differs. For a manual boot use `bash scripts/run-qemu.sh "$QNX_IMAGE_DIR"`. Close that machine before running an automated test.

## Chair boot image

T8 builds its own QNX image and boots a fresh machine. Install the guest test packages above and make sure `ss` and OpenSSH are installed. Run this command with the development kit environment loaded:

```bash
timeout -k 30 1200 bash tests/target/t8.sh
```

The image file list in `src/image/data_files.chair` puts the four chair programs, both launch scripts and the T8 reader under `/data/steady-chair`. The system runs `src/image/post_start.chair` from its generated startup script. That hook runs `steady-chair.rc base` and records success in `/data/steady-chair/boot.log` after the world, drive and filter report ready.

T8 waits for that record, checks the three processes and reads the brake before sending any joystick commands. It then starts the guard and sends commands to check motion. It waits for room in the machine pool, uses its own local port above 20000, and stops its machine and removes its temporary image on exit.

To keep an image for inspection, give the build step a new or empty folder outside the checkout. The builder uses the development kit's `mkqnximage` command and leaves `ifs.bin` and `disk-qemu` under `output/` in that folder. It keeps the private login key in `guest-key` beside `output/` and puts only the public key in the image. T8 uses that key for both guest checks.

```bash
source ~/qnx800/qnxsdp-env.sh
bash scripts/build-image.sh "$(mktemp -d /tmp/steady-chair-image.XXXXXX)"
```

Steady Chair is a research prototype.

## One command start

Run `bash scripts/demo.sh` to refresh the [saved replay](evidence/demo/index.html) and print its path. The page opens directly in a browser.

After the `tools/qvm` setup above, use `--live` to build the programs and drive the chair on fresh QNX machines, one at a time, against the headless world on this host. It drives the same recorded hand tremor through the doorway with no filter and with fixed low pass, then holds forward toward the stairs with the adaptive filter. It prints each crossing, the turn shake and the guard stop. Then it starts the clinic page on this host and prints its address; Ctrl+C stops it. The tremor archive is fetched once into `~/.cache/steady-chair-data`. No window opens. Local UDP port 14106 must be free.

```bash
bash scripts/demo.sh --live
bash scripts/demo.sh --live --no-clinic
```

## Adding a package

Put build rules in a small `.mk` file inside the paths you own. The top Makefile reads fragments under `src/*/`, `sim/*/`, `bench/` and `tests/target/`. The control packages own `src/control/filters.mk` and `src/control/limits.mk` respectively. The world exports `WORLD_SOURCES` for the host bench and tests.

Register each executable with its name, C source paths and link libraries. Put a package test under its owned path, add it as a host program and append the executable to `PACKAGE_TESTS`. Shared foundation tests named `tests/host/test_*.c` are discovered automatically. A test may add sources through `test_name_SOURCES` and libraries through `test_name_LIBS`.

```make
$(call host_program,filter-check,src/control/filter_test.c src/control/filter.c,-lm)
PACKAGE_TESTS += build/host/filter-check
$(call qnx_program,chair-drive,src/drive/main.c,-lsocket -lm)
```

The last line is the existing drive rule. Replace it in its owning fragment when the package changes. The build records header dependencies separately for each platform. Downloaded data belongs in an ignored directory and is fetched by script.
