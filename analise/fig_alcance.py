"""Figura do teste de alcance para o Cap. 5: RSSI, SNR e taxa de entrega
contra a distância, uma curva por passada (SF e potência).

Entrada: os CSVs por distância que o tools/analyze_range.py exporta, um por
passada.

Uso:
    py analise/fig_alcance.py data/alcance-sf7.csv data/alcance-sf12.csv
    py analise/fig_alcance.py data/alcance-sf7.csv --out analise/figuras/alcance.png

Só biblioteca padrão + matplotlib. Mesmo estilo de coleta_noturna.png.
"""
import argparse
import csv
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = Path(__file__).resolve().parents[1]

VERDE = "#1a6e4a"
MARROM = "#b5651d"
AZUL = "#2c5f8a"
ROXO = "#6a4c93"
CORES = [VERDE, MARROM, AZUL, ROXO]
MARCAS = ["o", "s", "^", "D"]

ap = argparse.ArgumentParser(description=__doc__,
                             formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("csvs", nargs="+", help="CSVs do analyze_range.py, um por passada")
ap.add_argument("--out", default=str(ROOT / "analise" / "figuras" / "alcance.png"))
ap.add_argument("--titulo", default="Teste de alcance: quadro de 26 B, Ascon-128a, 916,8 MHz, BW 125 kHz")
args = ap.parse_args()


def num(text):
    return float(text) if text not in ("", None) else None


series = []
for path in args.csvs:
    rows = list(csv.DictReader(open(path, encoding="utf-8")))
    if not rows:
        continue
    rows.sort(key=lambda r: float(r["distancia_m"]))
    label = f"SF{rows[0]['sf']}, {rows[0]['tx_dbm']} dBm"
    series.append((label, rows))
if not series:
    raise SystemExit("nenhum CSV com dados")

fig, axes = plt.subplots(3, 1, figsize=(10, 7.6), sharex=True, dpi=300)
ax_rssi, ax_snr, ax_pdr = axes

for i, (label, rows) in enumerate(series):
    cor, marca = CORES[i % len(CORES)], MARCAS[i % len(MARCAS)]

    # RSSI e SNR: média com barra do mínimo ao máximo. Pontos sem nenhum quadro
    # recebido não têm RSSI nem SNR e só aparecem no painel de entrega.
    for ax, key in ((ax_rssi, "rssi"), (ax_snr, "snr")):
        pts = [(float(r["distancia_m"]), num(r[f"{key}_media"]),
                num(r[f"{key}_min"]), num(r[f"{key}_max"]))
               for r in rows if num(r[f"{key}_media"]) is not None]
        if not pts:
            continue
        x = [p[0] for p in pts]
        y = [p[1] for p in pts]
        err = [[p[1] - p[2] for p in pts], [p[3] - p[1] for p in pts]]
        ax.errorbar(x, y, yerr=err, color=cor, marker=marca, ms=5, lw=1.2,
                    capsize=3, label=label, zorder=4)

    x = [float(r["distancia_m"]) for r in rows]
    pdr = [100 * float(r["pdr"]) for r in rows]
    err = [[100 * (float(r["pdr"]) - float(r["pdr_ic95_lo"])) for r in rows],
           [100 * (float(r["pdr_ic95_hi"]) - float(r["pdr"])) for r in rows]]
    ax_pdr.errorbar(x, pdr, yerr=err, color=cor, marker=marca, ms=5, lw=1.2,
                    capsize=3, label=label, zorder=4)

for ax in axes:
    ax.set_xscale("log")
    ax.grid(True, which="both", alpha=0.3)

ax_rssi.set_ylabel("RSSI (dBm)")
ax_rssi.set_title(args.titulo, fontsize=11)
ax_rssi.legend(fontsize=8, loc="upper right")
ax_snr.set_ylabel("SNR (dB)")
ax_pdr.set_ylabel("quadros\nentregues (%)")
ax_pdr.set_ylim(-5, 105)
ax_pdr.set_xlabel("distância entre nó e gateway (m)")

# Distâncias medidas como marcas do eixo, em vez de potências de 10.
dists = sorted({float(r["distancia_m"]) for _, rows in series for r in rows})
ax_pdr.set_xticks(dists)
ax_pdr.set_xticklabels([f"{d:g}" for d in dists])
ax_pdr.minorticks_off()

fig.tight_layout()
out = Path(args.out)
out.parent.mkdir(parents=True, exist_ok=True)
fig.savefig(out, bbox_inches="tight")
print(f"figura: {out}")
for label, rows in series:
    print(f"  {label}: {len(rows)} distâncias, de {rows[0]['distancia_m']} a {rows[-1]['distancia_m']} m")
