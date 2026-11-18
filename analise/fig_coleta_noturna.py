"""Figura da coleta noturna de 12 a 13/10/2026 (quadro v3, Ascon) para o Cap. 5.

Três painéis sobre o mesmo eixo de tempo: intervalo entre quadros
consecutivos, RSSI e tempo de decifragem no gateway. Marca a queda do Wi-Fi
(último quadro entregue ao vivo: fcnt 3620) e sombreia o trecho recuperado
do registro serial.

Uso: py analise/fig_coleta_noturna.py [saida.png]
Só biblioteca padrão + matplotlib. Mesmo estilo de cadencia_coletas.png.
"""
import csv
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = Path(__file__).resolve().parents[1]
CSV = ROOT / "data" / "ascon-2026-10-12.csv"
OUT = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "analise" / "figuras" / "coleta_noturna.png"
ULTIMO_AO_VIVO = 3620  # último fcnt entregue ao backend antes da queda do Wi-Fi

VERDE = "#1a6e4a"
VERDE_CLARO = "#cfe8dc"
MARROM = "#b5651d"
CINZA = "#e6e6e6"

rows = list(csv.DictReader(open(CSV, encoding="utf-8")))
t0 = int(rows[0]["rx_ts_ms"])
h = [(int(r["rx_ts_ms"]) - t0) / 3.6e6 for r in rows]
fcnt = [int(r["fcnt"]) for r in rows]
ia = [int(r["inter_arrival_ms"]) if r["inter_arrival_ms"] else None for r in rows]
rssi = [float(r["rssi"]) for r in rows]
aead = [float(r["aead_us"]) for r in rows]

i_queda = fcnt.index(ULTIMO_AO_VIVO + 1)
h_queda = h[i_queda]
h_fim = h[-1]

fig, axes = plt.subplots(3, 1, figsize=(10, 7.2), sharex=True, dpi=300)
ax_ia, ax_rssi, ax_aead = axes

for ax in axes:
    ax.axvspan(h_queda, h_fim, color=CINZA, zorder=0)
    ax.axvline(h_queda, color=MARROM, ls="--", lw=1.2, zorder=3)
    ax.grid(True, alpha=0.3)
    ax.set_xlim(-0.1, h_fim + 0.1)

# Painel 1: intervalo entre quadros
hs = [x for x, v in zip(h, ia) if v is not None]
vs = [v for v in ia if v is not None]
ax_ia.axhspan(4995, 5005, color=VERDE_CLARO, alpha=0.6, zorder=1)
ax_ia.scatter(hs, vs, s=5, color=VERDE, zorder=4)
ax_ia.set_ylim(4990, 5010)
ax_ia.set_ylabel("intervalo entre\nquadros (ms)")
ax_ia.set_title("Coleta noturna de 12 a 13/10 (quadro de 26 B, Ascon-128a): 6.007 quadros, perda zero", fontsize=11)
ax_ia.text(h_queda + 0.08, 5008.6, "queda do Wi-Fi (03h08)\nquadros seguintes recuperados do registro serial",
           color=MARROM, fontsize=8, va="top")
ax_ia.text(0.1, 5008.6, "entregues ao backend ao vivo", color=VERDE, fontsize=8, va="top")

# Painel 2: RSSI
ax_rssi.scatter(h, rssi, s=5, color=VERDE, zorder=4)
ax_rssi.set_ylim(-32, -25)
ax_rssi.set_ylabel("RSSI (dBm)")

# Painel 3: tempo de decifragem
ax_aead.scatter(h, aead, s=5, color=VERDE, zorder=4)
ax_aead.set_ylim(200, 330)
ax_aead.set_ylabel("decifragem no\ngateway (µs)")
ax_aead.set_xlabel("tempo desde o início da coleta (h)")

fig.tight_layout()
OUT.parent.mkdir(parents=True, exist_ok=True)
fig.savefig(OUT, bbox_inches="tight")
print(f"figura: {OUT}")
print(f"queda em {h_queda:.3f} h (fcnt {ULTIMO_AO_VIVO} -> {ULTIMO_AO_VIVO + 1}); fim em {h_fim:.3f} h")
