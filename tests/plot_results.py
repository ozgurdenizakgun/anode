"""Plots the measurement JSON written by dsp_tests and bench_cpu.

    uv run --with matplotlib tests/plot_results.py [results-dir] [docs-dir]

Produces docs/aliasing.png, docs/aliasing_nonlinear.png and docs/cpu.png. Static images: axis and direct labels carry the
values; colours are the validated default categorical slots 1 and 2 on a white surface.
"""

import json
import sys
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt

SERIES_1 = "#257de0"  # blue
SERIES_2 = "#f47230"  # orange
TEXT = "#1f2328"
TEXT_2 = "#5c6370"
GRID = "#e4e7eb"

results = Path(sys.argv[1] if len(sys.argv) > 1 else "results")
docs = Path(sys.argv[2] if len(sys.argv) > 2 else "docs")
docs.mkdir(exist_ok=True)

plt.rcParams.update({
    "font.size": 10, "axes.edgecolor": GRID, "axes.labelcolor": TEXT_2, "xtick.color": TEXT_2,
    "ytick.color": TEXT_2, "axes.spines.top": False, "axes.spines.right": False,
    "axes.grid": True, "grid.color": GRID, "grid.linewidth": 0.8, "axes.axisbelow": True,
})

# --- aliasing --------------------------------------------------------------------------------------
data = json.loads((results / "aliasing.json").read_text())
pts = data["points"]
hz = [p["hz"] for p in pts]
mip = [p["mip_alias_db"] for p in pts]
naive = [p["naive_alias_db"] for p in pts]

fig, ax = plt.subplots(figsize=(8, 4.2), dpi=160)
ax.plot(hz, naive, color=SERIES_2, lw=2, marker="o", ms=5, label="single full-band table (no mipmaps)")
ax.plot(hz, mip, color=SERIES_1, lw=2, marker="o", ms=5, label="Anode: octave mipmaps + Hermite")
ax.set_xscale("log")
ax.set_xlabel("fundamental (Hz)")
ax.set_ylabel("non-harmonic energy, 20 Hz - 18 kHz (dB rel. total)")
ax.set_ylim(-100, 0)
ax.annotate(f"{naive[-1]:.0f} dB", (hz[-1], naive[-1]), xytext=(6, 0), textcoords="offset points", va="center", color=TEXT)
ax.annotate(f"worst {max(mip):.0f} dB", (hz[mip.index(max(mip))], max(mip)), xytext=(0, 10),
            textcoords="offset points", ha="center", color=TEXT)
ax.legend(frameon=False, loc="upper left", labelcolor=TEXT)
ax.set_title(f"Saw aliasing at {data['sample_rate']/1000:.0f} kHz ({data['fft_size']}-point Blackman-Harris FFT)",
             color=TEXT, loc="left", fontsize=11)
fig.tight_layout()
fig.savefig(docs / "aliasing.png")
plt.close(fig)

# --- CPU ---------------------------------------------------------------------------------------------
cpu = json.loads((results / "cpu.json").read_text())
sc = cpu["scenarios"]
names = [s["name"] for s in sc][::-1]
pct = [s["budget_pct"] for s in sc][::-1]
p99 = [s["p99_ms"] / cpu["budget_ms"] * 100 for s in sc][::-1]

fig, ax = plt.subplots(figsize=(8, 4.2), dpi=160)
bars = ax.barh(names, pct, color=SERIES_1, height=0.55)
for b, v, q in zip(bars, pct, p99):
    ax.text(b.get_width() + 0.4, b.get_y() + b.get_height() / 2, f"{v:.1f} %  (p99 {q:.1f} %)",
            va="center", color=TEXT, fontsize=9)
ax.set_xlim(0, max(p99) * 1.45)
ax.set_xlabel(f"% of the {cpu['budget_ms']:.2f} ms budget per {cpu['block']}-sample block (mean)")
ax.grid(axis="y", visible=False)
ax.set_title(f"CPU on {cpu['cpu']} (single thread, {cpu['sample_rate']/1000:.0f} kHz)", color=TEXT, loc="left", fontsize=11)
fig.tight_layout()
fig.savefig(docs / "cpu.png")
plt.close(fig)

