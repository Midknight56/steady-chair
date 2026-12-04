#!/usr/bin/env python3
import argparse
from dataclasses import dataclass
from html import escape
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import math
import os
from pathlib import Path
import secrets
import subprocess
import tempfile
from types import MappingProxyType
from urllib.parse import parse_qs


ROOT = Path(__file__).resolve().parents[2]
TOOL = ROOT / "build/host/chair-clinic-tool"
SAMPLE_HZ = 200
SAMPLE_COUNT = 30 * SAMPLE_HZ
FREQUENCIES = tuple(i / 10 for i in range(30, 121))
PROFILES = {"room": ("Room", 0.4, 0.6, 0.3, 2.0),
            "travel": ("Travel", 0.8, 1.0, 0.6, 4.0)}
FILTER_BOUNDS = {"low_pass_hz": (2, 5), "tremor_min_hz": (3, 12),
                 "tremor_max_hz": (3, 12), "adaptation_gain": (0.08, 0.8)}
FILTER_FIELDS = ("kind", *FILTER_BOUNDS)
FILTERS = ("None", "Fixed low pass", "Adaptive Fourier")
REACTION_S, BRAKE_MPS2, MARGIN_M = 0.10, 2.0, 0.18
REASONS = ("None", "Stale input", "Stale sensors", "Drop ahead", "Tilt",
           "Filter lost", "Input lost", "Operator stop")
VETO_LEVELS = ("None", "Slow", "Stop")


def read_trace(lines):
    trace = []
    previous = None
    for line in lines:
        fields = line.split()
        if len(trace) == SAMPLE_COUNT or len(fields) != 3:
            raise ValueError("Expected 6000 rows with sequence, steering and forward input.")
        seq, x, y = int(fields[0]), float(fields[1]), float(fields[2])
        if (not 0 <= seq <= 0xffffffff or
                (previous is not None and seq != ((previous + 1) & 0xffffffff)) or
                not (-1 <= x <= 1 and -1 <= y <= 1)):
            raise ValueError("Use consecutive samples with both axes in the range −1 to 1.")
        trace.append((x, y))
        previous = seq
    if len(trace) != SAMPLE_COUNT:
        raise ValueError("Use exactly 30 seconds at 200 Hz.")
    return trace


WINDOW = tuple(0.5 - 0.5 * math.cos(math.tau * i / (SAMPLE_COUNT - 1))
               for i in range(SAMPLE_COUNT))
WINDOW_SUM = sum(WINDOW)


def spectrum(trace):
    mean = math.fsum(x for x, _ in trace) / len(trace)
    samples = [(x - mean) * window for (x, _), window in zip(trace, WINDOW, strict=True)]
    result = []
    for hz in FREQUENCIES:
        omega = math.tau * hz / SAMPLE_HZ
        cosine = math.cos(omega)
        recent = older = 0.0
        for x in samples:
            recent, older = x + 2 * cosine * recent - older, recent
        power = recent ** 2 + older ** 2 - 2 * cosine * recent * older
        result.append((hz, 2 * math.sqrt(max(0, power)) / WINDOW_SUM))
    return result


def model(bins):
    """Choose a filter and center its adaptive band on the observed peak."""
    peak, amplitude = max(bins, key=lambda row: row[1])
    return json.dumps({
        "kind": 2 if amplitude >= 0.02 else 1,
        "low_pass_hz": 3,
        "tremor_min_hz": max(3, peak - 2),
        "tremor_max_hz": min(12, peak + 2),
        "adaptation_gain": 0.8,
    })


def unique_fields(pairs):
    values = dict(pairs)
    if len(values) != len(pairs):
        raise ValueError("Repeated field.")
    return values


def proposal_settings(profile, output):
    if profile not in PROFILES or not isinstance(output, str) or len(output) > 1024:
        raise ValueError("Invalid profile or model output.")
    data = json.loads(output, object_pairs_hook=unique_fields)
    if not isinstance(data, dict) or data.keys() != set(FILTER_FIELDS):
        raise ValueError("The model must return exactly the filter settings.")
    if type(data["kind"]) is not int or data["kind"] not in (1, 2):
        raise ValueError("Invalid filter kind.")
    for name, (low, high) in FILTER_BOUNDS.items():
        value = data[name]
        if type(value) not in (int, float) or not low <= value <= high:
            raise ValueError(f"{name} must be from {low} to {high}.")
    if data["tremor_min_hz"] > data["tremor_max_hz"]:
        raise ValueError("The lower frequency exceeds the upper frequency.")
    _, speed, turn, accel, turn_accel = PROFILES[profile]
    return {
        **data, "sample_hz": SAMPLE_HZ, "valid_ms": 100, "dead_band": 0.05,
        "shaping_exponent": 1, "max_speed_mps": speed, "max_turn_radps": turn,
        "max_accel_mps2": accel, "max_turn_accel_radps2": turn_accel,
    }


