# Steady Chair Clinic 0.1

Steady Chair is a research prototype, not a medical device.

## Open the page

Run these commands from the project root in Ubuntu. The sample drive below is made for the test.
To fit a recorded drive, use its file in place of the sample. The file uses the same three
fields as input replay. It needs 6000 rows with consecutive sequences, steering and forward
input at 200 samples per second.

```bash
make build/host/chair-clinic-tool
clinic_dir=$(mktemp -d)
python3 -B src/clinic/t7.py --sample > "$clinic_dir/drive.txt"
python3 -B src/clinic/clinic.py --trace "$clinic_dir/drive.txt" \
    --approved "$clinic_dir/approved.json"
```

Open the local address printed by the program. Choose Room or Travel and press **Fit and review**.
The page shows the steering spectrum and the change at the strongest frequency after replaying
the drive through the shared filter. The measured drive report comes from the bench. The report
keeps the results for all three filters and shows the bench methods and sources.

## Read the simulated drive

Build the state reader with the kit loaded. Run it on the guest while the drive service is up,
as an account that can read the drive device. Redirect the reader output to a file.
Copy that file to the host and give its path to the page with `--state`. A reload rereads the
file. When replacing a snapshot, move the new file into place after writing it.

```bash
source ~/qnx800/qnxsdp-env.sh
make build/qnx/chair-clinic-state
```

The page uses the largest speed magnitude in the snapshot and the shared stop distance formula.
It shows the speed, reaction time, braking rate and margin. The guard also applies its own
speed floors when it decides a veto. A snapshot with no sensor tick has no distance estimate.

## Approve a proposal

The model uses the strongest steering frequency between 3 and 12 Hz. A small peak selects
fixed low pass. A larger peak selects the adaptive filter and centers its band near the peak.
The model can propose filter fields only. The clinic rejects malformed output and values
outside its bounds. The selected profile sets speed, turn and acceleration limits.

**Approve these settings** saves the exact reviewed values to the path given with `--approved`.
Only the local owner can read or write that file. Use a private Ubuntu folder for it.
The file contains one JSON object with the same field names as `chair_filter_settings_t`.
An outdated review cannot save a file. The existing live filter starts with built in presets.
Its package needs to add a reader for the approved record before the page can set a live filter.

## Run T7

```bash
make t7
source ~/qnx800/qnxsdp-env.sh
CHAIR_GUEST_NAME=your-worker-1 bash src/clinic/t7-target.sh
```

The host test covers the page, spectrum, fit, profiles, report and approval. The guest test
reads a moving snapshot and a braked snapshot through the same read only device command.
It stops the machine when it ends.