# --- aliasing after the mip read: warp / folded table / Thermion, v1 vs v1.1 ---------------------
nl_path, v1_path = results / "aliasing_nonlinear.json", results / "aliasing_nonlinear_v1.json"
if nl_path.exists():
    nl = json.loads(nl_path.read_text())
    old = {r["name"]: r for r in json.loads(v1_path.read_text())["series"]} if v1_path.exists() else {}
    musical = lambda r: max(p["alias_db"] for p in r["points"] if p["note"] <= 96)  # C3 - C7
    rows = nl["series"][::-1]
    labels = [r["name"] for r in rows]
    now = [musical(r) for r in rows]
    before = [musical(old[r["name"]]) if r["name"] in old else None for r in rows]
    y = list(range(len(rows)))

    fig, ax = plt.subplots(figsize=(8.6, 6.6), dpi=160)
    for yi, a, b in zip(y, before, now):
        if a is not None and abs(a - b) > 1.0:
            ax.annotate("", xy=(b, yi), xytext=(a, yi), zorder=2,
                        arrowprops=dict(arrowstyle="-|>", color=GRID, lw=2, shrinkA=5, shrinkB=5, mutation_scale=9))
    ax.scatter([a for a in before if a is not None], [yi for yi, a in zip(y, before) if a is not None], s=46,
               facecolor="white", edgecolor=SERIES_2, linewidth=2, zorder=3, label="v1")
    ax.scatter(now, y, s=46, color=SERIES_1, edgecolor="white", linewidth=1.5, zorder=4, label="v1.1 (4x warp path, Thermion pre-filter)")
    ref = next(m for r, m in zip(rows, now) if r["group"] == "reference")
    ax.axvline(ref, color=TEXT_2, lw=1, ls=(0, (4, 3)), zorder=0)
    ax.text(ref, len(rows) - 0.35, f" plain saw {ref:.0f} dB", color=TEXT_2, fontsize=8, va="bottom")
    ax.axvline(-50, color=TEXT_2, lw=1, ls=(0, (1, 2)), zorder=0)
    ax.text(-50, len(rows) - 0.35, " -50 dB", color=TEXT_2, fontsize=8, va="bottom")
    ax.set_yticks(y)
    ax.set_yticklabels(labels, fontsize=8.5, color=TEXT)
    groups = [r["group"] for r in rows]
    for i in range(1, len(groups)):
        if groups[i] != groups[i - 1]:
            ax.axhline(i - 0.5, color=GRID, lw=1.2)
    ax.grid(axis="y", visible=False)
    ax.set_xlim(-100, 3)
    ax.set_ylim(-0.7, len(rows) + 0.4)
    ax.set_xlabel("worst of C3 - C7: non-harmonic energy 20 Hz - 18 kHz (dB rel. total), lower is cleaner")
    ax.legend(frameon=False, loc="lower left", bbox_to_anchor=(0, 1.0), ncol=2, labelcolor=TEXT, fontsize=8.5,
              borderaxespad=0.2, handletextpad=0.3, columnspacing=1.6)
    ax.set_title(f"Aliasing after the mip read at {nl['sample_rate']/1000:.0f} kHz (Thermion: tape 0.3, -6 dBFS in)",
                 color=TEXT, loc="left", fontsize=11, pad=26)
    fig.tight_layout()
    fig.savefig(docs / "aliasing_nonlinear.png")
    plt.close(fig)
    print(f"wrote {docs / 'aliasing_nonlinear.png'}")

print(f"wrote {docs / 'aliasing.png'} and {docs / 'cpu.png'}")

# --- demo clips: waveform + spectrogram per WAV in docs/demos ----------------------------------------
import wave

import numpy as np
from matplotlib.colors import LinearSegmentedColormap

