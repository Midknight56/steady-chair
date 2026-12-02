# Steady Chair 0.1

Steady Chair is a research prototype, not a medical device. The foundation moves one recorded joystick sample through a simulated drive. It does not control a physical chair.

## Parts

| Part | Planned job | Foundation |
| --- | --- | --- |
| `chair-input` | Accept a host gamepad over the network or replay a drive. | Send one sample to the named filter service. |
| `chair-filter` | Filter and shape the axes at a fixed rate. Apply speed, turn and acceleration limits. | Forward the two axes as speed and turn. |
| `/dev/chair/drive` | Own the applied motor command, the guard veto and the brake. | Accept a command. Arm its expiry timer. Send a world step. Read the sensor reply. Send zero on expiry. |
| `chair-guard` | Read drop and tilt sensors at the highest controller priority. Slow or stop. | Message contract only. |
| Headless world | Model a chair, walls, doorways, kerbs and stairs. | Echo the applied speed as both wheel speeds on a flat course. |
| Bench | Replay the same drive through all three filters. Report path error, time and contacts. | Run a two step fixture on the host. |
| Clinic page | Show spectrum, settings, drive report and stop distance inputs. A clinician approves each settings proposal. | State and settings contracts only. |
| 3D home | Show the same command and sensors for the film. | Planned host work. |

## Messages

The layouts live in `include/chair_msgs.h`. All reserved fields are zero.

| Message | Sender and reader | Meaning |
| --- | --- | --- |
| JOY | Input to filter, by a synchronous named message | Sequence, monotonic capture time in ns, signed axes from minus one to one, source and validity in ms. Positive x turns left. Positive y moves forward. |
| DRIVE | Filter to the drive device | The joystick sequence, signed speed in m/s, signed turn in rad/s and lifetime in ms from receipt. Zero lifetime is invalid. |
| SENSORS | World to drive, then guard and clinic through STATE | World tick and simulated time in ns. Each front corner reports forward clearance to a drop in m. Pitch and roll are radians. Wheel speeds are m/s. |
| VETO | Guard to drive | Level and reason. None releases the guard limit. Slow scales both axes by one half. Stop zeros both axes. Only the guard clears its own veto. |
| STATE | Drive to readers | Applied command, veto, monotonic receipt time, brake flag, reason and last accepted sensors. A sensor tick of zero means no sample yet. |

Reasons are none, stale input, stale sensors, drop ahead, tilt, filter lost, input lost and operator stop. The three device control codes are defined in the shared header. The foundation handles DRIVE and STATE. Package `3-D` adds VETO. A device command returns zero on success or an error number. A state read never renews a command.

## Control interface

The bench and the live loop use `src/control/control.h`. Create one filter per drive with `chair_filter_init`. Send one sample per step to `chair_filter_step`. Both axes in its output use the original signed joystick scale. Pass that output, the previous command, the elapsed seconds and the input sequence to `chair_shape_drive`. For the first step use a previous command of zero. Shaping returns speed, turn and the lifetime from the settings. Free the filter at the end of the drive.

The dead band is a fraction of full travel. The shaping exponent and adaptive gain have no units. The frequency fields are in Hz. Speed and acceleration limits are positive magnitudes. Use the same step, settings and initial state to compare filters. These calls are declarations for packages `3-A` and `3-B`.

## Decisions

1. The guard runs in a separate process above the filter in priority. The drive applies its restriction last. The guard can reduce the requested motion or stop it. Steering stays with the filter.
2. Old sensor data counts as missing. The guard stops on missing data. Old joystick data also calls for a stop. The local drive expiry uses its own monotonic clock and works when the sender exits.
3. For speed magnitude `v` in m/s, reaction time `r` in s, braking rate `a` in m/s² and margin `m` in metres, the stop distance in metres is `v * r + v * v / (2 * a) + m`. Rate must be positive. The clinic shows all four inputs.
4. Compare no filter, fixed low pass and an adaptive Fourier linear combiner. The bench and controller share the same settings and C functions. Record the outcome even when the unfiltered drive wins.
5. Input comes from a recorded drive or a gamepad attached to the host. The guest receives network input. There is no guest USB joystick claim.
6. The film uses the 3D home on the host in Godot 4.7.2. Repeatable tests use plain C, a fixed step and one simulated clock.

The chosen test step and its evidence are recorded in [the handoff](docs/HANDOFF-foundation.md). The world exchange is specified in [the link contract](docs/WORLD-LINK.md).
