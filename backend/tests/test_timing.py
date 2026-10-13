"""Medidas de tempo por quadro, janela calculada no banco e migracao de banco antigo."""

import sqlite3
from datetime import datetime, timedelta, timezone

import pytest
from fastapi.testclient import TestClient

from app.main import create_app

TOKEN = "t-e-s-t"
H = {"X-Api-Token": TOKEN}


def frame(**over):
    base = {
        "dev_id": 1, "fcnt": 42, "rssi": -23.0, "snr": 12.75, "freq_mhz": 916.8,
        "sf": 7, "bw_khz": 125.0, "cr": 5, "rx_ts_ms": 30214,
        "inter_arrival_ms": 5000, "temp_c": 29.36, "lux": 719,
        "gateway_id": "B446D609AF70", "session_id": "s1", "source": "live",
        "rx_ts_utc": "2026-10-08T12:00:00.000+00:00",
    }
    base.update(over)
    return base


@pytest.fixture
def client(tmp_path):
    app = create_app(db_path=str(tmp_path / "t.db"), token=TOKEN)
    with TestClient(app) as c:
        yield c


def test_timing_fields_roundtrip(client):
    measured = frame(fcnt=1, rx_ts_ms=1000, delivery_ms=12, aead_cycles=53280,
                     aead_us=222.0, sec_call_us=4080)
    unmeasured = frame(fcnt=2, rx_ts_ms=6000)  # gateway antigo, ou caminho que nao mede
    r = client.post("/frames", json=[measured, unmeasured], headers=H)
    assert r.status_code == 200, r.text
    assert r.json()["inserted"] == 2

    rows = {f["fcnt"]: f for f in client.get("/frames").json()}
    assert (rows[1]["delivery_ms"], rows[1]["aead_cycles"],
            rows[1]["aead_us"], rows[1]["sec_call_us"]) == (12, 53280, 222.0, 4080)
    for k in ("delivery_ms", "aead_cycles", "aead_us", "sec_call_us"):
        assert rows[2][k] is None, k


def test_negative_timing_is_rejected(client):
    assert client.post("/frames", json=frame(aead_cycles=-1), headers=H).status_code == 422
    assert client.post("/frames", json=frame(sec_call_us=-5), headers=H).status_code == 422
    assert client.post("/frames", json=frame(delivery_ms=-1), headers=H).status_code == 422


def test_stats_summarises_timing_only_where_measured(client):
    measures = [(52800, 220.0, 4000, 10), (53280, 222.0, 4100, 20), (53760, 224.0, 4200, 30)]
    fs = [frame(fcnt=i, rx_ts_ms=5000 * i, aead_cycles=c, aead_us=u, sec_call_us=s, delivery_ms=d)
          for i, (c, u, s, d) in enumerate(measures)]
    fs.append(frame(fcnt=3, rx_ts_ms=15000))  # sem medida: nao entra em n nem na media
    client.post("/frames", json=fs, headers=H)

    t = client.get("/stats").json()["timing"]
    assert t["aead_us"] == {"n": 3, "mean": 222.0, "min": 220.0, "max": 224.0}
    assert t["aead_cycles"] == {"n": 3, "mean": 53280.0, "min": 52800, "max": 53760}
    assert t["sec_call_us"] == {"n": 3, "mean": 4100.0, "min": 4000, "max": 4200}
    assert t["delivery_ms"] == {"n": 3, "mean": 20.0, "min": 10, "max": 30}


def test_ingest_delay_for_live_but_not_for_serial(client):
    two_s_ago = (datetime.now(timezone.utc) - timedelta(seconds=2)).isoformat(timespec="milliseconds")
    client.post("/frames", headers=H, json=[
        frame(fcnt=1, rx_ts_ms=1000, rx_ts_utc=two_s_ago),
        # Relido de log: a "chegada" e de horas ou dias depois, nao e atraso.
        frame(fcnt=2, rx_ts_ms=6000, source="serial", rx_ts_utc=two_s_ago),
    ])
    rows = {f["fcnt"]: f for f in client.get("/frames").json()}
    assert 1500 <= rows[1]["ingest_delay_ms"] <= 5000
    assert rows[2]["ingest_delay_ms"] is None

    d = client.get("/stats").json()["timing"]["ingest_delay_ms"]
    assert d["n"] == 1 and 1500 <= d["mean"] <= 5000


def test_stats_window_counts_back_from_last_frame(client):
    # 10 quadros, um a cada 10 min. Janela de 30 min = o ultimo e os 3 anteriores.
    client.post("/frames", headers=H,
                json=[frame(fcnt=i, rx_ts_ms=600_000 * i) for i in range(10)])
    s = client.get("/stats", params={"window_minutes": 30}).json()
    assert (s["frames"], s["fcnt_min"], s["fcnt_max"]) == (4, 6, 9)
    assert s["interval"] == {"n": 3, "mean": 600000.0, "std": 0.0, "min": 600000, "max": 600000}
    assert client.get("/stats").json()["frames"] == 10


def test_stats_of_unknown_session_is_empty_not_an_error(client):
    client.post("/frames", json=frame(), headers=H)
    s = client.get("/stats", params={"gateway_id": "B446D609AF70", "session_id": "nao-existe",
                                     "dev_id": 1}).json()
    assert s["frames"] == 0 and s["gaps"] == [] and s["timing"]["aead_us"]["n"] == 0


