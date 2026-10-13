"""Persistencia em SQLite, com SQL explicito (sem ORM).

Fonte da verdade do dataset. E um arquivo: copiar e versionar (se pequeno) e o
backup; `pandas.read_sql` le direto no notebook.

Os agregados de uma sessao (cadencia, buracos, medias) sao calculados DENTRO do
SQLite, e nao carregando a sessao em Python: o dashboard os pede a cada poucos
segundos, e uma sessao de uma semana tem mais de 100 mil quadros.
"""

from __future__ import annotations

import math
import sqlite3
from typing import Any, Iterable, Optional

from .gaps import DEFAULT_PERIOD_MS, classify_gap

# Medidas de tempo do gateway, opcionais: so o objeto HTTP as carrega, e so o
# caminho que mede as preenche. Entraram depois da primeira versao do banco, por
# isso init() as acrescenta a um banco antigo (ver _migrate).
TIMING_COLUMNS = {
    "delivery_ms": "INTEGER",   # idade do registro quando o gateway montou o POST
    "aead_cycles": "INTEGER",   # ciclos de CPU da operacao AEAD de decifragem
    "aead_us": "REAL",          # a mesma operacao, em microssegundos
    "sec_call_us": "INTEGER",   # validacao inteira: tag, replay e gravacao na flash
}

# Ordem canonica das colunas de ingestao. Os 12 do contrato + 5 de ingestao + tempo.
COLUMNS = [
    "dev_id", "fcnt", "rssi", "snr", "freq_mhz", "sf", "bw_khz", "cr",
    "rx_ts_ms", "inter_arrival_ms", "temp_c", "lux",
    "rx_ts_utc", "gateway_id", "session_id", "source", "ingested_at",
    *TIMING_COLUMNS,
]

HEARTBEAT_COLUMNS = [
    "gateway_id", "received_at", "uptime_s", "rx", "rejected_replay", "rejected_auth",
    "rejected_crc", "queued", "delivered", "backlog", "post_failures",
    "dropped_queue", "dropped_backlog", "wifi_up", "ntp_synced", "wifi_rssi", "aead",
]

# Atraso do radio ate o banco: chegada no servidor menos o instante de recepcao
# que o gateway informou. Inclui a rede E a diferenca entre o relogio do gateway
# (NTP) e o do servidor, entao pode ate sair negativo se o servidor estiver
# atrasado. Nao vale para quadros relidos de log (`serial`).
INGEST_DELAY_SQL = (
    "CASE WHEN source <> 'serial' AND rx_ts_utc IS NOT NULL THEN "
    "CAST(ROUND((julianday(ingested_at) - julianday(rx_ts_utc)) * 86400000.0) AS INTEGER) END"
)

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
    ingested_at      TEXT    NOT NULL,
    -- medidas de tempo do gateway (opcionais)
    delivery_ms      INTEGER,
    aead_cycles      INTEGER,
    aead_us          REAL,
    sec_call_us      INTEGER
);
-- Reenvio idempotente: o mesmo quadro duas vezes vira uma linha, nao duas.
CREATE UNIQUE INDEX IF NOT EXISTS ux_frames
    ON frames (gateway_id, session_id, dev_id, fcnt);
CREATE INDEX IF NOT EXISTS ix_frames_session ON frames (session_id, fcnt);
-- Janela de tempo e ordem cronologica de uma sessao, sem varrer a tabela.
CREATE INDEX IF NOT EXISTS ix_frames_key_ts
    ON frames (gateway_id, session_id, dev_id, rx_ts_ms);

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


def _migrate(con: sqlite3.Connection) -> None:
    """Acrescenta a um banco antigo as colunas que entraram depois. So ADD
    COLUMN: nenhuma linha existente muda, e as novas colunas ficam NULL nelas."""
    have = {r[1] for r in con.execute("PRAGMA table_info(frames)")}
    for name, sql_type in TIMING_COLUMNS.items():
        if name not in have:
            con.execute(f"ALTER TABLE frames ADD COLUMN {name} {sql_type}")


def init(path: str) -> None:
    con = connect(path)
    try:
        con.executescript(DDL)
        _migrate(con)
        con.commit()
    finally:
        con.close()


# ---------------------------------------------------------------------------
# frames
# ---------------------------------------------------------------------------

# Medidas que um reenvio pode COMPLETAR numa linha que ja existe: as do
# processamento do quadro, que valem o mesmo em qualquer envio. `delivery_ms`
# fica de fora de proposito: e da entrega, e a que conta e a primeira.
FILLABLE_COLUMNS = ["aead_cycles", "aead_us", "sec_call_us"]

