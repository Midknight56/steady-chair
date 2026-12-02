# Doorway drive

From the project folder in WSL, run `make -s bench-report` to replay the drive.
Run `make -s bench-records` for the three replay rows per recording.
Run `make -s bench-check` to check the summary against those rows and repeat the replay.
The two step fixture remains available through `make test`.

The bench fetches PhysioNet tremordb version 1.0.0 at test time.
It checks all 101 rest recordings against the catalogue and the published checksums.
It removes the temporary download and traces at the end of the run.
Each drive adds one recording to the steering axis. Forward motion follows the same fixed plan.
The [bench report](../bench/report.md) gives the amplitude scale, filter settings and source credit.

The bench uses the shared filter and drive limit functions and the shared loop rate.
The replay represents finger motion at rest mapped to steering on one simulated course.

Contains information from Effect of Deep Brain Stimulation on Parkinsonian Tremor.
Beuter, A., Titcombe, M. S., & Glass, L. (2001). Version 1.0.0. PhysioNet.
[Dataset](https://doi.org/10.13026/C2D097)
[Open Data Commons Attribution License version 1.0](https://physionet.org/content/tremordb/view-license/1.0.0/)
[PhysioNet citation](https://doi.org/10.1038/s44360-026-00096-z)
