"""Persistencia em SQLite, com SQL explicito (sem ORM).

Fonte da verdade do dataset. E um arquivo: copiar e versionar (se pequeno) e o
backup; `pandas.read_sql` le direto no notebook.
"""

from __future__ import annotations

import sqlite3
import statistics
from typing import Any, Iterable, Optional

from .gaps import classify_gaps

# Ordem canonica das colunas de ingestao. Os 12 do contrato + 5 de ingestao.
COLUMNS = [
    "dev_id", "fcnt", "rssi", "snr", "freq_mhz", "sf", "bw_khz", "cr",
    "rx_ts_ms", "inter_arrival_ms", "temp_c", "lux",
    "rx_ts_utc", "gateway_id", "session_id", "source", "ingested_at",
]

HEARTBEAT_COLUMNS = [
    "gateway_id", "received_at", "uptime_s", "rx", "rejected_replay", "rejected_auth",
    "rejected_crc", "queued", "delivered", "backlog", "post_failures",
    "dropped_queue", "dropped_backlog", "wifi_up", "ntp_synced", "wifi_rssi", "aead",
]

DDL = """
CREATE TABLE IF NOT EXISTS frames (
    id               INTEGER PRIMARY KEY,
    -- contrato 3.2.2, intocado
    dev_id           INTEGER NOT NULL,
    fcnt             INTEGER NOT NULL,
    rssi             REAL    NOT NULL,
    snr              REAL    NOT NULL,
    freq_mhz         REAL    NOT NULL,
    sf               INTEGER NOT NULL,
    bw_khz           REAL    NOT NULL,
    cr               INTEGER NOT NULL,
    rx_ts_ms         INTEGER NOT NULL,
    inter_arrival_ms INTEGER,                 -- NULL no 1o quadro da sessao
    temp_c           REAL,
    lux              INTEGER,
    -- ingestao
    rx_ts_utc        TEXT,
    gateway_id       TEXT    NOT NULL,
    session_id       TEXT    NOT NULL,
    source           TEXT    NOT NULL CHECK (source IN ('live', 'backfill', 'serial')),
    ingested_at      TEXT    NOT NULL
);
-- Reenvio idempotente: o mesmo quadro duas vezes vira uma linha, nao duas.
CREATE UNIQUE INDEX IF NOT EXISTS ux_frames
    ON frames (gateway_id, session_id, dev_id, fcnt);
CREATE INDEX IF NOT EXISTS ix_frames_session ON frames (session_id, fcnt);

-- Heartbeat do gateway: contadores que so existiam na serial (seguranca e
-- uplink). Uma linha a cada ~30 s por gateway; o dashboard le a mais recente.
CREATE TABLE IF NOT EXISTS heartbeats (
    id               INTEGER PRIMARY KEY,
    gateway_id       TEXT    NOT NULL,
    received_at      TEXT    NOT NULL,
    uptime_s         INTEGER NOT NULL,
    rx               INTEGER NOT NULL,
    rejected_replay  INTEGER NOT NULL,
    rejected_auth    INTEGER NOT NULL,
    rejected_crc     INTEGER NOT NULL,
    queued           INTEGER NOT NULL,
    delivered        INTEGER NOT NULL,
    backlog          INTEGER NOT NULL,
    post_failures    INTEGER NOT NULL,
    dropped_queue    INTEGER NOT NULL,
    dropped_backlog  INTEGER NOT NULL,
    wifi_up          INTEGER NOT NULL,
    ntp_synced       INTEGER NOT NULL,
    wifi_rssi        INTEGER,
    aead             TEXT
);
CREATE INDEX IF NOT EXISTS ix_heartbeats_gw ON heartbeats (gateway_id, id);
"""


def connect(path: str) -> sqlite3.Connection:
    con = sqlite3.connect(path, check_same_thread=False)
    con.row_factory = sqlite3.Row
    # WAL: leituras (notebook, GET, dashboard) nao bloqueiam a escrita do gateway.
    con.execute("PRAGMA journal_mode=WAL")
    return con


