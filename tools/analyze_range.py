"""Analisa o registro do gateway de uma passada do teste de alcance, por ponto.

Uso:
    py tools/analyze_range.py logs/alcance-sf7.log data/alcance-sf7-folha.csv
    py tools/analyze_range.py LOG FOLHA.csv --dbm 5 --csv data/alcance-sf7.csv

Um registro e uma folha de campo por passada (um SF, uma potencia). O roteiro
do teste e o modelo da folha estao em docs/teste-alcance.md.

Por que nao usar o analyze_log.py: no teste o no e desligado entre um ponto e
outro. Cada religada e um reinicio, o contador pula para o proximo multiplo de
32, e a regra de backend/app/gaps.py so reconhece o reinicio quando o no volta
em pouco tempo. Depois de minutos de caminhada ela acusaria 32 quadros perdidos
que nunca foram ao ar. Aqui a conta e outra, e nao depende de tempo:

- O firmware de alcance (envs node_range*) envia exatamente RANGE_BURST = 32
  quadros por energizacao e para. Cada religada consome um bloco inteiro do
  contador da AsconSecure, entao todos os quadros de uma religada tem o mesmo
  fcnt // 32, e religadas seguidas ocupam blocos seguidos.
- A linha i da folha de campo e a i-esima religada. Ela casa com o bloco
  (primeiro bloco + i). Um ponto em que nada chegou aparece como bloco
  ausente e entra com 0 recebidos, em vez de sumir da conta.

So biblioteca padrao, como o analyze_log.py.
"""

import argparse
import csv
import math
import statistics
import sys

from analyze_log import linear_slope, read_frames

BLOCK = 32  # espelha COUNTER_WINDOW da AsconSecure e FCNT_STORE_INTERVAL de gaps.py
MIN_PDR_FIT = 0.90  # pontos abaixo disto ficam fora do ajuste de perda de percurso

OUT_FIELDS = [
    "sf", "tx_dbm", "distancia_m", "visada", "religadas", "enviados", "recebidos",
    "pdr", "pdr_ic95_lo", "pdr_ic95_hi",
    "rssi_media", "rssi_min", "rssi_max", "snr_media", "snr_min", "snr_max",
]


def read_sheet(path):
    """Folha de campo: uma linha por religada, na ordem em que aconteceram.

    Colunas: religada, distancia_m, visada, hora, obs. So distancia_m e
    obrigatoria; vazia quer dizer "religada que nao e ponto de medicao"
    (ensaio, religada acidental): consome um bloco e fica fora da tabela.
    Aceita virgula ou ponto e virgula como separador, porque o Excel em
    portugues grava com ponto e virgula e usa virgula decimal.
    """
    with open(path, "r", encoding="utf-8-sig", newline="") as fh:
        text = fh.read()
    lines = [ln for ln in text.splitlines() if ln.strip() and not ln.lstrip().startswith("#")]
    if not lines:
        sys.exit(f"folha de campo vazia: {path}")
    delim = ";" if lines[0].count(";") > lines[0].count(",") else ","
    reader = csv.DictReader(lines, delimiter=delim)
    if "distancia_m" not in (reader.fieldnames or []):
        sys.exit(f"a folha {path} precisa da coluna distancia_m (colunas lidas: {reader.fieldnames})")

    rows = []
    for n, raw in enumerate(reader, start=1):
        row = {k.strip(): (v or "").strip() for k, v in raw.items() if k}
        dist_txt = row.get("distancia_m", "")
        if delim == ";":
            dist_txt = dist_txt.replace(",", ".")
        try:
            dist = float(dist_txt) if dist_txt else None
        except ValueError:
            sys.exit(f"folha, linha {n}: distancia_m '{row.get('distancia_m')}' nao e numero")
        if dist is not None and dist <= 0:
            sys.exit(f"folha, linha {n}: distancia_m tem que ser maior que zero")
        declared = row.get("religada", "")
        if declared and declared != str(n):
            sys.exit(f"folha, linha {n}: coluna religada diz '{declared}'. A ordem das linhas e a "
                     f"ordem das religadas; confira se nao falta ou sobra uma linha.")
        rows.append({"n": n, "dist": dist, "visada": row.get("visada", ""),
                     "hora": row.get("hora", ""), "obs": row.get("obs", "")})
    return rows


def wilson(k, n, z=1.96):
    """Intervalo de Wilson de 95% para k sucessos em n tentativas."""
    if n == 0:
        return (0.0, 0.0)
    p = k / n
    den = 1 + z * z / n
    centre = (p + z * z / (2 * n)) / den
    half = z * math.sqrt(p * (1 - p) / n + z * z / (4 * n * n)) / den
    return (max(0.0, centre - half), min(1.0, centre + half))