demo_dir = docs / "demos"
manifest = demo_dir / "demos.json"
if manifest.exists():
    # sequential, one hue: white (quiet) -> dark blue (loud), on the white surface
    level_cmap = LinearSegmentedColormap.from_list("level", ["#ffffff", "#bcd8f6", SERIES_1, "#0d3a73"])
    for clip in json.loads(manifest.read_text())["clips"]:
        path = demo_dir / clip["file"]
        with wave.open(str(path), "rb") as w:
            assert w.getsampwidth() == 3, "expected 24-bit"
            rate, channels, frames = w.getframerate(), w.getnchannels(), w.getnframes()
            raw = np.frombuffer(w.readframes(frames), dtype=np.uint8).reshape(-1, 3)
        ints = (raw[:, 0].astype(np.int32) | (raw[:, 1].astype(np.int32) << 8) | (raw[:, 2].astype(np.int32) << 16))
        ints = np.where(ints >= 1 << 23, ints - (1 << 24), ints)
        audio = (ints / float(1 << 23)).reshape(-1, channels)
        mid = audio.mean(axis=1)
        t = np.arange(len(mid)) / rate

        fig, (ax_w, ax_s) = plt.subplots(2, 1, figsize=(9, 5.6), height_ratios=[1, 2.2], sharex=True,
                                         constrained_layout=True)
        fig.suptitle(f"{clip['file']}  ·  preset \"{clip['preset']}\"", color=TEXT, fontsize=11, x=0.01, ha="left")

        # waveform: min / max per column, so peaks are not lost to decimation
        cols = 1600
        edges = np.linspace(0, len(mid), cols + 1).astype(int)
        lo = np.array([mid[a:b].min() for a, b in zip(edges[:-1], edges[1:])])
        hi = np.array([mid[a:b].max() for a, b in zip(edges[:-1], edges[1:])])
        tc = edges[:-1] / rate
        ax_w.fill_between(tc, lo, hi, color=SERIES_1, linewidth=0)
        ax_w.set_ylim(-1, 1)
        ax_w.set_yticks([-1, 0, 1])
        ax_w.set_ylabel("(L+R)/2")
        ax_w.text(0.995, 0.93, f"peak {clip['peak_dbfs']:.1f} dBFS · RMS {clip['rms_dbfs']:.1f} dBFS",
                  transform=ax_w.transAxes, ha="right", va="top", color=TEXT_2, fontsize=9)

        # spectrogram: 4096-point Hann, hop 512, dB re full-scale sine
        n, hop = 4096, 512
        win = np.hanning(n)
        frames_idx = range(0, len(mid) - n, hop)
        spec = np.array([np.abs(np.fft.rfft(mid[i:i + n] * win)) for i in frames_idx]).T
        spec_db = 20 * np.log10(np.maximum(spec * 2 / win.sum(), 1e-6))
        freqs = np.fft.rfftfreq(n, 1 / rate)
        times = (np.array(list(frames_idx)) + n / 2) / rate
        keep = freqs >= 20
        mesh = ax_s.pcolormesh(times, freqs[keep], spec_db[keep], cmap=level_cmap, vmin=-100, vmax=-10,
                               shading="auto", rasterized=True)
        ax_s.set_yscale("log")
        ax_s.set_ylim(20, rate / 2)
        ax_s.set_yticks([50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000])
        ax_s.set_yticklabels(["50", "100", "200", "500", "1k", "2k", "5k", "10k", "20k"])
        ax_s.set_ylabel("Hz")
        ax_s.set_xlabel("time (s)")
        ax_s.grid(False)
        cbar = fig.colorbar(mesh, ax=ax_s, pad=0.01, aspect=30)
        cbar.set_label("dBFS (per bin, re full-scale sine)", color=TEXT_2)
        cbar.outline.set_visible(False)

        out = demo_dir / (path.stem + ".png")
        fig.savefig(out, dpi=150)
        plt.close(fig)
        print(f"wrote {out}")