def init(path: str) -> None:
    con = connect(path)
    try:
        con.executescript(DDL)
        con.commit()
    finally:
        con.close()


# ---------------------------------------------------------------------------
# frames
# ---------------------------------------------------------------------------

def insert_frames(con: sqlite3.Connection, frames: Iterable[dict[str, Any]],
                  ingested_at: str) -> tuple[int, int]:
    """Insere com INSERT OR IGNORE. Devolve (inseridos, ignorados)."""
    rows = []
    for f in frames:
        f = dict(f)
        f["ingested_at"] = ingested_at
        rows.append(tuple(f.get(c) for c in COLUMNS))

    placeholders = ", ".join("?" for _ in COLUMNS)
    sql = f"INSERT OR IGNORE INTO frames ({', '.join(COLUMNS)}) VALUES ({placeholders})"

    before = con.total_changes
    con.executemany(sql, rows)
    con.commit()
    inserted = con.total_changes - before
    return inserted, len(rows) - inserted


def count(con: sqlite3.Connection) -> int:
    return con.execute("SELECT COUNT(*) FROM frames").fetchone()[0]


def list_frames(con: sqlite3.Connection, *, dev_id: Optional[int] = None,
                session_id: Optional[str] = None, gateway_id: Optional[str] = None,
                since_ms: Optional[int] = None, newest_first: bool = False,
                limit: int = 1000, offset: int = 0) -> list[dict[str, Any]]:
    where, args = [], []
    if dev_id is not None:
        where.append("dev_id = ?"); args.append(dev_id)
    if session_id is not None:
        where.append("session_id = ?"); args.append(session_id)
    if gateway_id is not None:
        where.append("gateway_id = ?"); args.append(gateway_id)
    if since_ms is not None:
        where.append("rx_ts_ms >= ?"); args.append(since_ms)
    sql = "SELECT * FROM frames"
    if where:
        sql += " WHERE " + " AND ".join(where)
    order = "DESC" if newest_first else "ASC"
    sql += f" ORDER BY gateway_id, session_id, rx_ts_ms {order} LIMIT ? OFFSET ?"
    args += [limit, offset]
    return [dict(r) for r in con.execute(sql, args).fetchall()]


def _session_key_rows(con: sqlite3.Connection, gateway_id: str, session_id: str,
                      dev_id: int) -> list[tuple[int, int]]:
    return [(r["fcnt"], r["rx_ts_ms"]) for r in con.execute(
        "SELECT fcnt, rx_ts_ms FROM frames WHERE gateway_id=? AND session_id=? AND dev_id=? "
        "ORDER BY rx_ts_ms", (gateway_id, session_id, dev_id)).fetchall()]


def sessions(con: sqlite3.Connection) -> list[dict[str, Any]]:
    """Resumo por sessao. `lost` = faixa de fcnt menos recebidos (compatibilidade);
    `skipped_reset` e `lost_rf` separam salto por reinicio de perda real."""
    sql = """
    SELECT gateway_id, session_id, dev_id,
           COUNT(*)                              AS frames,
           MIN(fcnt)                             AS fcnt_min,
           MAX(fcnt)                             AS fcnt_max,
           (MAX(fcnt) - MIN(fcnt) + 1) - COUNT(*) AS lost,
           MIN(rx_ts_utc)                        AS first_utc,
           MAX(rx_ts_utc)                        AS last_utc,
           MIN(rx_ts_ms)                         AS first_rx_ts_ms,
           MAX(rx_ts_ms)                         AS last_rx_ts_ms
    FROM frames
    GROUP BY gateway_id, session_id, dev_id
    ORDER BY MIN(rx_ts_ms)
    """
    out = []
    for r in con.execute(sql).fetchall():
        d = dict(r)
        g = classify_gaps(_session_key_rows(con, d["gateway_id"], d["session_id"], d["dev_id"]))
        d["skipped_reset"] = g["skipped_reset"]
        d["lost_rf"] = g["lost_rf"]
        d["period_ms"] = g["period_ms"]
        out.append(d)
    return out


