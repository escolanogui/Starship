#!/usr/bin/env python3
"""README graphs from docs/data/*.csv into docs/img/*-light.svg and *-dark.svg. Plain Python, no packages."""
import csv, os
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs")
MODES = {"light": dict(bg="#ffffff", hi="#191919", lo="#666666", grid="#e4e4e4", a="#257de0", b="#f47230", wash="#f3f3f3"),
         "dark": dict(bg="#0d1117", hi="#efefef", lo="#9c9c9c", grid="#262c36", a="#338ced", b="#e76624", wash="#161b22")}
W, H, L, R, T, B = 860, 440, 64, 136, 104, 58
def rows(name): return list(csv.DictReader(open(f"{ROOT}/data/{name}.csv")))
def text(x, y, s, c, size=15, anchor="start", weight=400): return f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" text-anchor="{anchor}" font-weight="{weight}" fill="{c}">{s}</text>'
def page(m, title, sub, body, desc):
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" role="img" font-family="system-ui,-apple-system,Segoe UI,Helvetica,Arial,sans-serif"><title>{title}</title><desc>{desc}</desc><rect width="{W}" height="{H}" rx="10" fill="{m["bg"]}"/>' + text(24, 38, title, m["hi"], 22, weight=600) + text(24, 62, sub, m["lo"], 15) + body + "</svg>\n"
def yaxis(m):
    s = ""
    for p in range(0, 101, 25):
        y = H - B - (H - T - B) * p / 100; s += f'<line x1="{L}" y1="{y:.1f}" x2="{W-R}" y2="{y:.1f}" stroke="{m["grid"]}"/>' + text(L - 10, y + 5, f"{p}%", m["lo"], 14, "end")
    return s
def legend(m, names):
    s, x = "", 24
    for n, c in zip(names, "ab"): s += f'<rect x="{x}" y="77" width="12" height="12" rx="3" fill="{m[c]}"/>' + text(x + 19, 88, n, m["hi"], 14); x += 45 + 8 * len(n)
    return s
def lines(m, series, xmax, ticks, xlabel, names):
    X = lambda x: L + (W - L - R) * x / xmax; Y = lambda y: H - B - (H - T - B) * y; s = yaxis(m)
    for x, t in ticks: s += text(X(x), H - B + 22, t, m["lo"], 14, "middle")
    s += text((L + W - R) / 2, H - 12, xlabel, m["lo"], 14, "middle"); ends = [Y(p[-1][1]) for p in series]
    gap = 20 - abs(ends[0] - ends[1]); off = [0, 0]
    if gap > 0: up = 0 if ends[0] <= ends[1] else 1; off[up], off[1 - up] = -gap / 2, gap / 2
    for p, c, n, e, o in zip(series, "ab", names, ends, off):
        s += f'<polyline fill="none" stroke="{m[c]}" stroke-width="2.5" stroke-linejoin="round" stroke-linecap="round" points="{" ".join(f"{X(x):.1f},{Y(y):.1f}" for x, y in p)}"/>'
        s += f'<circle cx="{X(p[-1][0]):.1f}" cy="{e:.1f}" r="5" fill="{m[c]}" stroke="{m["bg"]}" stroke-width="2"/>' + text(X(p[-1][0]) + 12, e + o + 5, f"{n} {p[-1][1]*100:.0f}%", m["hi"], 15, weight=600)
    return s, X
def save(name, f):
    os.makedirs(f"{ROOT}/img", exist_ok=True)
    for k, m in MODES.items(): open(f"{ROOT}/img/{name}-{k}.svg", "w").write(f(m))

def learning(m):
    d = rows("learning"); s = [[(0, 0)] + [(int(r["policy"]) / 1e6, float(r["rate"])) for r in d if r["vehicle"] == v] for v in ("booster", "ship")]
    s = [p[1:] for p in s]; b, _ = lines(m, s, 1000, [(0, "0"), (250, "250 million"), (500, "500 million"), (750, "750 million"), (1000, "1 billion")], "Training decisions", ("Booster", "Ship"))
    return page(m, "Catch rate during training", "500 evaluation flights per point, full conditions", legend(m, ("Booster", "Ship")) + b, "Line graph. Data: docs/data/learning.csv")
def wind(m):
    d = rows("wind"); s = [[(float(r["wind"]), float(r["rate"])) for r in d if r["vehicle"] == v] for v in ("booster", "ship")]
    b, X = lines(m, s, 30, [(w, f"{w*3.6:.0f}") for w in range(0, 31, 5)], "Mean wind speed, km/h", ("Booster", "Ship"))
    zone = f'<rect x="{X(15):.1f}" y="{T}" width="{X(30)-X(15):.1f}" height="{H-T-B}" fill="{m["wash"]}"/>' + text(X(30) - 10, T + 24, "Outside the training range", m["lo"], 14, "end")
    return page(m, "Catch rate against wind speed", "1,000 flights per point, no engine failures", legend(m, ("Booster", "Ship")) + zone + b, "Line graph. Data: docs/data/wind.csv")
save("learning", learning); save("wind", wind)
