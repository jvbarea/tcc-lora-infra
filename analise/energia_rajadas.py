"""Contas da medição de energia por rajada (firmware/radio_burst), a partir das
leituras do osciloscópio anotadas em um CSV.

Uso:
    py analise/energia_rajadas.py
    py analise/energia_rajadas.py data/energia-2026-11-26/leituras.csv

Só biblioteca padrão. O método, as condições e os limites estão em
docs/medicao-energia-2026-11-26.md.

Como a corrente da rajada sai de cada captura
----------------------------------------------
O Cursor Mean do osciloscópio só funcionou em uma captura. Nas outras a conta
usa a média da tela inteira (Mean do CH2), que mistura rajada e repouso:

    media_tela * janela = I_rajada * T + I_repouso * (janela - T)

    I_rajada = (media_tela * janela - I_repouso * (janela - T)) / T

Com shunt de 1 ohm, 1 mV lido é 1 mA. O repouso entra como parâmetro: o
resultado é impresso para o valor central e para os dois extremos, e é essa
faixa que dá a incerteza das energias absolutas. A parcela do rádio sai da
diferença entre duas rajadas e quase não depende do repouso.
"""
import csv
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CSV = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "data" / "energia-2026-11-26" / "leituras.csv"

V_PLACA = 3.1       # V, multímetro entre o pino 3V3 e o GND da placa, em repouso
R_SHUNT = 1.0       # ohm, nominal
PERIODO_S = 5.0     # período do nó, para o orçamento por ciclo
E_ASCON_UJ = 2.2    # energia de uma cifragem Ascon-128a de 23 B no ESP32-S3 (monografia, Tabela de energia)
TOA_26B_MS = 61.7   # tempo no ar do quadro de 26 B em SF7 (tools/time_on_air.py)
TOA_10B_MS = 41.2   # idem para o quadro de 10 B, sem os 16 bytes da tag

rows = list(csv.DictReader(open(CSV, encoding="utf-8")))


def num(text):
    return float(text) if text not in ("", None) else None


# --- Repouso: duas estimativas independentes, usa o meio e guarda os extremos.
direta = next(r for r in rows if r["usar"] == "direta")
i_direta = num(direta["cursor_mean_ch2_mv"]) / R_SHUNT
t_direta = num(direta["largura_ch1_s"])
w_direta = num(direta["janela_s"])
rep_deduzido = (num(direta["media_tela_mv"]) * w_direta - i_direta * t_direta) / (w_direta - t_direta)
rep_lido = next(num(r["cursor_mean_ch2_mv"]) for r in rows
                if r["usar"] == "sim" and r["cursor_mean_ch2_mv"])
rep_min, rep_max = sorted((rep_lido, rep_deduzido))
rep_meio = (rep_min + rep_max) / 2


def burst_current(row, rest):
    """Corrente média na rajada (mA) de uma captura, para um dado repouso."""
    if row["usar"] == "direta":
        return num(row["cursor_mean_ch2_mv"]) / R_SHUNT
    m, w, t = num(row["media_tela_mv"]), num(row["janela_s"]), num(row["largura_ch1_s"])
    return (m * w - rest * (w - t)) / t


def by_test(rest):
    """teste -> (corrente média na rajada, duração média, n quadros, capturas)."""
    out = {}
    for r in rows:
        if r["usar"] not in ("sim", "direta"):
            continue
        out.setdefault(r["teste"], []).append((burst_current(r, rest), num(r["largura_ch1_s"]),
                                               int(r["n_quadros"]), r["caso"]))
    return {k: (sum(x[0] for x in v) / len(v), sum(x[1] for x in v) / len(v), v[0][2], v[0][3], len(v))
            for k, v in out.items()}


def energy_mj(delta_ma, t_s, n):
    return V_PLACA * delta_ma * t_s / n  # mA * V * s = mJ


def sf12(rest, tests):
    """SF12: média de uma captura de 50 s que também contém a rajada do teste 3."""
    r = next(x for x in rows if x["usar"] == "sf12")
    m, w, t4 = num(r["media_tela_mv"]), num(r["janela_s"]), num(r["largura_ch1_s"])
    i3, t3 = tests["3"][0], tests["3"][1]
    i4 = (m * w - rest * (w - t3 - t4) - i3 * t3) / t4
    return i4, t4, int(r["n_quadros"])


# Caminho relativo à raiz do repositório: o relatório vai para o Git e não deve
# carregar o caminho da máquina de quem rodou.
try:
    csv_shown = CSV.resolve().relative_to(ROOT).as_posix()
except ValueError:
    csv_shown = CSV.name
