from pathlib import Path


def read_finger(path):
    return [float(line) for line in path.read_text().splitlines()]


def arm_subject_count(path):
    from scipy.io import loadmat

    return len(loadmat(path, simplify_cells=True)["data"])


def peak_hz(samples, rate):
    import numpy as np

    values = np.asarray(samples)
    tapered = (values - values.mean()) * np.hanning(len(values))
    power = np.abs(np.fft.rfft(tapered)) ** 2
    frequencies = np.fft.rfftfreq(len(values), 1 / rate)
    usable = (frequencies >= 0.5) & (frequencies <= 20)
    return float(frequencies[usable][power[usable].argmax()])


def main():
    data = Path(__file__).parent / "data"
    samples = read_finger(data / "v4rof.rit")
    rate = 100
    print(
        f"PhysioNet: {len(samples)} samples, {len(samples) / rate:.2f} s, "
        f"peak {peak_hz(samples, rate):.3f} Hz"
    )
    print(f"Zenodo: {arm_subject_count(data / 'database.mat')} subject entries")


if __name__ == "__main__":
    main()