@dataclass(frozen=True)
class Proposal:
    revision: str
    profile: str
    settings: MappingProxyType


class Proposals:
    def __init__(self, destination):
        self.destination = destination
        self.pending = None

    def propose(self, profile, bins, predict=model):
        self.pending = None
        settings = proposal_settings(profile, predict(bins))
        self.pending = Proposal(secrets.token_urlsafe(32), profile, MappingProxyType(settings))
        return self.pending

    def approve(self, revision):
        pending = self.pending
        if pending is None or revision != pending.revision:
            raise ValueError("Review the current proposal before approving.")
        settings = dict(pending.settings)
        model_output = json.dumps({field: settings[field] for field in FILTER_FIELDS})
        if proposal_settings(pending.profile, model_output) != settings:
            raise ValueError("The settings no longer match the profile limits.")
        # Publish in one rename so a reader cannot see a partial record.
        with tempfile.NamedTemporaryFile(mode="w", dir=self.destination.parent,
                                         delete=False) as output:
            draft = Path(output.name)
            try:
                json.dump(settings, output, allow_nan=False)
                output.write("\n")
                output.flush()
                os.fsync(output.fileno())
                output.close()
                draft.replace(self.destination)
            finally:
                draft.unlink(missing_ok=True)
        self.pending = None


def tool(*args, samples=None):
    result = subprocess.run([TOOL, *map(str, args)], input=samples, capture_output=True,
                            text=True, timeout=5, check=True)
    return result.stdout


def fit(trace, settings):
    cleaned = tool("fit", *(settings[field] for field in FILTER_FIELDS),
                   samples="".join(f"{x} {y}\n" for x, y in trace))
    return spectrum(read_trace(f"{i} {row}" for i, row in enumerate(cleaned.splitlines())))


def table(headers, rows):
    cells = "".join("<th scope='col'>" + escape(str(value)) + "</th>" for value in headers)
    body = "".join("<tr>" + "".join("<td>" + escape(str(value)) + "</td>" for value in row)
                   + "</tr>" for row in rows)
    return f'<div class="wide"><table><thead><tr>{cells}</tr></thead><tbody>{body}</tbody></table></div>'


def report(path):
    content = path.read_text(encoding="utf-8")
    lines = [line.strip("| ").split("|") for line in content.splitlines()
             if line.startswith("| ")]
    rows = [[value.strip() for value in line] for line in lines]
    if len(rows) < 3 or rows[0][:2] != ["Set", "Filter"]:
        raise ValueError("Expected a measured bench report with a filter table.")
    if any(len(row) != len(rows[0]) for row in rows):
        raise ValueError("The measured report table has a missing cell.")
    return (table(rows[0], rows[2:]) +
            f'<details><summary>Bench methods and data sources</summary><pre>{escape(content)}</pre></details>')


def state_panel(path):
    if path is None:
        return "<p>Load a controller snapshot to show state and stop distance.</p>"
    state = json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=unique_fields)

    def integer(key, top):
        value = state[key]
        if type(value) is not int or not 0 <= value <= top:
            raise ValueError("Invalid state record.")
        return value

    def measure(key):
        value = state[key]
        if type(value) not in (int, float) or not math.isfinite(value):
            raise ValueError("Invalid state record.")
        return value

    tick = integer("sensor_tick", 0xffffffff)
    recorded_time = integer("sensor_time_ns", 0xffffffffffffffff)
    applied = measure("speed_mps")
    rows = [
        ("Applied sequence", integer("seq", 0xffffffff)),
        ("Applied speed", f"{applied:.3f} m/s"),
        ("Applied turn", f"{measure('turn_radps'):.3f} rad/s"),
        ("Command lifetime", f"{integer('valid_ms', 3000)} ms"),
        ("Brake", "On" if integer("braked", 1) else "Off"),
        ("Drive reason", REASONS[integer("reason", len(REASONS) - 1)]),
        ("Guard command", VETO_LEVELS[integer("veto_level", len(VETO_LEVELS) - 1)]),
        ("Guard reason", REASONS[integer("veto_reason", len(REASONS) - 1)]),
    ]
    if not tick:
        return "<p>Snapshot. No sensor sample yet.</p>" + table(("Input", "Value"), rows)
    left, right = measure("left_mps"), measure("right_mps")
    speed = max(abs(applied), abs(left), abs(right))
    distance = float(tool("stop", speed, REACTION_S, BRAKE_MPS2, MARGIN_M))
    rows.extend((
        ("Chair time", f"{recorded_time / 1e9:.3f} s"),
        ("Drop clearance, left and right", f"{measure('drop_left_m'):.3f} / {measure('drop_right_m'):.3f} m"),
        ("Pitch and roll", f"{measure('pitch_rad'):.3f} / {measure('roll_rad'):.3f} rad"),
        ("Wheel speeds, left and right", f"{left:.3f} / {right:.3f} m/s"),
        ("Speed magnitude used", f"{speed:.3f} m/s"),
        ("Reaction time", f"{REACTION_S:.2f} s"),
        ("Braking rate", f"{BRAKE_MPS2:.2f} m/s²"),
        ("Margin", f"{MARGIN_M:.2f} m"),
        ("Stop distance", f"{distance:.3f} m"),
    ))
    return (f"<p>Controller snapshot. World tick {tick}. The estimate uses the recorded speeds.</p>" +
            table(("Input", "Value"), rows))


