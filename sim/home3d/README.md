# Steady Chair home

The clip shows the chair crossing a doorway, climbing a ramp and stopping at
the stair top. The four readouts show drive speed, wheel speeds, drop
clearance and tilt. The orange lines mark the drop sensor ranges.

Run from the project root on Windows. Use Python, FFmpeg and the installed
Godot 4.7.2 build. Ubuntu 24.04 in WSL builds the film world with GCC.

```powershell
python sim/home3d/test_render.py sim/home3d/build/film
```

Use a fresh run folder each time. Open `chair.avi` from the run folder.
The full demo is 280 frames at 25 frames per second. The same folder holds
the world samples, rendered frame samples and room dimensions. Keep movies
and generated files inside `build/`.

The demo runs the same C world and guard as the headless tests. It advances
the world by 5 ms per command and records every eighth step. The room uses
metres. Positive world y maps to negative Godot z. The guard reads the last
sensor sample and applies its decision to the next command. The stair shot
keeps requesting forward speed after the guard stops the chair. The first
drop starts at the edge reported by the sensors. Two more drops and the
floor below complete the stairs in the film.

The movie writer runs on a private Windows desktop. The launcher keeps that
desktop inactive. It moves the one pixel window clear of the monitors before
resizing it. It lists capture windows every 0.2 s. The audio driver is Dummy
and the main audio bus is muted.

## Record from the controller

```powershell
python sim/home3d/capture.py sim/home3d/build/stair-live --live stair --bind 0.0.0.0 --ticks 2000
```

Start the controller when the world prints that it is ready. Point the
controller at the host address as described in the shared world link. Choose
a bind address the controller can reach. The world listens on UDP port 24106.
Use a fresh world and controller for each run. Choose a tick count divisible
by eight. The world closes the recording after replying to that final tick,
or exits if no packet arrives for 15 seconds.

The live trace shows applied commands and returned sensors. The packet carries
the applied command only, so the live view displays applied speed with no
guard status. For the guard status from the scripted approach, use the demo.
Render any prior trace again with `--steps` and the path to its `steps.csv`.

## Saved checks

[Capture before](render-before.txt) and [capture after](render-after.txt)
hold the clip checks. [Window samples](render-windows.csv) record the private
desktop. [Link before](link-before.txt) and [link after](link-after.txt) hold
the host packet checks.

[Stair capture before](3-I2-before.txt) and [stair capture after](3-I2-after.txt)
record the stop frame check. At three places across the stair width, the
landing must be at least 45 brightness levels above the edge strip on a
scale from 0 to 255. Each tread and the floor below must be at least 35
levels above the vertical face directly above it. Each sample is the
median brightness of a square five pixels wide. [Stair window samples](3-I2-windows.csv)
record the final capture.
