# T5 comparison plan

## Unloaded approaches

Use the existing T5 fixture. Each arm gets the same 10,000 seeded approaches, half at a stair and half at a kerb, with the same requested speeds, headings, 5 ms steps and 11 s limit. Keep the separate guard, the unguarded chair and the three existing fixed speed caps in the comparison.

* **Guard in the filter loop.** At each filter step, after forming the request and before sending it, evaluate the same previous drop sample and applied motion with `chair_guard_evaluate`. Apply its slow or stop to the request with the same drive rules as the separate guard. There is no independent guard pass for this arm. The unloaded fixture runs every step, so it cannot show a scheduling advantage by itself.
* **Slow zone, no stop.** Use the nearer of the same two forward drop readings. At or inside 1.0 m, cap forward speed at 0.4 m/s. Outside it, leave the request untouched. Keep turning unchanged. The zone starts at the existing comparison marker and uses the fastest existing fixed cap, so the comparison tests where the cap applies. It never sends a stop. These are test settings.

Count a fall when the world records loss of support. Count entry when either drop reading first reaches 1.0 m. Give the mean simulation time from the first step only for approaches that reached the marker, their count, and the mean closest supported distance as in the existing report. Stop the approach on a fall, 20 consecutive driven steps with a drop stop, or the time limit. Count zone use when a moving request enters the zone, including a request already at the cap.

T5 passes if its existing checks pass, the inline arm moves, slows and holds the stop with zero falls on both courses, and the slow zone engages on every approach without an enacted stop. Fall totals and times for the slow zone and speed caps are observations with no required outcome.

## Loaded guest approaches

Keep the existing load fixture and its three arms unchanged in design. Exercise the inline guard in a test build of the real filter at its normal priority 20 and its normal 5 ms cadence, with no separate guard process. Give the test filter access to the same drive veto endpoint so the production drive still applies the same veto. Use both existing drive builds, with the guard renewal brake enabled and disabled. Keep the drive's brake for expired commands enabled in both. Use the same 100 seeded approaches per arm and start one priority 20 busy loop per processor when the first wheel motion is observed. Compare to the standalone guard at priorities 40 and 10 from the same run.

The load fixture starts 0.80 to 0.86 m from the edge, inside the 1.0 m marker. Time to that marker is 0 s by design in every loaded arm. Count falls and classify stops as drop veto, guard renewal brake, stale sensor veto, or expired drive command. Keep the existing four fresh readings rule for drop veto and renewal brake. For a stale sensor veto or expired drive command in the inline arm, accept a stopped state that persists for at least four control periods (20 ms) with zero requested output and zero wheel speeds, including when no new wheel reading arrives. Use the existing eight second deadline. The load row passes if its existing requirements still pass, all inline trials reach a classified outcome before the deadline, and the inline control with renewal disabled reports no renewal brake. Inline fall and stop totals are observations, with no required difference between arms.
