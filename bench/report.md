# Steady Chair 0.1 filter bench

Contains information from Effect of Deep Brain Stimulation on Parkinsonian Tremor,
made available under the Open Data Commons Attribution License version 1.0.
https://physionet.org/content/tremordb/view-license/1.0.0/

Beuter, A., Titcombe, M. S., & Glass, L. (2001). Effect of Deep Brain
Stimulation on Parkinsonian Tremor (version 1.0.0). PhysioNet.
https://doi.org/10.13026/C2D097

Pollard, T., Moody, B. E., Lehman, L., Gow, B., Fernandes, C., Xie, C.,
Johnson, A., Mark, R. G., & Heldt, T. (2026). PhysioNet as a global platform
for biomedical research. Nature Health. https://doi.org/10.1038/s44360-026-00096-z

Source `rofh/v4rof.rit`. Right index finger at rest with stimulation and medication off.
SHA256 `3ae1c1ad2fa64c12726da22cbf897d8f176865de49da4807faf14b6a5b551255`.
6282 samples at an assumed 100 Hz. The file contains velocity in metres per second and has no rate field.
There is no measured conversion from the finger velocity to joystick travel.

Path error is the root mean square of the position gap at matching ticks.
The reference uses the same world and drive limits with clean input and no filter.
Wall hits count separate contact events. Elapsed time is the simulated replay duration.
Cut compares steering amplitude in the 3 to 12 Hz band before drive limits against the input.
It uses the square root of the ratio of the summed power after removing the mean and tapering the ends.
Delay measures time from a clean step of 0.40 steering travel to the first sample at or above 0.20.
This separate check runs before drive limits. A zero delay means that the first sample reached 0.20.
The path fingerprint covers every position and heading in tick order.

Joystick amplitude scale chosen here. Remove the mean and set the peak to 0.30 of full steering travel. Interpolate to 200 Hz and hold the last sample.
Same doorway course and seed 42 for all rows. Forward stick holds 0.65 from 2 to 9 seconds and is zero otherwise.
Bench preset uses a 3.0 Hz cutoff, 4.0 to 8.0 Hz adaptive tones and a 0.08 learning gain.
Dead band 0.05, shaping exponent 1.0, speed limit 0.80 m/s, turn limit 1.0 rad/s, acceleration limits 0.60 m/s squared and 4.0 rad/s squared, command lifetime 20 ms.
Reference end x 4.537 m, wall hits 0.

| Filter | Path error (m) | Simulated time (s) | Wall hits | Tremor cut (%) | Step delay (ms) | Path fingerprint |
| --- | ---: | ---: | ---: | ---: | ---: | --- |
| None | 0.009166 | 62.820 | 0 | 0.00 | 0.0 | d255d2b7ff753ad3 |
| Fixed low pass | 0.003891 | 62.820 | 0 | 46.68 | 35.0 | 560f229af2c1b7f8 |
| Adaptive Fourier | 0.018296 | 62.820 | 0 | 16.01 | 0.0 | 732215dd1614c42e |
