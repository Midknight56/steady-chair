# Controller and world link

A fresh world starts at tick 0 and time 0. Load the same course, seed and fixed step for each repeat. The first command advances tick 1. Each accepted command advances the simulated clock by exactly one step. A wait for a packet never advances it.

## Packet contract

Both supported machines use little endian integers and 32 bit IEEE floats. Send the complete C record in one UDP datagram. UDP is the network transport. There is no text wrapper. An endpoint with a different byte order must encode these fields in little endian order. Padding is explicit and zero. Layout sizes are checked when building.

| Direction | Record | Bytes | Contents |
| --- | --- | --- | --- |
| Drive to world | `chair_step_t` | 32 | Tick at byte 0, reserved at 4, end time in ns at 8, applied DRIVE at 16. |
| World to drive | `chair_sensors_t` | 40 | Tick at byte 0, reserved at 4, end time at 8, left and right drop clearance at 16 and 20, pitch and roll at 24 and 28, left and right wheel speed at 32 and 36. |

1. The controller sends the next tick, its end time and the applied motor command. The command keeps the input sequence. A brake step keeps that sequence and zeros speed, turn and validity.
2. The world checks the packet length, tick and time before stepping. It returns the sensors for the end of that same step. Exact repeats of the last packet return the cached state without another step. The world discards other old packets and gaps.
3. The drive accepts a sensor reply from its connected peer for its current tick and time. Only one ordinary command may be outstanding. Another returns `EBUSY`. A mismatched reply never makes sensors fresh. Sensor age in the live guard uses local monotonic time since the last new accepted tick.
4. Local expiry takes precedence over waiting for a world reply. The drive brakes and sends a zero step even if a reply was lost. With a missing command packet the peers can diverge. Start a fresh pair for the next test. The foundation has no automatic resynchronization.

The stub listens on UDP port 14106 at `127.0.0.1`. S0 runs both ends in the guest. To put the world on the host, bind it to a reachable IPv4 address and give that address to the guest drive. In the stock guest network the host alias is `10.0.2.2`. The guest initiates the exchange. A reply uses the source address and port of the request.

```bash
build/host/chair-world-stub 127.0.0.1
# In the guest, from the directory holding the programs
./chair-drive 10.0.2.2
```

## Direct host tests

The world API is in `sim/headless/world.h`. Load, step, read sensors and pose, then read the cumulative wall hit and fall counts. Free the world at the end. A rejected step leaves the last sample and pose intact. The caller supplies the simulated time. The drive device uses a separate monotonic clock for command expiry.

The flat stub accepts course name `stub`. Its clearances are 10 m and its tilt is zero. Both wheel speeds equal the requested forward speed. It has no obstacles or random effects. The full world owns seeded courses and wheel geometry.
