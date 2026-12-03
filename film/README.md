# Steady Chair film

Run from the project folder in PowerShell.

```powershell
wsl.exe -d Ubuntu-24.04 -- bash -lc 'bash film/make.sh'
wsl.exe -d Ubuntu-24.04 -- bash -lc 'bash film/make.sh refresh'
wsl.exe -d Ubuntu-24.04 -- bash -lc 'bash film/make.sh check'
```

Use the kit and stock guest image from [BUILD.md](../BUILD.md). Install
FFmpeg, Tesseract with English data, Pillow, DejaVu Sans, Xvfb and xwininfo
in WSL. Use Windows Python and the Godot build in the
[home recorder instructions](../sim/home3d/README.md).
Set `CHAIR_FILM_WINDOWS_PYTHON` if Windows Python is not on the WSL path.
Set `CHAIR_FILM_BROWSER_PYTHON` to reuse a Python environment with Playwright.
Set `CHAIR_FILM_BROWSER` to use an installed headless browser.

The full build uses a fresh QNX guest for each drive. `refresh` reuses the
first four recorded clips and takes a fresh guest recording for clips 05
and 06. Both modes stop each guest after capture. The home listens on
local UDP port 14106. Its own movie writer
uses a private Windows desktop that never opens on the user's screens.
The film crops the top banner out of the home footage. It keeps the view
and readouts from the original recording. The survey checks the windows
every 0.2 seconds.

| Clip | Kind | What it shows |
| --- | --- | --- |
| `01-home` | Live | The home recorder runs in live mode. It records the chair crossing the doorway under the QNX controller with fixed low pass. |
| `02-door` | Live | Two live home takes side by side, from two fresh guests and the same recorded hand: no filter on the left, fixed low pass on the right. Below each, the shake in the turn command that reached the wheels, measured from that take's own live rows. |
| `03-stair` | Live | The same home recorder and a fresh guest. The chair moves, then stops at the stairs while forward is still held. The drive state confirms the brake and the reason for the stop. |
| `04-clinic` | Live | A hidden browser records the clinic on the host. It sees the stair stop from the guest and runs the fit on the same tremor recording. It selects Travel, opens the review and saves the approved settings. |
| `05-priority` | Live | The load row records wheel motion and the brake on the first approach at each guard priority. The remaining approaches advance the counts. The policy row records the filter's refused priority request. The source recordings are `priority-load.txt` and `priority-policy.txt` beside the clips. |
| `06-gate` | Saved record | The whole gate at commit `70cda77`. The card uses the row names and times from [the saved run](../evidence/gate-20261203-082800.md). Its result is also saved as `gate-run.md` beside the clips. |

To replace only the gate clip from the saved record, run these commands in
WSL. This reuses the other clips and gives the clinic captions a strip below
the recording when it joins the film.

```bash
python3 -B film/render.py evidence/film \
  --saved-gate evidence/gate-20261203-082800.md \
  --gate-log /mnt/d/Projects/qnx-entries/_logs/l6-scfresh-run.log
bash film/join.sh
```

The home and chair are simulated. The 3D recorder takes in the world
positions from the running controller, then writes each frame to a movie
on the private desktop. Both doorway drives cross the one metre opening.

The 815 mm doorway numbers are in the separate [815 mm bench](../src/filter/t4-doorway-after.txt).
The [guard figures](../src/guard/t5-after.txt) and
[fresh starts](../evidence/gate-3-runs.md) come from the saved runs.

The recorded finger motion is `rofh/v4rof.rit` from
[tremordb 1.0.0](https://physionet.org/content/tremordb/1.0.0/).
The film uses the [bench steering scale](../bench/report.md). The doorway
drives use the same forward input and let it go after the crossing.
The clinic fits the first 30 seconds of the same recording.
The original file and working trace are deleted after capture.
See the [source licence](https://physionet.org/content/tremordb/view-license/1.0.0/).

Join the six numbered clips in order and import
[captions.srt](../evidence/film/captions.srt). The clips are silent.
The three stills come from the doorway footage, the two doorway takes
and the stair footage. The checker reads words from a frame every two
seconds and from each still.
