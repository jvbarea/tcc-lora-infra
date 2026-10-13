"""Analisa um log do gateway e opcionalmente exporta CSV.

Uso:
    py tools/analyze_log.py data/gateway.log
    py tools/analyze_log.py data/gateway.log --csv data/gateway.csv

Só usa a biblioteca padrao — sem pandas, sem numpy. Rodar em qualquer maquina
que tenha Python e chegar no mesmo numero faz parte de o TCC ser reproduzivel.

A regra de parsing e a convencao do log do gateway: linhas de dado comecam com
'{', todo o resto comeca com '#' e e ignorado.

Unica excecao: a linha de tempo da biblioteca AsconSecure
(`# asconSecure: decifra ...`), que precede o quadro a que se refere. Os tres
numeros dela entram no quadro como aead_cycles, aead_us e sec_call_us, e no
CSV como colunas a mais, DEPOIS das 12 do contrato. Um log sem essas linhas
(caminho AES, coletas antigas) gera o CSV de 12 colunas de sempre.
"""

import argparse
import csv
import json
import re
import statistics
import sys
from pathlib import Path

# A regra que separa salto por reinicio de perda de RF mora num lugar so,
# backend/app/gaps.py — a mesma que a API usa. So biblioteca padrao: importar
# nao puxa FastAPI.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "backend"))
from app.gaps import classify_gaps  # noqa: E402

# Ordem canonica dos campos (secao 3.2.2). Nao reordenar nem renomear: e o que
# permite comparar a coleta de campo com o dataset Tour Perret sem retrabalho.
FIELDS = [
    "dev_id", "fcnt", "rssi", "snr", "freq_mhz", "sf", "bw_khz", "cr",
    "rx_ts_ms", "inter_arrival_ms", "temp_c", "lux",
]

# Medidas de tempo do gateway (ADR-013). Opcionais, sempre depois dos 12.
TIMING_FIELDS = ["aead_cycles", "aead_us", "sec_call_us"]

# asconSecure: decifra 4 B: 53348 ciclos (222.3 us) | chamada inteira: 979064 ciclos (4079.4 us)
TIMING_LINE = re.compile(
    r"asconSecure: decifra \d+ B: (\d+) ciclos \(([\d.]+) us\)"
    r" \| chamada inteira: \d+ ciclos \(([\d.]+) us\)")


def read_frames(path):
    """Devolve (frames, n_ignoradas, n_malformadas)."""
    frames, ignored, malformed = [], 0, 0
    timing = None  # medida a espera do quadro que vem logo depois dela
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        for line in fh:
            line = line.strip()
            if not line:
                continue
            if not line.startswith("{"):
                ignored += 1
                m = TIMING_LINE.search(line)
                if m:
                    timing = {"aead_cycles": int(m.group(1)),
                              "aead_us": float(m.group(2)),
                              "sec_call_us": round(float(m.group(3)))}
                continue
            try:
                frame = json.loads(line)
                if timing is not None:
                    frame.update(timing)
                frames.append(frame)
                timing = None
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

    g = classify_gaps([(f["fcnt"], f["rx_ts_ms"]) for f in frames if "fcnt" in f])
    duration_s = (frames[-1]["rx_ts_ms"] - frames[0]["rx_ts_ms"]) / 1000.0

    print(f"  quadros recebidos: {g['received']}")
    print(f"  fcnt de {min(fcnts)} a {max(fcnts)} (esperados {g['expected']})")
    # Pulados por reinicio NAO sao perda: o no persiste o fcnt em blocos e, ao
    # reiniciar, recomeca no proximo multiplo — esses numeros nunca foram ao ar.
    print(f"  pulados por reinicio do no: {g['skipped_reset']}")
    per = 100.0 * g["lost_rf"] / g["expected"] if g["expected"] else 0.0
    print(f"  perdidos no ar (RF): {g['lost_rf']}  ->  PER {per:.3f}%")
    print(f"  duracao: {duration_s / 60.0:.1f} min")

    # Buracos explicitos ajudam a ver se a perda e isolada ou em rajada — sao
    # fenomenos diferentes e um detector de anomalias trata cada um de um jeito.
    if g["gaps"]:
        print(f"  buracos ({len(g['gaps'])}):")
        for x in g["gaps"][:20]:
            kind = "reinicio do no" if x["kind"] == "reset" else "perda de RF"
            print(f"    fcnt {x['from_fcnt']} -> {x['to_fcnt']}: {x['missing']} faltando"
                  f" em {x['interval_ms']} ms  ({kind})")
        if len(g["gaps"]) > 20:
            print(f"    ... e mais {len(g['gaps']) - 20}")

    # Cadencia medida SO entre quadros consecutivos (fcnt + 1). Um intervalo que
    # atravessa um buraco nao descreve cadencia: com o fcnt persistido, o
    # reinicio do no salta para frente e nem o gateway nem a separacao de
    # sessoes o detectam — foi assim que 14,7 s entraram na media em 24/09.
    iv = g["interval"]
    if iv["n"]:
        print(f"  inter_arrival_ms (consecutivos, n={iv['n']}): media {iv['mean']:.2f} ms"
              f" | min {iv['min']} | max {iv['max']} | desvio {iv['std'] if iv['std'] is not None else 0:.2f}")
    else:
        print("  inter_arrival_ms: sem pares consecutivos")

    rssi = [f["rssi"] for f in frames if f.get("rssi") is not None]
    snr = [f["snr"] for f in frames if f.get("snr") is not None]
    describe("rssi", rssi, "dBm", "{:.1f}")
    describe("snr ", snr, "dB", "{:.2f}")

    # Tempo de processamento no gateway, quando o log traz a medida.
    aead_us = [f["aead_us"] for f in frames if f.get("aead_us") is not None]
    if aead_us:
        cycles = [f["aead_cycles"] for f in frames if f.get("aead_cycles") is not None]
        call = [f["sec_call_us"] for f in frames if f.get("sec_call_us") is not None]
        print(f"  tempo no gateway ({len(aead_us)} quadros medidos):")
        describe("  decifragem, so a operacao", aead_us, "us", "{:.1f}")
        describe("  decifragem, em ciclos    ", cycles, "ciclos", "{:.0f}")
        describe("  validacao inteira        ", call, "us", "{:.0f}")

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
        # As colunas de tempo so entram se o log as trouxe: um log sem elas
        # continua gerando exatamente as 12 colunas do contrato.
        has_timing = any(f.get("aead_cycles") is not None for f in frames)
        fieldnames = FIELDS + (TIMING_FIELDS if has_timing else [])
        with open(args.csv, "w", newline="", encoding="utf-8") as fh:
            writer = csv.DictWriter(fh, fieldnames=fieldnames, extrasaction="ignore")
            writer.writeheader()
            writer.writerows(frames)
        print(f"\nCSV escrito em {args.csv} ({len(frames)} linhas)")


if __name__ == "__main__":
    main()
