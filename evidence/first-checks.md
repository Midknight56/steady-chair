# First checks: Steady Chair

Lane lead summary. Details: one file per check in `first-checks/`.

| # | Check | Result | Number | Plan change |
| --- | --- | --- | --- | --- |
| C1 | 200 Hz loop on the guest, network in and out, 10 minutes | PASS (we know our number) | 200 Hz FIFO: median gap 5.000 ms; 1,127 of 119,999 gaps more than 1 ms off; longest 42.6 ms; 0 packets lost | Keep 200 Hz; gate stays lock step; dead man and guard timeouts must state margin against the 43 to 68 ms longest gaps |
| C2 | Headless test world in lock step | PASS | Seed 42 twice: path hash `08aec2062b45d889` both times; seed 43 differs | Plain C fixed step world, 5 ms step |
| C3 | Tremor data licence and format | PASS | PhysioNet tremordb 1.0.0, ODC Attribution 1.0; peak 4.982 Hz at 100 Hz | Fetch at test time, credit beside every output; amplitude to joystick travel is not measured, so the text says the scale is ours |