def latest_session(con: sqlite3.Connection) -> Optional[dict[str, Any]]:
    r = con.execute(
        "SELECT gateway_id, session_id, dev_id FROM frames "
        "ORDER BY ingested_at DESC, id DESC LIMIT 1").fetchone()
    return dict(r) if r else None


def stats(con: sqlite3.Connection, gateway_id: str, session_id: str, dev_id: int,
          window_minutes: Optional[int] = None) -> dict[str, Any]:
    rows = [dict(r) for r in con.execute(
        "SELECT fcnt, rx_ts_ms, rx_ts_utc, rssi, snr, inter_arrival_ms, source, temp_c, lux "
        "FROM frames WHERE gateway_id=? AND session_id=? AND dev_id=? ORDER BY rx_ts_ms",
        (gateway_id, session_id, dev_id)).fetchall()]
    if window_minutes and rows:
        cutoff = rows[-1]["rx_ts_ms"] - window_minutes * 60_000
        rows = [r for r in rows if r["rx_ts_ms"] >= cutoff]

    g = classify_gaps([(r["fcnt"], r["rx_ts_ms"]) for r in rows])

    def agg(key):
        xs = [r[key] for r in rows if r[key] is not None]
        if not xs:
            return {"mean": None, "min": None, "max": None}
        return {"mean": round(statistics.fmean(xs), 2), "min": min(xs), "max": max(xs)}

    sources = {"live": 0, "backfill": 0, "serial": 0}
    for r in rows:
        sources[r["source"]] = sources.get(r["source"], 0) + 1

    last = rows[-1] if rows else None
    return {
        "gateway_id": gateway_id, "session_id": session_id, "dev_id": dev_id,
        "window_minutes": window_minutes,
        "frames": len(rows),
        "first_utc": rows[0]["rx_ts_utc"] if rows else None,
        "last_utc": last["rx_ts_utc"] if last else None,
        "last_fcnt": last["fcnt"] if last else None,
        "last_rx_ts_ms": last["rx_ts_ms"] if last else None,
        "fcnt_min": min(r["fcnt"] for r in rows) if rows else None,
        "fcnt_max": max(r["fcnt"] for r in rows) if rows else None,
        "expected": g["expected"],
        "lost_total": g["lost_total"],
        "skipped_reset": g["skipped_reset"],
        "lost_rf": g["lost_rf"],
        "per_rf_pct": round(100.0 * g["lost_rf"] / g["expected"], 3) if g["expected"] else None,
        "interval": g["interval"],
        "rssi": agg("rssi"),
        "snr": agg("snr"),
        "sources": sources,
        "gaps": g["gaps"],
    }


# ---------------------------------------------------------------------------
# heartbeats
# ---------------------------------------------------------------------------

def insert_heartbeat(con: sqlite3.Connection, hb: dict[str, Any], received_at: str) -> None:
    hb = dict(hb)
    hb["received_at"] = received_at
    placeholders = ", ".join("?" for _ in HEARTBEAT_COLUMNS)
    con.execute(f"INSERT INTO heartbeats ({', '.join(HEARTBEAT_COLUMNS)}) VALUES ({placeholders})",
                tuple(hb.get(c) for c in HEARTBEAT_COLUMNS))
    con.commit()


def latest_heartbeat(con: sqlite3.Connection, gateway_id: Optional[str] = None) -> Optional[dict[str, Any]]:
    if gateway_id:
        r = con.execute("SELECT * FROM heartbeats WHERE gateway_id=? ORDER BY id DESC LIMIT 1",
                        (gateway_id,)).fetchone()
    else:
        r = con.execute("SELECT * FROM heartbeats ORDER BY id DESC LIMIT 1").fetchone()
    return dict(r) if r else None
