# Steady Chair 0.1 filter bench

Contains information from Effect of Deep Brain Stimulation on Parkinsonian Tremor,
made available under the Open Data Commons Attribution License version 1.0.
https://physionet.org/content/tremordb/view-license/1.0.0/

Beuter, A., Titcombe, M. S., & Glass, L. (2001). Effect of Deep Brain
Stimulation on Parkinsonian Tremor (version 1.0.0). PhysioNet.
https://doi.org/10.13026/C2D097

Beuter, A., Titcombe, M. S., Richer, F., Gross, C., & Guehl, D. (2001).
Effect of deep brain stimulation on amplitude and frequency characteristics of
rest tremor in Parkinson's disease. Thalamus & Related Systems 1(3), 203 to 211.

Pollard, T., Moody, B. E., Lehman, L., Gow, B., Fernandes, C., Xie, C.,
Johnson, A., Mark, R. G., & Heldt, T. (2026). PhysioNet as a global platform
for biomedical research. Nature Health. https://doi.org/10.1038/s44360-026-00096-z

The catalogue is at https://physionet.org/content/tremordb/1.0.0/.
The bench checks all 101 records against RECORDS and the published SHA256 list.
The file descriptions give the length and 100 Hz sample rate for each record.
Each file has one finger velocity per sample. The scale to steering travel is a bench choice.

Tuning uses subjects 2, 4, 6, 8, 10, 12, 14 and 16.
Held out uses subjects 1, 5, 7, 9, 11, 13 and 15.
The catalogue describes 16 subjects. Subject 3 has no file, so the split is eight and seven.
Tuning has four subjects from each amplitude group. Held out has three high and four low.
Every recording from a subject stays in one set. Each recording has equal weight in the table.

Shake cut compares steering amplitude in the 3 to 12 Hz band before drive limits.
It uses the square root of summed power after removing the mean and tapering the ends.
Step delay is the time from a clean step of 0.40 steering travel to its first output of 0.20.
Zero means the first sample reached 0.20. The same step is measured for each recording.
Path error is the root mean square position gap across all ticks of each replay.
The reference uses the same drive with clean input and no filter.
Wall hits count distinct contact events on each replay.
Worst means the smallest shake cut or the largest delay, error or hit count.

Joystick amplitude scale chosen here. Remove the mean and set the peak to 0.30 of full steering travel. Interpolate to 200 Hz and hold the last sample.
Same doorway course and seed 42 for all rows. Forward stick holds 0.65 from 2 to 9 seconds and is zero otherwise.
Bench preset uses a 3.0 Hz cutoff, 4.0 to 8.0 Hz adaptive tones and a 0.8 learning gain.
Dead band 0.05, shaping exponent 1.0, speed limit 0.80 m/s, turn limit 1.0 rad/s, acceleration limits 0.60 m/s squared and 4.0 rad/s squared, command lifetime 20 ms.
Reference end x 4.537 m, wall hits 0.

| Set | Filter | Recordings | Shake cut median / worst (%) | Step delay median / worst (ms) | Path error median / worst (mm) | Wall hits median / worst |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| All | None | 101 | 0.00 / 0.00 | 0.00 / 0.00 | 1.30 / 295.92 | 0.00 / 0.00 |
| All | Fixed low pass | 101 | 54.66 / 41.41 | 35.00 / 35.00 | 0.00 / 127.71 | 0.00 / 0.00 |
| All | Adaptive Fourier | 101 | 56.04 / 15.13 | 0.00 / 0.00 | 0.80 / 113.70 | 0.00 / 0.00 |
| Tuning | None | 58 | 0.00 / 0.00 | 0.00 / 0.00 | 1.64 / 295.92 | 0.00 / 0.00 |
| Tuning | Fixed low pass | 58 | 54.24 / 41.41 | 35.00 / 35.00 | 0.00 / 127.71 | 0.00 / 0.00 |
| Tuning | Adaptive Fourier | 58 | 55.55 / 15.13 | 0.00 / 0.00 | 1.17 / 113.70 | 0.00 / 0.00 |
| Held out | None | 43 | 0.00 / 0.00 | 0.00 / 0.00 | 1.30 / 45.08 | 0.00 / 0.00 |
| Held out | Fixed low pass | 43 | 54.66 / 41.42 | 35.00 / 35.00 | 0.00 / 59.03 | 0.00 / 0.00 |
| Held out | Adaptive Fourier | 43 | 57.08 / 31.17 | 0.00 / 0.00 | 0.59 / 37.46 | 0.00 / 0.00 |

## Default for 3-E

Use Adaptive Fourier for the simulated chair. Use 4 to 8 Hz and a learning gain of 0.8.
Keep the 3 Hz fixed low pass as the other filtered option.

On the 43 held out drives, adaptive cut 2.42 percentage points more shake at the median.
Its worst path error was 21.57 mm smaller. The clean step reached halfway 35 ms sooner.
Fixed low pass cut 10.25 percentage points more shake in the worst recording and had
0.59 mm less median path error. All three modes had zero wall hits.
The default gives more weight to the worst path error and the response to a new command.

## What changed

The learner can predict motion that is absent from the input. On a clean 2 Hz turn,
subtracting that prediction caused 7.60% tracking error across the two axes.
Each axis now checks whether its predicted shake agrees with recent input after
removing the local mean. It scales back predictions with weak agreement and skips
those with negative agreement. The clean turn test measured 0.00% error at both gains.
The original T1 limits still pass. At gain 0.8 the adaptive filter cut 91.2% of the T1
6 Hz shake and reached half of the clean step on its first sample.

The original settings cut a median of 9.22% on the 58 tuning recordings.
The same settings cut 12.47% with the prediction check. Its worst cut changed
from a 3.78% increase in shake to a 0.77% cut.
On those recordings, a median of 72.5% of the power from 3 to 12 Hz lay inside 4 to 8 Hz.
In separate five second windows, the median span between peak frequencies was 2.7 Hz.
The largest and smallest shake amplitudes within a recording differed by a median factor of 2.49.
The original example `rofh/v4rof.rit` had 81.5% of its band power inside 4 to 8 Hz.
Its window peaks ran from 4.6 to 5.4 Hz. An in band peak can still move away from the learned tones.

Raising the gain from 0.08 to 0.8 lifted the tuning median from 12.47% to 55.55%
in the same 4 to 8 Hz band. Wider bands and other gains were tried only on the tuning subjects.
The chosen preset had the highest median cut among the settings tested that passed T1,
preserved the clean turn and recorded zero tuning wall hits. Gain 1.0 with the same band
failed the clean turn check and had two wall hits in one run.
The preset was fixed before running the held out recordings.

Each record is scaled to the same peak travel. These results describe this steering scale
and doorway course. Finger velocity at rest has no measured conversion to joystick input.

## Repeat

Run `make -s bench-report` for the table and `make -s bench-records` for each recording.
After building the bench, run `bash bench/report.sh --tuning 4 8 0.8` to replay only the tuning set.
Run `make -s bench-check` and `make -s test` to verify the report and the host tests.
