import csv
import json
import statistics
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
OUT = HERE / "figures"

text = (ROOT / "visualizer" / "trace.js").read_text()
TRACE = json.loads(text[text.index("{"):text.rindex("}") + 1])
RUNS = {run["id"]: run for run in TRACE["scenarios"]}
BENCH = list(csv.DictReader((ROOT / "results" / "bench.csv").open()))

NAMES = {
    "coop": "Cooperative",
    "rr-a": "Preemptive, 10\\,ms",
    "rr-b": "Preemptive, 2\\,ms",
    "block-u": "Blocking, uthreads",
    "block-p": "Blocking, pthreads",
    "cpu-p": "Busy, pthreads",
}


def lanes(run, top, span, width):
    out = []
    for i, thread in enumerate(run["threads"]):
        y = top - i * 0.32
        out.append(f"\\node[anchor=east,font=\\scriptsize] at (-0.05,{y:.3f}) {{{thread['name']}}};")
        out.append(f"\\fill[lane] (0,{y - 0.11:.3f}) rectangle ({width},{y + 0.11:.3f});")
        spans = [(seg, f"t{i + 1}") for seg in thread["segs"]]
        if thread["sleep"]:
            spans.append((thread["sleep"], "sleep"))
        for (start, end), style in spans:
            if start >= span:
                continue
            a = width * start / span
            b = width * min(end, span) / span
            out.append(f"\\fill[{style}] ({a:.3f},{y - 0.11:.3f}) rectangle ({max(b, a + 0.006):.3f},{y + 0.11:.3f});")
    return out


def axis(y, span, step, width):
    out = [f"\\draw ({0},{y:.3f}) -- ({width},{y:.3f});"]
    tick = 0
    while tick <= span + 1e-9:
        x = width * tick / span
        out.append(f"\\draw ({x:.3f},{y:.3f}) -- ({x:.3f},{y - 0.06:.3f}) node[below,font=\\scriptsize] {{{tick:g}}};")
        tick += step
    return out


def picture(lines):
    styles = ("t1/.style={fill=thread1}, t2/.style={fill=thread2}, t3/.style={fill=thread3}, "
              "lane/.style={fill=black!5}, sleep/.style={pattern=north east lines, pattern color=black!45}")
    return "\\begin{tikzpicture}[" + styles + "]\n" + "\n".join(lines) + "\n\\end{tikzpicture}\n"