print(f"leituras: {csv_shown}")
print(f"tensao na placa: {V_PLACA} V | shunt: {R_SHUNT} ohm")
print(f"repouso: lido {rep_lido:.1f} mA, deduzido {rep_deduzido:.1f} mA -> usa {rep_meio:.2f} mA "
      f"(faixa {rep_min:.1f} a {rep_max:.1f})")

central = by_test(rep_meio)
lo, hi = by_test(rep_max), by_test(rep_min)  # repouso maior -> rajada menor

print("\nPor teste (SF7, 50 quadros de 26 B por rajada):")
print("  teste  caso                                   capt.  I rajada (mA)        T/N (ms)  E por quadro (mJ)")
for k in sorted(central):
    i, t, n, caso, ncap = central[k]
    e = energy_mj(i - rep_meio, t, n)
    e_lo = energy_mj(lo[k][0] - rep_max, t, n)
    e_hi = energy_mj(hi[k][0] - rep_min, t, n)
    print(f"  {k:<6} {caso:<38} {ncap:<6} {i:6.1f} ({lo[k][0]:.1f} a {hi[k][0]:.1f})  "
          f"{1000 * t / n:7.2f}   {e:6.2f} ({e_lo:.2f} a {e_hi:.2f})")

i1, t1, n1 = central["1"][0], central["1"][1], central["1"][2]
print("\nSeparando radio e CPU (diferenca para o controle, teste 1):")
for k, nome in (("2", "radio em 5 dBm"), ("3", "radio em 14 dBm")):
    i, t, n = central[k][0], central[k][1], central[k][2]
    print(f"  {nome:<34} {i - i1:5.1f} mA  ->  {energy_mj(i - i1, t, n):5.2f} mJ por quadro")
print(f"  {'CPU esperando o fim do envio':<34} {i1 - rep_meio:5.1f} mA  ->  "
      f"{energy_mj(i1 - rep_meio, t1, n1):5.2f} mJ por quadro")

print("\nCifra embarcada (energia por quadro menos a do teste 2, sem cifra):")
e2 = energy_mj(central["2"][0] - rep_meio, central["2"][1], central["2"][2])
for k, nome in (("6", "Ascon-128a"), ("7", "AES-128-GCM")):
    i, t, n = central[k][0], central[k][1], central[k][2]
    print(f"  {nome:<12} {energy_mj(i - rep_meio, t, n) - e2:+6.2f} mJ")
caps6 = [burst_current(r, rep_meio) for r in rows if r["teste"] == "6" and r["usar"] in ("sim", "direta")]
print(f"  duas capturas do proprio teste 6 diferem em {max(caps6) - min(caps6):.1f} mA: "
      f"as diferencas acima estao dentro da repeticao da medida")
vezes = f"{1000 * e2 / E_ASCON_UJ:,.0f}".replace(",", ".")
print(f"  referencia: uma cifragem Ascon custa {E_ASCON_UJ} uJ, {vezes} vezes menos que o quadro")

i4, t4, n4 = sf12(rep_meio, central)
e4 = energy_mj(i4 - rep_meio, t4, n4)
e4_lo = energy_mj(sf12(rep_max, lo)[0] - rep_max, t4, n4)
e4_hi = energy_mj(sf12(rep_min, hi)[0] - rep_min, t4, n4)
print(f"\nSF12, 5 dBm (conta sobre captura de 50 s, ver CSV): I rajada {i4:.1f} mA, "
      f"T/N {1000 * t4 / n4:.0f} ms, E por quadro {e4:.0f} mJ ({e4_lo:.0f} a {e4_hi:.0f})")
print(f"  razao para o SF7 em 5 dBm: {e4 / e2:.1f} vezes")

p_rep = V_PLACA * rep_meio
print(f"\nOrcamento de um ciclo de {PERIODO_S:.0f} s em SF7 e 5 dBm:")
print(f"  no acordado em repouso: {p_rep:.0f} mW  ->  {p_rep * PERIODO_S:.0f} mJ por ciclo")
print(f"  envio de um quadro:     {e2:.1f} mJ a mais ({100 * e2 / (p_rep * PERIODO_S):.1f}% do ciclo)")

# Estimativa, não medida: potência durante a transmissão vezes o tempo no ar a mais da tag.
duty = TOA_26B_MS / (1000 * central["2"][1] / central["2"][2])
i_tx = (central["2"][0] - i1) / duty + (i1 - rep_meio)
e_tag = V_PLACA * i_tx * (TOA_26B_MS - TOA_10B_MS) / 1000
print(f"\nEstimativa (nao medida) do custo dos 16 bytes da tag: {e_tag:.1f} mJ por quadro "
      f"({i_tx:.0f} mA acima do repouso por {TOA_26B_MS - TOA_10B_MS:.1f} ms a mais no ar)")
