# Doorway drive

From the project folder in WSL, run `make -s bench-report` to replay the drive.
Run `make -s bench-check` to check the report against a fresh repeat.
The two step fixture remains available through `make test`.

The bench fetches the original rest recording at test time using the C3 script.
It checks the file before replay. It stores the download in a temporary build folder and removes it when the run ends.
The drive adds the recording to the steering axis. Forward motion follows the same fixed plan in every run.
The chosen amplitude scale and the exact settings are in the [bench report](../bench/report.md).

The bench uses the shared filter and drive limit functions and the shared loop rate.
The live loop was a placeholder when this report was measured. Use the recorded preset when checking the two paths together.
The replay represents one recorded finger at rest on one simulated course.

Contains information from Effect of Deep Brain Stimulation on Parkinsonian Tremor.
Beuter, A., Titcombe, M. S., & Glass, L. (2001). Version 1.0.0. PhysioNet.
[Dataset](https://doi.org/10.13026/C2D097)
[Open Data Commons Attribution License version 1.0](https://physionet.org/content/tremordb/view-license/1.0.0/)
[PhysioNet citation](https://doi.org/10.1038/s44360-026-00096-z)