def schedule_figure():
    width = 7.6
    out = []
    top = 0.0
    for key, span, step in (("coop", 1300, 200), ("rr-a", 90, 10), ("rr-b", 18, 2)):
        if key == "coop":
            span = int(RUNS[key]["total"] // 100 + 1) * 100
        title = NAMES[key] + (f" (first {span:g}\\,ms)" if key != "coop" else " (whole run)")
        out.append(f"\\node[anchor=west,font=\\scriptsize\\bfseries] at (-0.35,{top + 0.3:.3f}) {{{title}}};")
        out += lanes(RUNS[key], top, span, width)
        out += axis(top - 0.84, span, step, width)
        top -= 1.8
    (OUT / "schedule.tex").write_text(picture(out))


def blocking_figure():
    width = 15.8
    span = (int(max(RUNS["block-u"]["total"], RUNS["block-p"]["total"]) // 500) + 1) * 500
    out = []
    top = 0.0
    for key in ("block-u", "block-p"):
        run = RUNS[key]
        out.append(f"\\node[anchor=west,font=\\scriptsize\\bfseries] at (-0.35,{top + 0.3:.3f}) {{{NAMES[key]}}};")
        out += lanes(run, top, span, width)
        end = run["threads"][1]["segs"][-1][1]
        x = width * end / span
        side = "east" if x > width / 2 else "west"
        out.append(f"\\draw[thick] ({x:.3f},{top + 0.42:.3f}) -- ({x:.3f},{top - 0.45:.3f});")
        out.append(f"\\node[anchor={side},font=\\scriptsize] at ({x:.3f},{top + 0.3:.3f}) {{T2 done at {end:.0f}\\,ms}};")
        top -= 1.55
    out += axis(top + 0.7, span, 500, width)
    out.append(f"\\node[anchor=east,font=\\scriptsize] at (-0.05,{top + 0.5:.3f}) {{ms}};")
    (OUT / "blocking.tex").write_text(picture(out))


def bars(title, groups, labels, fmt, top):
    height = 3.0
    out = [f"\\node[font=\\scriptsize\\bfseries] at (2.35,{height + 0.55}) {{{title}}};",
           "\\draw (0,0) -- (4.7,0);"]
    slot = 4.7 / len(groups)
    for i, (u, p) in enumerate(groups):
        x = i * slot + slot / 2
        for dx, value, style in ((-0.34, u, "fill=thread1"), (0.04, p, "fill=black!30")):
            h = height * value / top
            out.append(f"\\fill[{style}] ({x + dx:.3f},0) rectangle ({x + dx + 0.3:.3f},{h:.3f});")
            out.append(f"\\node[anchor=west,rotate=90,font=\\tiny] at ({x + dx + 0.15:.3f},{h + 0.02:.3f}) {{{fmt.format(value)}}};")
        out.append(f"\\node[below,font=\\scriptsize] at ({x:.3f},0) {{{labels[i]}}};")
    return "\\begin{tikzpicture}\n" + "\n".join(out) + "\n\\end{tikzpicture}"


def rows(name):
    return [(float(r["uthreads"]), float(r["pthreads"]), r["param"]) for r in BENCH if r["test"] == name]


def bench_figure():
    parts = []
    data = rows("create_per_thread")
    parts.append(bars("(a) Create and join, \\textmu s per thread", [(u, p) for u, p, _ in data],
                      [f"N={n}" for _, _, n in data], "{:.1f}", 64))
    data = rows("switch")
    parts.append(bars("(b) One switch, ns", [(u, p) for u, p, _ in data], ["2 threads"], "{:.0f}", 920))
    data = rows("cpu")
    parts.append(bars("(c) CPU-bound job, ms", [(u, p) for u, p, _ in data],
                      [f"T={n}" for _, _, n in data], "{:.0f}", 1120))
    key = ("\\par\\vspace{2pt}{\\scriptsize\\textcolor{thread1}{\\rule{8pt}{6pt}}~uthreads\\quad"
           "\\textcolor{black!30}{\\rule{8pt}{6pt}}~pthreads}")
    (OUT / "bench.tex").write_text("\\hfill\n".join(parts) + key + "\n")


def metrics_table():
    out = []
    for key, name in NAMES.items():
        run = RUNS[key]
        first = [t["segs"][0][0] for t in run["threads"]]
        done = [t["segs"][-1][1] for t in run["threads"]]
        switches = "kernel" if run["switches"] is None else f"{run['switches']}"
        cells = [name, f"{run['total']:.0f}", switches]
        cells += [f"{v:.0f}" for v in first] + [f"{statistics.mean(first):.0f}"]
        cells += [f"{v:.0f}" for v in done] + [f"{statistics.mean(done):.0f}"]
        out.append(" & ".join(cells) + " \\\\")
    (OUT / "metrics.tex").write_text("\n".join(out) + "\n")


def numbers():
    def mean_first(key):
        return statistics.mean(t["segs"][0][0] for t in RUNS[key]["threads"])

    def mean_done(key):
        return statistics.mean(t["segs"][-1][1] for t in RUNS[key]["threads"])

    def turn(key):
        return statistics.median(b - a for t in RUNS[key]["threads"] for a, b in t["segs"])

    def second_done(key):
        return RUNS[key]["threads"][1]["segs"][-1][1]

    values = {
        "RecDate": TRACE["made"][:10],
        "RespCoop": f"{mean_first('coop'):.0f}",
        "RespTen": f"{mean_first('rr-a'):.0f}",
        "RespTwo": f"{mean_first('rr-b'):.0f}",
        "TurnCoop": f"{mean_done('coop'):.0f}",
        "TurnTen": f"{mean_done('rr-a'):.0f}",
        "TurnTwo": f"{mean_done('rr-b'):.0f}",
        "SwCoop": f"{RUNS['coop']['switches']}",
        "SwTen": f"{RUNS['rr-a']['switches']}",
        "SwTwo": f"{RUNS['rr-b']['switches']}",
        "SliceTen": f"{turn('rr-a'):.1f}",
        "SliceTwo": f"{turn('rr-b'):.1f}",
        "SecondU": f"{second_done('block-u'):.0f}",
        "SecondP": f"{second_done('block-p'):.0f}",
    }
    (OUT / "numbers.tex").write_text("".join(f"\\newcommand{{\\{k}}}{{{v}}}\n" for k, v in values.items()))


OUT.mkdir(exist_ok=True)
schedule_figure()
blocking_figure()
bench_figure()
metrics_table()
numbers()
