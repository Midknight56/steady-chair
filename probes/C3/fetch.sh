#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p data
curl -fsSL -o data/v4rof.rit https://physionet.org/files/tremordb/1.0.0/rofh/v4rof.rit
curl -fsSL -o data/database.mat https://zenodo.org/records/4772130/files/database.mat
sha256sum -c <<< '3ae1c1ad2fa64c12726da22cbf897d8f176865de49da4807faf14b6a5b551255  data/v4rof.rit'
md5sum -c <<< '0c5c1b9f3b9fd63cd85cb05f9341ab08  data/database.mat'