def summarize(frames, sent):
    """Estatisticas de um conjunto de quadros para `sent` enviados."""
    received = len(frames)
    lo, hi = wilson(received, sent)
    rssi = [f["rssi"] for f in frames if f.get("rssi") is not None]
    snr = [f["snr"] for f in frames if f.get("snr") is not None]

    def stats(values):
        if not values:
            return (None, None, None)
        return (statistics.fmean(values), min(values), max(values))

    return {"enviados": sent, "recebidos": received,
            "pdr": received / sent if sent else 0.0, "pdr_ic95_lo": lo, "pdr_ic95_hi": hi,
            "rssi": stats(rssi), "snr": stats(snr)}


def fmt(value, pattern):
    return pattern.format(value) if value is not None else "-"


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("logfile", help="registro do gateway de UMA passada")
    ap.add_argument("sheet", help="folha de campo da passada (CSV)")
    ap.add_argument("--burst", type=int, default=BLOCK,
                    help="quadros por religada no firmware (RANGE_BURST, padrao 32)")
    ap.add_argument("--dbm", type=int, default=5,
                    help="potencia do no na passada, so para constar na saida (padrao 5)")
    ap.add_argument("--first-block", type=int, default=None,
                    help="bloco (fcnt // 32) da primeira linha da folha. Padrao: o bloco do "
                         "primeiro quadro recebido, o que supoe que a primeira religada chegou")
    ap.add_argument("--csv", help="exporta a tabela por distancia")
    args = ap.parse_args()

    if not 1 <= args.burst <= BLOCK:
        sys.exit(f"--burst precisa estar entre 1 e {BLOCK}")

    try:
        frames, ignored, malformed = read_frames(args.logfile)
    except OSError as exc:
        sys.exit(f"nao consegui ler {args.logfile}: {exc}")
    frames = [f for f in frames if isinstance(f.get("fcnt"), int)]
    if not frames:
        sys.exit("nenhum quadro no registro - o log tem linhas comecando com '{'?")

    sfs = sorted({f.get("sf") for f in frames})
    if len(sfs) != 1:
        sys.exit(f"o registro mistura SF {sfs}. Use um registro por passada.")
    sf = sfs[0]

    sheet = read_sheet(args.sheet)

    # Um quadro por fcnt: o registro serial nao repete, mas um log colado de
    # duas fontes poderia.
    by_block = {}
    seen = set()
    for f in frames:
        if f["fcnt"] in seen:
            continue
        seen.add(f["fcnt"])
        by_block.setdefault(f["fcnt"] // BLOCK, []).append(f)

    first_block = args.first_block if args.first_block is not None else min(by_block)
    last_block = first_block + len(sheet) - 1

    print(f"registro: {args.logfile}")
    print(f"linhas de dado: {len(frames)} | ignoradas (#): {ignored} | malformadas: {malformed}")
    print(f"folha:    {args.sheet} ({len(sheet)} religadas)")
    print(f"SF{sf}, {args.dbm} dBm, {args.burst} quadros por religada, "
          f"primeiro bloco {first_block} (fcnt {first_block * BLOCK})")

    # Avisos: tudo que indica folha e registro fora de passo.
    before = sorted(b for b in by_block if b < first_block)
    after = sorted(b for b in by_block if b > last_block)
    if before:
        print(f"AVISO: {sum(len(by_block[b]) for b in before)} quadros em blocos anteriores "
              f"ao primeiro ({before}); ficaram fora.")
    if after:
        print(f"AVISO: o registro tem {len(after)} bloco(s) alem da ultima linha da folha "
              f"({after}), com {sum(len(by_block[b]) for b in after)} quadros. "
              f"Faltou anotar alguma religada?")
    over = [f["fcnt"] for b, fs in by_block.items() if first_block <= b <= last_block
            for f in fs if f["fcnt"] % BLOCK >= args.burst]
    if over:
        print(f"AVISO: {len(over)} quadros com posicao no bloco >= {args.burst} "
              f"(ex.: fcnt {over[0]}). O no estava com o firmware de alcance?")

    # Por religada.
    print("\nPor religada:")
    print("  #   bloco   dist (m)  visada     receb.  RSSI medio   SNR medio   hora   obs")
    per_dist = {}
    order = []
    for i, row in enumerate(sheet):
        block = first_block + i
        got = by_block.get(block, [])
        s = summarize(got, args.burst)
        dist_txt = fmt(row["dist"], "{:g}") if row["dist"] is not None else "(fora)"
        print(f"  {row['n']:<3} {block:<7} {dist_txt:<9} {row['visada'][:10]:<10} "
              f"{s['recebidos']:>2}/{args.burst:<3}  {fmt(s['rssi'][0], '{:7.1f}'):>9}   "
              f"{fmt(s['snr'][0], '{:6.2f}'):>8}    {row['hora']:<6} {row['obs']}")
        if row["dist"] is None:
            continue
        if row["dist"] not in per_dist:
            per_dist[row["dist"]] = {"frames": [], "bursts": 0, "visada": []}
            order.append(row["dist"])
        d = per_dist[row["dist"]]
        d["frames"].extend(got)
        d["bursts"] += 1
        if row["visada"] and row["visada"] not in d["visada"]:
            d["visada"].append(row["visada"])

    # Por distancia: religadas no mesmo ponto somam.
    print("\nPor distancia:")
    print("  dist (m)  religadas  enviados  recebidos  entrega (IC 95%)        "
          "RSSI media [min, max] dBm     SNR media [min, max] dB")
    out_rows = []
    for dist in sorted(order):
        d = per_dist[dist]
        s = summarize(d["frames"], d["bursts"] * args.burst)
        rssi, snr = s["rssi"], s["snr"]
        print(f"  {dist:<9g} {d['bursts']:<10} {s['enviados']:<9} {s['recebidos']:<10} "
              f"{100 * s['pdr']:5.1f}% ({100 * s['pdr_ic95_lo']:.0f} a {100 * s['pdr_ic95_hi']:.0f}%)"
              f"{'':6}"
              f"{fmt(rssi[0], '{:7.1f}')} [{fmt(rssi[1], '{:.0f}')}, {fmt(rssi[2], '{:.0f}')}]"
              f"{'':10}"
              f"{fmt(snr[0], '{:6.2f}')} [{fmt(snr[1], '{:.2f}')}, {fmt(snr[2], '{:.2f}')}]")
        out_rows.append({
            "sf": sf, "tx_dbm": args.dbm, "distancia_m": f"{dist:g}",
            "visada": "/".join(d["visada"]), "religadas": d["bursts"],
            "enviados": s["enviados"], "recebidos": s["recebidos"],
            "pdr": f"{s['pdr']:.4f}",
            "pdr_ic95_lo": f"{s['pdr_ic95_lo']:.4f}", "pdr_ic95_hi": f"{s['pdr_ic95_hi']:.4f}",
            "rssi_media": fmt(rssi[0], "{:.2f}") if rssi[0] is not None else "",
            "rssi_min": fmt(rssi[1], "{:.1f}") if rssi[1] is not None else "",
            "rssi_max": fmt(rssi[2], "{:.1f}") if rssi[2] is not None else "",
            "snr_media": fmt(snr[0], "{:.2f}") if snr[0] is not None else "",
            "snr_min": fmt(snr[1], "{:.2f}") if snr[1] is not None else "",
            "snr_max": fmt(snr[2], "{:.2f}") if snr[2] is not None else "",
        })

    # Perda de percurso: RSSI = a - 10 n log10(d). So pontos com entrega alta:
    # perto do limite, o RSSI medio so conta os quadros que chegaram, os mais
    # fortes, e puxaria o ajuste para cima.
    fit = [(math.log10(float(r["distancia_m"])), float(r["rssi_media"])) for r in out_rows
           if r["rssi_media"] and float(r["pdr"]) >= MIN_PDR_FIT]
    if len(fit) >= 3:
        xs, ys = [p[0] for p in fit], [p[1] for p in fit]
        slope = linear_slope(xs, ys)
        if slope is not None:
            intercept = statistics.fmean(ys) - slope * statistics.fmean(xs)
            print(f"\nPerda de percurso (ajuste em {len(fit)} pontos com entrega >= "
                  f"{100 * MIN_PDR_FIT:.0f}%): expoente n = {-slope / 10:.2f}, "
                  f"RSSI a 1 m = {intercept:.1f} dBm")
    else:
        print(f"\nPerda de percurso: menos de 3 pontos com entrega >= {100 * MIN_PDR_FIT:.0f}%, "
              f"sem ajuste.")

    if args.csv:
        with open(args.csv, "w", newline="", encoding="utf-8") as fh:
            writer = csv.DictWriter(fh, fieldnames=OUT_FIELDS)
            writer.writeheader()
            writer.writerows(out_rows)
        print(f"\nCSV escrito em {args.csv} ({len(out_rows)} distancias)")


if __name__ == "__main__":
    main()
