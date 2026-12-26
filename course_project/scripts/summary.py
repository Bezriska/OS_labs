import csv
from pathlib import Path
from statistics import median, mean, stdev
import sys

labels = {
    "fixed": "Блоки по 128 Б",
    "random": "Случайные размеры",
    "shuffle": "Случайное освобождение",
    "holes": "Заполнение промежутков",
    "pressure": "Переполнение",
    "boundary": "Граница 256 Б",
}
algorithms = {"First Fit": "#116b80", "Buddy": "#bc4c26"}
source = Path(sys.argv[1])
groups = {(s, a): {} for s in labels for a in algorithms}
with source.open() as stream:
    for row in csv.DictReader(stream):
        group = groups[row["scenario"], row["algorithm"]]
        run = int(row["run"])
        if run in group:
            raise ValueError("Duplicate run")
        requested, occupied, free, largest = (int(row[k]) for k in
            ("requested", "occupied", "free_bytes", "largest_free"))
        pool = occupied + free
        if not (0 < requested <= occupied and 0 <= largest <= free):
            raise ValueError("Invalid memory statistics")
        group[run] = {
            "alloc_ns": float(row["alloc_ns"]),
            "free_ns": float(row["free_ns"]),
            "pool_used_pct": requested * 100 / pool,
            "payload_pct": requested * 100 / occupied,
            "external_pct": 100 * (1 - largest / free) if free else 0,
            "fail_pct": 100 * int(row["failed"]) / int(row["attempts"]),
        }

summary = {}
for key, runs in groups.items():
    if set(runs) != set(range(1, 16)):
        raise ValueError(f"Incomplete series: {key}")
    stats = {}
    for metric in runs[1]:
        values = [r[metric] for r in runs.values()]
        for func in (median, mean, stdev):
            stats[metric + "_" + func.__name__] = round(func(values), 3)
    summary[key] = stats

with source.with_suffix(".summary.csv").open("w", newline="") as stream:
    writer = csv.writer(stream)
    writer.writerow(["scenario", "algorithm", *stats])
    for key, values in summary.items():
        writer.writerow([*key, *values.values()])

svg = ['<svg xmlns="http://www.w3.org/2000/svg" width="1040" height="824" viewBox="0 0 1040 824">',
       '<rect width="100%" height="100%" fill="#f7f8fa"/>',
       '<g font-family="Arial, sans-serif" fill="#16293a">']

def text(x, y, value, size=15, weight=400):
    svg.append(f'<text x="{x}" y="{y}" font-size="{size}" font-weight="{weight}">{value}</text>')

text(30, 40, "First Fit и Buddy System", 26, 700)
text(30, 69, "Медианы 15 серий   /   Пул 1 МиБ   /   1 024 запроса в исходной серии", 16)
for j, (name, color) in enumerate(algorithms.items()):
    x = 777 + j * 128
    svg.append(f'<rect x="{x}" y="29" width="14" height="14" fill="{color}"/>')
    text(x + 21, 42, name, 16, 600)

for panel, (metric, title) in enumerate([
    ("alloc_ns", "Выделение, нс на попытку"),
    ("free_ns", "Освобождение, нс на блок"),
    ("payload_pct", "Полезная доля занятых блоков, %"),
    ("fail_pct", "Доля отказов, %"),
]):
    x = 20 + panel % 2 * 510
    y = 93 + panel // 2 * 339
    svg.append(f'<rect x="{x}" y="{y}" width="490" height="324" rx="10" fill="white"/>')
    text(x+15, y+30, title, 18, 600)
    for i, (scenario, label) in enumerate(labels.items()):
        top = y + 48 + i * 45
        text(x+14, top+18, label, 14)
        values = [summary[scenario, a][metric + "_median"] for a in algorithms]
        scale = 100 if metric.endswith("pct") else max(0.001, *values)
        for j, (value, color) in enumerate(zip(values, algorithms.values())):
            width = 196 * value / scale
            pos = top + j * 16
            svg.append(f'<rect x="{x+206}" y="{pos}" width="{width}" height="11" fill="{color}"/>')
            text(x+212+width, pos+10, f"{value:.2f}", 13)
text(30, 789, "Время показано в масштабе каждой пары. Длины полос сравнимы только внутри одной строки.", 15)
text(30, 812, "При переполнении время выделения включает отказы. В сценарии с промежутками измеряется повторное заполнение.", 14)
svg.append("</g></svg>")
source.with_suffix(".svg").write_text("\n".join(svg), encoding="utf-8")
