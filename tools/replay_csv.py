"""Rele um CSV do ETL (tools/analyze_log.py --csv) e posta os quadros na API.

E o teste de aceite do backend SEM PLACA: valida schema, idempotencia,
session_id e o indice unico usando a coleta de referencia real.

Uso:
    py tools/replay_csv.py data/baseline.csv
    py tools/replay_csv.py data/baseline.csv --start 2026-08-23T17:03:13-03:00
    py tools/replay_csv.py data/baseline.csv --dry-run

Só biblioteca padrao. O session_id e derivado do mesmo jeito que o ETL faz:
uma sessao nova toda vez que o fcnt anda para tras (no reiniciou).

--start: instante em que o gateway ligou (o nome do log do monitor codifica
isso: device-monitor-260823-170313 -> 2026-08-23 17:03:13, hora local). Abrir o
monitor reseta a placa, entao rx_ts_ms conta a partir dai. Com --start o script
reconstrói rx_ts_utc = start + (rx_ts_ms - rx_ts_ms do primeiro quadro).
"""

import argparse
import csv
import json
import sys
import urllib.error
import urllib.request
from datetime import datetime, timedelta

CONTRACT = ["dev_id", "fcnt", "rssi", "snr", "freq_mhz", "sf", "bw_khz", "cr",
            "rx_ts_ms", "inter_arrival_ms", "temp_c", "lux"]
INT_COLS = {"dev_id", "fcnt", "sf", "cr", "rx_ts_ms", "inter_arrival_ms", "lux"}

# Medidas de tempo do gateway, quando o CSV veio de um log que as tinha
# (analyze_log.py as poe depois das 12). So vao no POST se estiverem presentes.
TIMING = {"aead_cycles": int, "aead_us": float, "sec_call_us": int}


def read_rows(path):
    with open(path, newline="", encoding="utf-8") as fh:
        for raw in csv.DictReader(fh):
            row = {}
            for k in CONTRACT:
                v = raw.get(k, "")
                if v == "" or v is None:
                    row[k] = None
                elif k in INT_COLS:
                    row[k] = int(float(v))
                else:
                    row[k] = float(v)
            for k, cast in TIMING.items():
                v = raw.get(k)
                if v not in (None, ""):
                    row[k] = cast(float(v))
            yield row


def build_frames(rows, gateway_id, prefix, start):
    frames, session_n, prev_fcnt, first_ms = [], 1, None, None
    for r in rows:
        if prev_fcnt is not None and r["fcnt"] < prev_fcnt:
            session_n += 1
        prev_fcnt = r["fcnt"]
        if first_ms is None:
            first_ms = r["rx_ts_ms"]
        f = dict(r)
        f["gateway_id"] = gateway_id
        f["session_id"] = f"{prefix}-s{session_n}"
        f["source"] = "serial"
        if start is not None:
            f["rx_ts_utc"] = (start + timedelta(milliseconds=r["rx_ts_ms"] - first_ms)
                              ).isoformat(timespec="milliseconds")
        frames.append(f)
    return frames, session_n


def post(api, token, batch):
    req = urllib.request.Request(
        f"{api.rstrip('/')}/frames",
        data=json.dumps(batch).encode("utf-8"),
        headers={"Content-Type": "application/json", "X-Api-Token": token},
        method="POST",
    )
    with urllib.request.urlopen(req, timeout=30) as resp:
        return json.loads(resp.read().decode("utf-8"))


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csvfile")
    ap.add_argument("--api", default="http://127.0.0.1:8000")
    ap.add_argument("--token", default="dev-token")
    ap.add_argument("--gateway-id", default="B446D609AF70", help="MAC da placa A")
    ap.add_argument("--session-prefix", default=None,
                    help="padrao: nome do arquivo sem extensao")
    ap.add_argument("--start", default=None, help="ISO-8601 do boot do gateway")
    ap.add_argument("--batch", type=int, default=200)
    ap.add_argument("--dry-run", action="store_true")
    a = ap.parse_args()

    start = datetime.fromisoformat(a.start) if a.start else None
    prefix = a.session_prefix or a.csvfile.replace("\\", "/").rsplit("/", 1)[-1].rsplit(".", 1)[0]

    frames, n_sessions = build_frames(read_rows(a.csvfile), a.gateway_id, prefix, start)
    print(f"{len(frames)} quadros, {n_sessions} sessao(oes), prefixo '{prefix}'")

    if a.dry_run:
        for f in frames[:3]:
            print(json.dumps(f))
        return

    tot = {"received": 0, "inserted": 0, "filled": 0, "ignored": 0}
    try:
        for i in range(0, len(frames), a.batch):
            r = post(a.api, a.token, frames[i:i + a.batch])
            for k in tot:
                tot[k] += r.get(k, 0)
    except urllib.error.URLError as exc:
        sys.exit(f"nao consegui falar com {a.api}: {exc}")

    print(f"recebidos {tot['received']} | inseridos {tot['inserted']} | "
          f"completados {tot['filled']} | ignorados {tot['ignored']}")
    if tot["filled"]:
        print("  (completados = ja existiam e ganharam as medidas de tempo que faltavam)")
    if tot["ignored"]:
        print("  (ignorados = ja existiam: reenvio e idempotente)")


if __name__ == "__main__":
    main()
