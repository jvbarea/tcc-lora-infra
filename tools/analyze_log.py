"""Analisa um log do gateway e opcionalmente exporta CSV.

Uso:
    py tools/analyze_log.py data/gateway.log
    py tools/analyze_log.py data/gateway.log --csv data/gateway.csv

Só usa a biblioteca padrao — sem pandas, sem numpy. Rodar em qualquer maquina
que tenha Python e chegar no mesmo numero faz parte de o TCC ser reproduzivel.

A regra de parsing e a convencao do log do gateway: linhas de dado comecam com
'{', todo o resto comeca com '#' e e ignorado.
"""

import argparse
import csv
import json
import statistics
import sys

# Ordem canonica dos campos (secao 3.2.2). Nao reordenar nem renomear: e o que
# permite comparar a coleta de campo com o dataset Tour Perret sem retrabalho.
FIELDS = [
    "dev_id", "fcnt", "rssi", "snr", "freq_mhz", "sf", "bw_khz", "cr",
    "rx_ts_ms", "inter_arrival_ms", "temp_c", "lux",
]


def read_frames(path):
    """Devolve (frames, n_ignoradas, n_malformadas)."""
    frames, ignored, malformed = [], 0, 0
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        for line in fh:
            line = line.strip()
            if not line:
                continue
            if not line.startswith("{"):
                ignored += 1
                continue
            try:
                frames.append(json.loads(line))
            except json.JSONDecodeError:
                # Ultima linha truncada quando o monitor foi interrompido, ou
                # linha partida ao meio. Nao e motivo para abortar a analise.
                malformed += 1
    return frames, ignored, malformed


def split_sessions(frames):
    """Quebra em sessoes. fcnt que anda para tras significa no reiniciado —
    juntar as duas pontas produziria um 'salto' que nao existiu."""
    sessions, current, prev_fcnt = [], [], None
    for f in frames:
        fcnt = f.get("fcnt")
        if prev_fcnt is not None and fcnt is not None and fcnt < prev_fcnt:
            sessions.append(current)
            current = []
        current.append(f)
        prev_fcnt = fcnt
    if current:
        sessions.append(current)
    return sessions


def linear_slope(xs, ys):
    """Coeficiente angular por minimos quadrados. Devolve None se nao houver
    variacao em x."""
    n = len(xs)
    if n < 2:
        return None
    mx, my = statistics.fmean(xs), statistics.fmean(ys)
    num = sum((x - mx) * (y - my) for x, y in zip(xs, ys))
    den = sum((x - mx) ** 2 for x in xs)
    if den == 0:
        return None
    return num / den


def describe(name, values, unit, fmt="{:.2f}"):
    if not values:
        print(f"  {name}: sem amostras")
        return
    lo, hi = min(values), max(values)
    line = (f"  {name}: media {fmt.format(statistics.fmean(values))} {unit}"
            f" | min {fmt.format(lo)} | max {fmt.format(hi)}"
            f" | amplitude {fmt.format(hi - lo)}")
    if len(values) > 1:
        line += f" | desvio {fmt.format(statistics.stdev(values))}"
    print(line)


def analyze_session(idx, frames, total_sessions):
    if total_sessions > 1:
        print(f"\n--- sessao {idx + 1} de {total_sessions} ---")

    fcnts = [f["fcnt"] for f in frames if "fcnt" in f]
    if not fcnts:
        print("  nenhum quadro com fcnt")
        return

    span = fcnts[-1] - fcnts[0] + 1
    received = len(fcnts)
    lost = span - received

    duration_s = (frames[-1]["rx_ts_ms"] - frames[0]["rx_ts_ms"]) / 1000.0

    print(f"  quadros recebidos: {received}")
    print(f"  fcnt de {fcnts[0]} a {fcnts[-1]} (esperados {span})")
    print(f"  perdidos: {lost}  ->  PER {100.0 * lost / span:.2f}%")
    print(f"  duracao: {duration_s / 60.0:.1f} min")

    # Buracos explicitos ajudam a ver se a perda e isolada ou em rajada — sao
    # fenomenos diferentes e um detector de anomalias trata cada um de um jeito.
    gaps = []
    for a, b in zip(fcnts, fcnts[1:]):
        if b - a > 1:
            gaps.append((a, b, b - a - 1))
    if gaps:
        print(f"  buracos ({len(gaps)}):")
        for a, b, n in gaps[:20]:
            print(f"    entre fcnt {a} e {b}: {n} quadro(s)")
        if len(gaps) > 20:
            print(f"    ... e mais {len(gaps) - 20}")

    # O primeiro quadro de CADA sessao e descartado, sempre. Na primeira sessao
    # o valor e null (nao existe intervalo anterior). Nas seguintes e pior: o
    # gateway nao sabe que o no reiniciou, entao mede o intervalo contra o ultimo
    # quadro da sessao ANTERIOR — um valor que atravessa o reset e nao descreve
    # cadencia nenhuma. Incluir esse ponto desloca a media e explode o desvio.
    inter = [f["inter_arrival_ms"] for f in frames[1:]
             if f.get("inter_arrival_ms") is not None]
    describe("inter_arrival_ms", inter, "ms")

    rssi = [f["rssi"] for f in frames if f.get("rssi") is not None]
    snr = [f["snr"] for f in frames if f.get("snr") is not None]
    describe("rssi", rssi, "dBm", "{:.1f}")
    describe("snr ", snr, "dB", "{:.2f}")

    # Deriva: quanto o RSSI anda por minuto ao longo da coleta. E a pergunta que
    # 3,5 minutos de bancada nao conseguiram responder.
    mins = [(f["rx_ts_ms"] - frames[0]["rx_ts_ms"]) / 60000.0 for f in frames
            if f.get("rssi") is not None]
    slope = linear_slope(mins, rssi)
    if slope is not None and duration_s > 0:
        print(f"  deriva do rssi: {slope:+.3f} dB/min"
              f"  (total {slope * duration_s / 60.0:+.1f} dB na coleta)")

    if snr:
        amp = max(snr) - min(snr)
        if amp < 3.0:
            print(f"  ATENCAO: snr varia so {amp:.2f} dB - consistente com o"
                  f" estimador saturado. Como feature, e quase constante.")


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("logfile", help="log do gateway")
    ap.add_argument("--csv", help="exporta os quadros para CSV")
    args = ap.parse_args()

    try:
        frames, ignored, malformed = read_frames(args.logfile)
    except OSError as exc:
        sys.exit(f"nao consegui ler {args.logfile}: {exc}")

    print(f"arquivo: {args.logfile}")
    print(f"linhas de dado: {len(frames)} | ignoradas (#): {ignored}"
          f" | malformadas: {malformed}")

    if not frames:
        sys.exit("nenhum quadro encontrado - o log tem linhas comecando com '{'?")

    sessions = split_sessions(frames)
    for i, session in enumerate(sessions):
        analyze_session(i, session, len(sessions))

    if args.csv:
        with open(args.csv, "w", newline="", encoding="utf-8") as fh:
            writer = csv.DictWriter(fh, fieldnames=FIELDS, extrasaction="ignore")
            writer.writeheader()
            writer.writerows(frames)
        print(f"\nCSV escrito em {args.csv} ({len(frames)} linhas)")


if __name__ == "__main__":
    main()
