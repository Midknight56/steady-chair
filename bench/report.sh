#!/usr/bin/env bash
set -euo pipefail
export LC_ALL=C
cd "$(dirname "$0")/.."

# Use the C3 fetch and checksum checks in isolated, ignored build storage.
scratch=$(mktemp -d build/host/c3.XXXXXX)
trap 'rm -r -- "$scratch"' EXIT
cp probes/C3/fetch.sh "$scratch/fetch.sh"
bash "$scratch/fetch.sh" >&2
table=$(build/host/chair-bench-replay "$scratch/data/v4rof.rit")

cat <<'EOF'
# Steady Chair 0.1 filter bench

Contains information from Effect of Deep Brain Stimulation on Parkinsonian Tremor,
made available under the Open Data Commons Attribution License version 1.0.
https://physionet.org/content/tremordb/view-license/1.0.0/

Beuter, A., Titcombe, M. S., & Glass, L. (2001). Effect of Deep Brain
Stimulation on Parkinsonian Tremor (version 1.0.0). PhysioNet.
https://doi.org/10.13026/C2D097

Pollard, T., Moody, B. E., Lehman, L., Gow, B., Fernandes, C., Xie, C.,
Johnson, A., Mark, R. G., & Heldt, T. (2026). PhysioNet as a global platform
for biomedical research. Nature Health. https://doi.org/10.1038/s44360-026-00096-z

Source `rofh/v4rof.rit`. Right index finger at rest with stimulation and medication off.
SHA256 `3ae1c1ad2fa64c12726da22cbf897d8f176865de49da4807faf14b6a5b551255`.
6282 samples at an assumed 100 Hz. The file contains velocity in metres per second and has no rate field.
There is no measured conversion from the finger velocity to joystick travel.

Path error is the root mean square of the position gap at matching ticks.
The reference uses the same world and drive limits with clean input and no filter.
Wall hits count separate contact events. Elapsed time is the simulated replay duration.
Cut compares steering amplitude in the 3 to 12 Hz band before drive limits against the input.
It uses the square root of the ratio of the summed power after removing the mean and tapering the ends.
Delay measures time from a clean step of 0.40 steering travel to the first sample at or above 0.20.
This separate check runs before drive limits. A zero delay means that the first sample reached 0.20.
The path fingerprint covers every position and heading in tick order.
EOF
printf '\n%s\n' "$table"