_FILL_SQL = (
    "UPDATE frames SET "
    + ", ".join(f"{c} = COALESCE({c}, :{c})" for c in FILLABLE_COLUMNS)
    + " WHERE gateway_id = :gateway_id AND session_id = :session_id"
      " AND dev_id = :dev_id AND fcnt = :fcnt AND ("
    + " OR ".join(f"({c} IS NULL AND :{c} IS NOT NULL)" for c in FILLABLE_COLUMNS)
    + ")"
)


def insert_frames(con: sqlite3.Connection, frames: Iterable[dict[str, Any]],
                  ingested_at: str) -> tuple[int, int, int]:
    """Insere com INSERT OR IGNORE. Devolve (inseridos, completados, ignorados).

    Um reenvio nunca altera o que ja esta gravado. A unica coisa que ele pode
    fazer e completar uma medida de tempo que a linha ainda nao tem: e o caso de
    reler o log de uma sessao coletada antes de o gateway enviar essas medidas
    (elas estavam so na serial). Valor ja gravado nao e sobrescrito.
    """
    rows, fills = [], []
    for f in frames:
        f = dict(f)
        f["ingested_at"] = ingested_at
        rows.append(tuple(f.get(c) for c in COLUMNS))
        if any(f.get(c) is not None for c in FILLABLE_COLUMNS):
            fills.append({k: f.get(k) for k in
                          ("gateway_id", "session_id", "dev_id", "fcnt", *FILLABLE_COLUMNS)})

    placeholders = ", ".join("?" for _ in COLUMNS)
    sql = f"INSERT OR IGNORE INTO frames ({', '.join(COLUMNS)}) VALUES ({placeholders})"

    before = con.total_changes
    con.executemany(sql, rows)
    inserted = con.total_changes - before
    filled = 0
    # So ha o que completar se algum quadro ja existia. No caminho normal (gateway
    # enviando quadros novos) este UPDATE nem roda.
    if fills and inserted < len(rows):
        con.executemany(_FILL_SQL, fills)
        filled = con.total_changes - before - inserted
    con.commit()
    return inserted, filled, len(rows) - inserted - filled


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
    sql = f"SELECT *, {INGEST_DELAY_SQL} AS ingest_delay_ms FROM frames"
    if where:
        sql += " WHERE " + " AND ".join(where)
    order = "DESC" if newest_first else "ASC"
    sql += f" ORDER BY gateway_id, session_id, rx_ts_ms {order} LIMIT ? OFFSET ?"
    args += [limit, offset]
    return [dict(r) for r in con.execute(sql, args).fetchall()]


def _where(key: tuple, cutoff_ms: Optional[int]) -> tuple[str, list]:
    """Filtro de uma sessao (gateway, sessao, dev), opcionalmente a partir de um
    rx_ts_ms. Casa com o indice ix_frames_key_ts."""
    sql, args = "gateway_id=? AND session_id=? AND dev_id=?", list(key)
    if cutoff_ms is not None:
        sql += " AND rx_ts_ms >= ?"
        args.append(cutoff_ms)
    return sql, args


def _gap_summary(con: sqlite3.Connection, key: tuple,
                 cutoff_ms: Optional[int] = None) -> dict[str, Any]:
    """Cadencia e buracos de fcnt de uma sessao, calculados no SQLite.

    A funcao de janela LAG compara cada quadro com o anterior em ordem de
    chegada. Sai daqui so o que interessa: os agregados dos intervalos entre
    quadros CONSECUTIVOS (fcnt + 1) e uma linha por buraco. A decisao de cada
    buraco (reinicio ou perda de RF) continua em gaps.classify_gap.
    """
    where, args = _where(key, cutoff_ms)
    cte = ("WITH w AS (SELECT fcnt, rx_ts_ms, "
           "fcnt - LAG(fcnt) OVER (ORDER BY rx_ts_ms) AS dfcnt, "
           "rx_ts_ms - LAG(rx_ts_ms) OVER (ORDER BY rx_ts_ms) AS dt "
           f"FROM frames WHERE {where}) ")

    n, mean, lo, hi = con.execute(
        cte + "SELECT COUNT(*), AVG(dt), MIN(dt), MAX(dt) FROM w WHERE dfcnt = 1", args).fetchone()
    std = None
    if n > 1:
        # Soma dos quadrados em torno da media, e nao de dt: evita subtrair dois
        # numeros enormes quase iguais.
        ss = con.execute(cte + "SELECT SUM((dt - ?) * (dt - ?)) FROM w WHERE dfcnt = 1",
                         [*args, mean, mean]).fetchone()[0]
        std = math.sqrt(ss / (n - 1))
    period = mean if n else DEFAULT_PERIOD_MS

    gaps, skipped, lost = [], 0, 0
    for fcnt, dfcnt, dt in con.execute(
            cte + "SELECT fcnt, dfcnt, dt FROM w WHERE dfcnt > 1 ORDER BY rx_ts_ms", args).fetchall():
        missing = dfcnt - 1
        kind = classify_gap(missing, dt, fcnt, period)
        gaps.append({"from_fcnt": fcnt - dfcnt, "to_fcnt": fcnt, "missing": missing,
                     "interval_ms": dt, "kind": kind})
        if kind == "reset":
            skipped += missing
        else:
            lost += missing

    return {
        "period_ms": round(period, 2),
        "interval": {"n": n, "mean": round(mean, 2) if n else None,
                     "std": round(std, 2) if std is not None else None, "min": lo, "max": hi},
        "gaps": gaps, "skipped_reset": skipped, "lost_rf": lost,
    }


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
        g = _gap_summary(con, (d["gateway_id"], d["session_id"], d["dev_id"]))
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