def test_resend_fills_missing_timing_and_nothing_else(client):
    # Sessao coletada antes de o gateway enviar as medidas: elas estavam so na
    # serial. Reler o log (source=serial) completa a linha que ja existe.
    client.post("/frames", headers=H, json=[frame(fcnt=1, rx_ts_ms=1000),
                                            frame(fcnt=2, rx_ts_ms=6000)])
    replay = [
        frame(fcnt=1, rx_ts_ms=1000, source="serial", rssi=-99.0, temp_c=0.0,
              aead_cycles=53280, aead_us=222.0, sec_call_us=4080, delivery_ms=77),
        frame(fcnt=2, rx_ts_ms=6000, source="serial"),               # sem medida: ignorado
        frame(fcnt=3, rx_ts_ms=11000, source="serial", aead_cycles=53300,
              aead_us=222.1, sec_call_us=4090),                      # nao existia: inserido
    ]
    r = client.post("/frames", json=replay, headers=H)
    assert r.json() == {"received": 3, "inserted": 1, "ignored": 1, "filled": 1}

    rows = {f["fcnt"]: f for f in client.get("/frames").json()}
    assert (rows[1]["aead_cycles"], rows[1]["aead_us"], rows[1]["sec_call_us"]) == (53280, 222.0, 4080)
    # O que ja estava gravado continua como estava, inclusive a origem.
    assert (rows[1]["source"], rows[1]["rssi"], rows[1]["temp_c"]) == ("live", -23.0, 29.36)
    # delivery_ms e da entrega, nao do quadro: um reenvio nao o inventa.
    assert rows[1]["delivery_ms"] is None
    assert rows[2]["aead_cycles"] is None
    assert rows[3]["source"] == "serial"

    # De novo: nada mais a completar.
    assert client.post("/frames", json=replay, headers=H).json() == {
        "received": 3, "inserted": 0, "ignored": 3, "filled": 0}


def test_resend_never_overwrites_a_measurement(client):
    client.post("/frames", headers=H, json=frame(aead_cycles=53280, aead_us=222.0))
    r = client.post("/frames", headers=H,
                    json=frame(aead_cycles=1, aead_us=1.0, sec_call_us=4080))
    # So o campo que faltava entra; os dois ja medidos ficam.
    assert r.json() == {"received": 1, "inserted": 0, "ignored": 0, "filled": 1}
    f = client.get("/frames").json()[0]
    assert (f["aead_cycles"], f["aead_us"], f["sec_call_us"]) == (53280, 222.0, 4080)


# O esquema de antes das medidas de tempo, como esta nos bancos ja coletados.
OLD_DDL = """
CREATE TABLE frames (
    id INTEGER PRIMARY KEY, dev_id INTEGER NOT NULL, fcnt INTEGER NOT NULL,
    rssi REAL NOT NULL, snr REAL NOT NULL, freq_mhz REAL NOT NULL, sf INTEGER NOT NULL,
    bw_khz REAL NOT NULL, cr INTEGER NOT NULL, rx_ts_ms INTEGER NOT NULL,
    inter_arrival_ms INTEGER, temp_c REAL, lux INTEGER, rx_ts_utc TEXT,
    gateway_id TEXT NOT NULL, session_id TEXT NOT NULL,
    source TEXT NOT NULL CHECK (source IN ('live', 'backfill', 'serial')),
    ingested_at TEXT NOT NULL
);
CREATE UNIQUE INDEX ux_frames ON frames (gateway_id, session_id, dev_id, fcnt);
"""


def test_old_database_gains_timing_columns_without_losing_rows(tmp_path):
    path = str(tmp_path / "antigo.db")
    con = sqlite3.connect(path)
    con.executescript(OLD_DDL)
    con.execute(
        "INSERT INTO frames (dev_id, fcnt, rssi, snr, freq_mhz, sf, bw_khz, cr, rx_ts_ms, "
        "inter_arrival_ms, temp_c, lux, rx_ts_utc, gateway_id, session_id, source, ingested_at) "
        "VALUES (1, 7, -30.0, 12.5, 916.8, 7, 125.0, 5, 1000, NULL, 25.0, 500, "
        "'2026-09-24T13:41:34.520+00:00', 'B446D609AF70', 'antiga', 'live', "
        "'2026-09-24T13:41:34.900+00:00')")
    con.commit()
    con.close()

    with TestClient(create_app(db_path=path, token=TOKEN)) as c:
        old = c.get("/frames").json()
        assert len(old) == 1 and old[0]["fcnt"] == 7
        assert old[0]["aead_cycles"] is None and old[0]["sec_call_us"] is None
        assert old[0]["ingest_delay_ms"] == 380  # 34,900 - 34,520

        new = frame(session_id="antiga", fcnt=8, rx_ts_ms=6000, aead_cycles=53000,
                    aead_us=220.8, sec_call_us=4000, delivery_ms=5)
        assert c.post("/frames", json=new, headers=H).json()["inserted"] == 1
        s = c.get("/stats", params={"gateway_id": "B446D609AF70", "session_id": "antiga",
                                    "dev_id": 1}).json()
        assert s["frames"] == 2 and s["timing"]["aead_us"]["n"] == 1