def bars_html(values, top, label):
    """One bar per frequency bin. The bar height is the amplitude over the shared top value."""
    return "".join(
        f'<span title="{hz:.1f} Hz, {value:.3f}" style="height:{100 * value / (top or 1):.2f}%"></span>'
        for hz, value in values
    )


def page(token, bins, drive_report, state, pending, filtered, message):
    peak, amplitude = max(bins, key=lambda row: row[1])
    bars = bars_html(bins, amplitude, "raw")
    profiles = table(("Profile", "Speed", "Turn", "Acceleration", "Turn acceleration"),
                     ((label, f"{speed:.2f} m/s", f"{turn:.2f} rad/s",
                       f"{accel:.2f} m/s²", f"{turn_accel:.2f} rad/s²")
                      for label, speed, turn, accel, turn_accel in PROFILES.values()))
    chosen = pending.profile if pending is not None and filtered is not None else None
    options = "".join(f'<option value="{key}"{" selected" if key == chosen else ""}>{values[0]}</option>'
                      for key, values in PROFILES.items())
    token_field = f'<input type="hidden" name="token" value="{token}">'
    review = ""
    fit_form = f"""<form method="post" action="/propose">{token_field}
<label>Profile <select name="profile">{options}</select></label>
<button>Fit and review</button></form>"""
    after = ('<p class="hint">Choose a profile and press <strong>Fit and review</strong>. '
             'The filtered result appears here.</p>' + fit_form)
    winner = '<p class="winner">Press Fit and review to compare.</p>'
    if pending is not None and filtered is not None:
        settings = pending.settings
        after_peak = dict(filtered)[peak]
        rows = [
            ("Profile", PROFILES[pending.profile][0]), ("Filter", FILTERS[settings["kind"]]),
            ("Low pass cutoff", f'{settings["low_pass_hz"]:g} Hz'),
            ("Adaptive band", f'{settings["tremor_min_hz"]:g} to {settings["tremor_max_hz"]:g} Hz'),
            ("Adaptation gain", f'{settings["adaptation_gain"]:g}'),
            ("Dead band", f'{settings["dead_band"]:.0%} of stick travel'),
            ("Shaping exponent", settings["shaping_exponent"]),
            ("Reading rate", f'{settings["sample_hz"]} Hz'),
            ("Command lifetime", f'{settings["valid_ms"]} ms'),
            ("Raw steering amplitude at peak", f"{amplitude:.3f}"),
            ("Filtered steering amplitude at peak", f"{after_peak:.3f}"),
        ]
        review = f"""<section class="card review"><h3>Review proposal</h3>{table(("Setting or measure", "Value"), rows)}
        <form method="post" action="/approve">{token_field}
        <input type="hidden" name="revision" value="{pending.revision}">
        <button>Approve these settings</button></form></section>"""
        after = (f'<div class="plot after" role="img" aria-label="Steering spectrum after the filter, same scale">'
                 f'{bars_html(filtered, amplitude, "filtered")}</div>'
                 f'<div class="ticks"><span>3 Hz</span><span>6 Hz</span><span>9 Hz</span><span>12 Hz</span></div>'
                 f'<p class="big">{after_peak:.3f}</p><p class="unit">filtered steering at {peak:.1f} Hz</p>' + fit_form)
        if after_peak < amplitude:
            winner = (f'<p class="winner"><strong>{100 * (1 - after_peak / amplitude):.0f}% less</strong>'
                      f'steering at {peak:.1f} Hz with the {PROFILES[pending.profile][0]} profile</p>')
        else:
            winner = f'<p class="winner">No cut at {peak:.1f} Hz with this profile.</p>'
    status = f'<p role="status" class="status">{escape(message)}</p>' if message else ""
    return f"""<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Steady Chair Clinic</title><style>
:root {{ --page: #f6f2ea; --panel: #ffffff; --ink: #1f2a36; --muted: #5b6672; --blue: #2f6fdf;
  --blue-ink: #2459c4; --sun: #f2b134; --rule: #ddd5c4; --wash: #efe9dc;
  color-scheme: light; font: 18px/1.45 system-ui, sans-serif; background: var(--page); color: var(--ink); }}
* {{ box-sizing: border-box; }}
body {{ margin: 0; }}
main {{ max-width: 76rem; padding: 1.25rem clamp(1rem,4vw,2.5rem) 2rem; margin: auto; }}
header {{ display: flex; flex-wrap: wrap; align-items: baseline; gap: .25rem 1.25rem; margin-bottom: .75rem; }}
h1 {{ font-size: clamp(1.8rem,4vw,2.4rem); margin: 0; letter-spacing: -.02em; }}
h1::before {{ content: ""; display: inline-block; width: .55rem; height: 1.8rem; margin-right: .7rem;
  border-radius: 3px; background: var(--sun); vertical-align: -.25rem; }}
h2 {{ margin: 0 0 .5rem; font-size: 1.15rem; }}
h3 {{ margin: 0 0 .5rem; }}
header p {{ margin: 0; color: var(--muted); font-size: .95rem; }}
.card, section {{ padding: 1.1rem 1.4rem; background: var(--panel); border: 1px solid var(--rule); border-radius: 16px; }}
.compare {{ display: grid; gap: 1rem; align-items: stretch; margin-bottom: 1rem;
  grid-template-columns: minmax(0,1fr) minmax(0,1fr); }}
.compare .winner-cell {{ grid-column: 1 / -1; order: 3; }}
@media (min-width: 62rem) {{
  .compare {{ grid-template-columns: minmax(0,1fr) 9.5rem minmax(0,1fr); }}
  .compare .winner-cell {{ grid-column: auto; order: 0; }}
}}
.winner-cell {{ display: flex; align-items: center; justify-content: center; text-align: center; padding: .5rem; }}
.winner {{ margin: 0; font-size: .95rem; color: var(--muted); }}
.winner strong {{ display: block; font-size: 2rem; line-height: 1.1; color: var(--blue-ink); }}
.big {{ margin: .5rem 0 0; font-size: 4.2rem; line-height: 1; font-weight: 800; font-variant-numeric: tabular-nums; }}
.unit {{ margin: .2rem 0 0; color: var(--muted); }}
.hint {{ margin: 2rem 0; color: var(--muted); font-size: 1.05rem; }}
.status {{ margin: 0 0 1rem; border-left: .35rem solid var(--sun); padding: .6rem 1rem; background: var(--panel); border-radius: 8px; font-weight: 600; }}
.plot {{ display: flex; height: 6.5rem; align-items: end; gap: 1px; border-bottom: 2px solid var(--muted); }}
.plot span {{ flex: 1; background: var(--sun); }}
.plot.after span {{ background: var(--blue); }}
.ticks {{ display: flex; justify-content: space-between; color: var(--muted); font-size: .9rem; }}
.grid {{ display: grid; gap: 1rem; grid-template-columns: repeat(auto-fit,minmax(min(100%,27rem),1fr)); margin-bottom: 1rem; }}
.review {{ margin-bottom: 1rem; border-color: var(--blue); border-width: 2px; }}
.report {{ margin-top: 0; }}
.wide, pre {{ overflow: auto; }}
table {{ border-collapse: collapse; width: 100%; font-variant-numeric: tabular-nums; font-size: .95rem; }}
th, td {{ padding: .4rem .55rem; text-align: left; border-bottom: 1px solid var(--rule); }}
th {{ color: var(--muted); font-weight: 600; }}
form, details {{ margin-top: 1rem; }}
label {{ font-weight: 600; margin-right: .5rem; }}
button, select {{ font: inherit; font-weight: 700; padding: .6rem 1.3rem; border-radius: 999px; border: 2px solid var(--blue); }}
select {{ background: var(--panel); color: var(--ink); padding-right: 1rem; }}
button {{ background: var(--blue); color: #fff; cursor: pointer; }}
button:hover {{ background: var(--blue-ink); }}
button:focus-visible, select:focus-visible {{ outline: 3px solid var(--sun); outline-offset: 2px; }}
summary {{ cursor: pointer; color: var(--blue-ink); font-weight: 600; }}
</style></head><body><main>
<header><h1>Steady Chair Clinic</h1><p>Steady Chair is a research prototype, not a medical device.</p></header>
{status}
<div class="compare">
<section class="card"><h2>Joystick spectrum</h2>
<div class="plot" role="img" aria-label="Steering spectrum from 3 to 12 Hz. Peak at {peak:.1f} Hz.">{bars}</div>
<div class="ticks"><span>3 Hz</span><span>6 Hz</span><span>9 Hz</span><span>12 Hz</span></div>
<p class="big">{amplitude:.3f}</p><p class="unit">Steering amplitude at {peak:.1f} Hz, of full stick travel.</p></section>
<div class="winner-cell">{winner}</div>
<section class="card"><h2>After the filter</h2>{after}</section>
</div>
{review}
<div class="grid">
<section><h2>30 second fit</h2>
<p>6,000 readings at 200 Hz. The fit replays the recording through the proposed filter.</p>
<h3>Speed profiles</h3>{profiles}</section>
<section><h2>Drive state and stop distance</h2>{state}</section>
</div>
<section class="report"><h2>Measured drive report</h2>{drive_report}</section>
</main></body></html>"""


