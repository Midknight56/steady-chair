# Input and control loop

Run these commands from the guest folder that holds the programs. Copy
`src/input/launch.sh` to that folder.

| Program | Command |
| --- | --- |
| Drive device | `sh launch.sh drive` |
| Guard | `sh launch.sh guard` |
| Filter | `sh launch.sh filter` |
| Recorded drive | `sh launch.sh input --replay drive.txt` |
| Gamepad link | `sh launch.sh input --network 127.0.0.1 19002` |

Start the drive before the guard and filter. Wait for the filter to be ready
before starting input. Drive and guard use user ID 0 and group ID 1803. Filter
and input use user and group ID 1803. The group can open the drive device.
Only the device owner can open the guard path. The launcher gives the filter
permission to register its public message channel. It starts the filter at
priority 20, locks its priority range at 1 through 20 and locks out signals
to the guard. The T6 probe uses the same launcher rules.

The default is Adaptive Fourier with 4 to 8 Hz and a learning gain of 0.8.
Use `none` or `lowpass` to select the other modes. The fixed filter
uses a 3 Hz cutoff. See [the bench report](../../bench/report.md).

To use clinic settings, copy the approved file to a private guest folder
and set its owner to the filter account, user ID 1803. Set file permissions
to 0600 so only that account can read or write it. Use a folder that other
accounts cannot change. The file from the clinic approval step is the
approval record. Keep drafts outside that path.

Run `sh launch.sh filter --settings /path/to/approved.json`. The filter reads the
file at startup. To reload, replace the file in one rename and run
`kill -HUP FILTER_PID`, where `FILTER_PID` is the filter process ID. The
filter logs its process ID at startup and each load result. It keeps the
current settings if the file cannot be read or fails validation. At startup
it keeps the default preset.

The live command lifetime has its own limit. The loop targets 200 Hz at
priority 20 with first in, first out scheduling. It follows absolute
deadlines and skips missed slots. Acceleration limits use one 5 ms step.

A recording has one line per step with three fields, `sequence x y`.
The axes range from minus one to one. Sequences advance modulo 2³².
Use one input sender at a time. Keep its sequence moving forward for the
life of the filter. Start a fresh filter to replay the same sequence again.

Send gamepad data on a trusted simulator network. Each UDP packet contains
one 32 byte `chair_joy_t` in little endian order. Use `CHAIR_SOURCE_NETWORK`,
zero capture time and zero reserved bits. Set the validity in milliseconds.
The input process stamps the sample with the guest clock. To receive from
the host, bind a reachable guest address and forward UDP on the simulator
port. The T4 guest check uses a local UDP socket.

The margins below use the 68.1 ms gap observed in the C1 controller probe.

| Timeout | Limit | Margin over the gap |
| --- | ---: | ---: |
| Live input validity cap | 120 ms | 51.9 ms |
| Live drive command lifetime cap | 100 ms | 31.9 ms |
| Guard heartbeat, set by the drive | 100 ms | 31.9 ms |
| Input and filter message wait limit | 100 ms | 31.9 ms |
| S0 fixture command lifetime | 3000 ms | 2931.9 ms |

An input can request a shorter lifetime. A drive command uses at most the
remaining whole milliseconds when the filter sends it. Its timer starts on
receipt at the drive. These caps give no minimum margin near expiry. When
input expires, the filter stops sending commands. The drive brakes when its
last command expires.

For the S0 fixture only, run `sh launch.sh filter --single` and then
`sh launch.sh input 37 0 0.5 3000`. The filter forwards those fixture
values once and exits. The guard must already be running.

Run T4 from the project root in Ubuntu after sourcing the development kit.
Set `CHAIR_GUEST_NAME` to your assigned guest name. Then run
`bash src/filter/t4.sh`. The course test fetches the recordings at run time.
It uses all 43 held out recordings across 64 start seeds per filter. The seeds
sample the position range around the doorway centre. The test counts wall
contacts and checks if the whole chair clears the divider. It also measures
the smallest gap to the divider and each path's full side to side span.

The 815 mm course uses the clear width in section 404.2.3 of the
[ADA Accessibility Standards](https://www.access-board.gov/ada/chapter/ch04/).
The original 1000 mm course is the baseline. The course rule requires a
filter to have fewer wall hits than no filter on the 815 mm course.
The live checks use a test guard. See [the doorway results](../filter/t4-doorway-after.txt)
and [the live results](../filter/t4-settings-after.txt).
