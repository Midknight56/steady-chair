from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
results = (ROOT / "src/guard/t5-age-after.txt").read_text(encoding="utf-8")
_, _, table = results.partition("\nDelay (ms)\t")
rows = [tuple(map(int, line.split("\t")[:3]))
        for line in table.split("\n\n", 1)[0].splitlines()[1:]]
if [delay for delay, _, _ in rows] != list(range(0, 101, 10)):
    raise SystemExit("Expected delay rows from 0 to 100 ms in steps of 10 ms")

left, top, width, height = 82, 104, 604, 220
bottom = top + height
limit = 10000
svg = [
    '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 720 396" role="img"'
    ' aria-labelledby="title desc">',
    '<title id="title">Falls and false stops by sensor delay</title>',
    '<desc id="desc">Falls and false stops over 10,000 approaches at each delay, '
    'with a 50 ms sensor age limit.</desc>',
    '<rect width="720" height="396" fill="#fff"/>',
    '<g font-family="sans-serif" fill="#243341" font-size="13">',
    '<text x="28" y="36" font-size="24" font-weight="bold">Sensor delay with a 50 ms limit</text>',
    '<text x="28" y="61">10,000 stair and kerb approaches per delay</text>',
]

for count in range(0, limit + 1, 2500):
    y = bottom - count * height / limit
    svg.append(f'<path d="M{left} {y:g}h{width}" stroke="#cbd5df"/>')
    svg.append(f'<text x="{left - 10}" y="{y + 4:g}" text-anchor="end">{count:,}</text>')

for delay, _, _ in rows:
    x = left + delay * width / 100
    svg.append(f'<path d="M{x:g} {bottom}v5" stroke="#8797a6"/>')
    svg.append(f'<text x="{x:g}" y="{bottom + 21}" text-anchor="middle">{delay}</text>')

svg.append('<text x="384" y="376" text-anchor="middle">Sensor delay (ms)</text>')
for column, color, label, legend_x in (
    (2, "#a74418", "False stops", 460), (1, "#136989", "Falls", 605)
):
    points = [(left + row[0] * width / 100, bottom - row[column] * height / limit)
              for row in rows]
    coords = " ".join(f"{x:g},{y:g}" for x, y in points)
    dash = ' stroke-dasharray="5 5"' if column == 1 else ""
    svg.append(f'<polyline points="{coords}" fill="none" stroke="{color}" stroke-width="3"{dash}/>')
    svg.append(f'<path d="M{legend_x} 58h26" stroke="{color}" stroke-width="3"{dash}/>')
    svg.append(f'<text x="{legend_x + 34}" y="62">{label}</text>')

svg.append("</g></svg>")
(ROOT / "evidence/sensor-age.svg").write_text("\n".join(svg) + "\n", encoding="utf-8")