# Medidas de tempo resumidas em /stats: nome -> expressao SQL.
_TIMING_METRICS = {
    "delivery_ms": "delivery_ms",
    "ingest_delay_ms": INGEST_DELAY_SQL,
    "aead_cycles": "aead_cycles",
    "aead_us": "aead_us",
    "sec_call_us": "sec_call_us",
}


def stats(con: sqlite3.Connection, gateway_id: str, session_id: str, dev_id: int,
          window_minutes: Optional[int] = None) -> dict[str, Any]:
    key = (gateway_id, session_id, dev_id)
    key_where, key_args = _where(key, None)
    last = con.execute(
        f"SELECT fcnt, rx_ts_ms, rx_ts_utc FROM frames WHERE {key_where} "
        "ORDER BY rx_ts_ms DESC LIMIT 1", key_args).fetchone()

    out: dict[str, Any] = {
        "gateway_id": gateway_id, "session_id": session_id, "dev_id": dev_id,
        "window_minutes": window_minutes,
    }
    if last is None:
        empty = {"mean": None, "min": None, "max": None}
        out.update({
            "frames": 0, "first_utc": None, "last_utc": None, "last_fcnt": None,
            "last_rx_ts_ms": None, "fcnt_min": None, "fcnt_max": None, "expected": 0,
            "lost_total": 0, "skipped_reset": 0, "lost_rf": 0, "per_rf_pct": None,
            "interval": {"n": 0, "mean": None, "std": None, "min": None, "max": None},
            "rssi": dict(empty), "snr": dict(empty),
            "sources": {"live": 0, "backfill": 0, "serial": 0}, "gaps": [],
            "timing": {name: {"n": 0, **empty} for name in _TIMING_METRICS},
        })
        return out

    # A janela conta para tras a partir do ULTIMO quadro da sessao, nao de agora:
    # uma sessao encerrada continua mostrando a sua ultima hora.
    cutoff = last["rx_ts_ms"] - window_minutes * 60_000 if window_minutes else None
    where, args = _where(key, cutoff)

    timing_sql = ", ".join(f"COUNT({e}), AVG({e}), MIN({e}), MAX({e})"
                           for e in _TIMING_METRICS.values())
    a = con.execute(
        "SELECT COUNT(*), MIN(fcnt), MAX(fcnt), "
        "AVG(rssi), MIN(rssi), MAX(rssi), AVG(snr), MIN(snr), MAX(snr), "
        "SUM(source = 'live'), SUM(source = 'backfill'), SUM(source = 'serial'), "
        f"{timing_sql} FROM frames WHERE {where}", args).fetchone()
    first_utc = con.execute(
        f"SELECT rx_ts_utc FROM frames WHERE {where} ORDER BY rx_ts_ms ASC LIMIT 1",
        args).fetchone()[0]

    n, fcnt_min, fcnt_max = a[0], a[1], a[2]
    g = _gap_summary(con, key, cutoff)
    expected = fcnt_max - fcnt_min + 1

    def mmm(i: int) -> dict[str, Any]:
        mean = a[i]
        return {"mean": round(mean, 2) if mean is not None else None, "min": a[i + 1], "max": a[i + 2]}

    timing = {}
    for j, name in enumerate(_TIMING_METRICS):
        i = 12 + 4 * j
        timing[name] = {"n": a[i], **mmm(i + 1)}

    out.update({
        "frames": n,
        "first_utc": first_utc,
        "last_utc": last["rx_ts_utc"],
        "last_fcnt": last["fcnt"],
        "last_rx_ts_ms": last["rx_ts_ms"],
        "fcnt_min": fcnt_min,
        "fcnt_max": fcnt_max,
        "expected": expected,
        "lost_total": expected - n,
        "skipped_reset": g["skipped_reset"],
        "lost_rf": g["lost_rf"],
        "per_rf_pct": round(100.0 * g["lost_rf"] / expected, 3) if expected else None,
        "interval": g["interval"],
        "rssi": mmm(3),
        "snr": mmm(6),
        "sources": {"live": a[9] or 0, "backfill": a[10] or 0, "serial": a[11] or 0},
        "gaps": g["gaps"],
        "timing": timing,
    })
    return out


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