def serve(args, trace, drive_report):
    token = secrets.token_urlsafe(32)
    bins = spectrum(trace)
    proposals = Proposals(args.approved)
    filtered = None
    last_approved = None

    class ClinicHandler(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def render(self, status=200, message=None):
            try:
                state = state_panel(args.state)
            except (KeyError, ValueError, OSError, subprocess.SubprocessError):
                state = "<p>Controller snapshot is unavailable or invalid.</p>"
            content = page(token, bins, drive_report, state, proposals.pending, filtered,
                           message or last_approved).encode()
            self.send_response(status)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Security-Policy",
                             "default-src 'none'; style-src 'unsafe-inline'; form-action 'self'; frame-ancestors 'none'")
            self.send_header("Content-Length", str(len(content)))
            self.end_headers()
            self.wfile.write(content)

        def do_GET(self):
            if self.headers.get("Host") != host:
                self.send_error(403)
            elif self.path != "/":
                self.send_error(404)
            else:
                self.render()

        def do_POST(self):
            nonlocal filtered, last_approved
            if self.headers.get("Host") != host:
                self.send_error(403)
                return
            if self.path not in ("/propose", "/approve"):
                self.send_error(404)
                return
            try:
                length = int(self.headers.get("Content-Length", "0"))
                if not 0 < length <= 1024:
                    raise ValueError("Invalid form size.")
                raw = self.rfile.read(length).decode("utf-8")
                fields = parse_qs(raw, strict_parsing=True, max_num_fields=2)
                name = "profile" if self.path == "/propose" else "revision"
                if fields.keys() != {"token", name} or any(len(v) != 1 for v in fields.values()):
                    raise ValueError("Invalid form.")
                if fields["token"][0] != token:
                    self.send_error(403)
                    return
                value = fields[name][0]
                if self.path == "/propose":
                    pending = proposals.propose(value, bins)
                    try:
                        filtered = fit(trace, pending.settings)
                    except (ValueError, OSError, subprocess.SubprocessError):
                        proposals.pending = None
                        filtered = None
                        self.render(422, "The fit could not be measured.")
                        return
                    self.render(message="Fit ready for review.")
                else:
                    profile = proposals.pending.profile if proposals.pending else None
                    proposals.approve(value)
                    filtered = None
                    last_approved = f"Settings approved for the {PROFILES[profile][0]} profile."
                    self.render()
            except ValueError as error:
                self.render(400, str(error))
            except OSError:
                self.render(500, "Could not save the approved settings.")

    with HTTPServer(("127.0.0.1", args.port), ClinicHandler) as server:
        host = f"127.0.0.1:{server.server_port}"
        print(f"http://{host}/", flush=True)
        server.serve_forever()


def main():
    parser = argparse.ArgumentParser(description="Open the local Steady Chair clinic.")
    parser.add_argument("--trace", required=True, type=Path)
    parser.add_argument("--approved", required=True, type=Path)
    parser.add_argument("--state", type=Path)
    parser.add_argument("--report", type=Path, default=ROOT / "bench/report.md")
    parser.add_argument("--port", type=int, default=8765)
    args = parser.parse_args()
    if not TOOL.is_file():
        parser.error("Build the clinic with make host first.")
    if args.approved.resolve() in {path.resolve() for path in (args.trace, args.state, args.report) if path}:
        parser.error("Use a separate file for approved settings.")
    try:
        with args.trace.open(encoding="utf-8") as source:
            trace = read_trace(source)
        drive_report = report(args.report)
        serve(args, trace, drive_report)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
