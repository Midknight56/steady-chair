# Steady Chair film

Run from the project folder in PowerShell.

```powershell
wsl.exe -d Ubuntu-24.04 -- bash -lc 'bash film/make.sh'
wsl.exe -d Ubuntu-24.04 -- bash -lc 'bash film/make.sh check'
```

The first command builds the product from the current commit in a temporary
Linux folder. It takes one guest at a time and stops it after the run. The live
world listens on local UDP port 34106. The second command checks the saved
clips, stills, captions, visible words and window survey.

Use the kit and stock guest image from [BUILD.md](../BUILD.md). The stairs use
the live link from [the home recorder](../sim/home3d/README.md). The door and
stair drawings render to files inside a private display. The clinic runs in
a headless browser. The survey reads windows every 0.2 seconds.

The scripts use FFmpeg, Tesseract, Pillow, DejaVu Sans and the private X
display tools `Xvfb` and `xwininfo`. Missing media tools come from temporary
Ubuntu package extractions. This run fetched 65.8 MB from the Ubuntu archive
for FFmpeg, Tesseract and their dependencies. Set `CHAIR_FILM_MEDIA` to reuse an extracted
`usr` folder. Set `CHAIR_FILM_BROWSER_PYTHON` to reuse an environment with
Playwright. Set `CHAIR_FILM_BROWSER` to use an installed headless shell.
Otherwise the script uses the local browser cache or downloads a shell into
the temporary folder.

## What the clips show

The home and chair are simulated. The moving paths come from the controller
running on QNX. At the doorway, both runs replay the same input file. The
left run uses no filter. The right run uses fixed low pass. Both cross the
one metre opening. The trails show measured paths with their short sideways
motion magnified by one shared factor, so the unfiltered trail wobbles. Each
panel carries the measured wobble from the 815 mm bench. The inset magnifies short
sideways motion around each path's local average over 11 frames. The 815 mm
numbers card gives the full path span from the separate doorway bench.

The input comes from the finger motion recording `rofh/v4rof.rit` in
[tremordb 1.0.0](https://physionet.org/content/tremordb/1.0.0/).
The film follows [the bench scale](../bench/report.md) for steering.
The forward input is fixed. The original file and working trace are deleted
after capture. See the [source licence](https://physionet.org/content/tremordb/view-license/1.0.0/).

The stair shot holds forward input while the live guard stops the chair for
the drop. A read of the drive state confirms the reason and that the brake
is on. The shot holds that last pose. The clinic uses 30 seconds from the
same source recording. It runs a real fit and saves the approved Travel
profile to a temporary file. The page uses “6,000 readings”, “Reading rate”
and “Chair time”. The film shows the spectrum and profiles, scrolls to the
proposal, then shows the approval message.

The [gate card source](../evidence/gate-3-runs.md) records three fresh starts.
The [doorway numbers](../src/filter/t4-doorway-after.txt) and
[guard numbers](../src/guard/t5-after.txt) come from the product records.

## Join the clips

Join the five numbered files in order. Import
[captions.srt](../evidence/film/captions.srt) for the joined film. The clips are
silent. The three PNG files are frames from the matching clips.
