"""Testes da API. Nao precisam de placa nem de servidor rodando."""

import pytest
from fastapi.testclient import TestClient

from app.main import create_app

TOKEN = "t-e-s-t"
H = {"X-Api-Token": TOKEN}


def frame(**over):
    base = {
        "dev_id": 1, "fcnt": 42, "rssi": -23.0, "snr": 12.75, "freq_mhz": 916.8,
        "sf": 7, "bw_khz": 125.0, "cr": 5, "rx_ts_ms": 30214,
        "inter_arrival_ms": 5001, "temp_c": 29.36, "lux": 719,
        "gateway_id": "B446D609AF70", "session_id": "s1", "source": "live",
        "rx_ts_utc": "2026-08-23T20:03:43.214+00:00",
    }
    base.update(over)
    return base


@pytest.fixture
def client(tmp_path):
    app = create_app(db_path=str(tmp_path / "t.db"), token=TOKEN)
    with TestClient(app) as c:
        yield c


def test_health(client):
    r = client.get("/health")
    assert r.status_code == 200
    assert r.json()["frames"] == 0


def test_post_one_frame(client):
    r = client.post("/frames", json=frame(), headers=H)
    assert r.status_code == 200, r.text
    assert r.json() == {"received": 1, "inserted": 1, "ignored": 0}
    assert client.get("/health").json()["frames"] == 1


def test_resend_is_idempotent(client):
    # Retry do gateway nao pode inflar a serie: mesma linha, uma vez so.
    client.post("/frames", json=frame(), headers=H)
    r = client.post("/frames", json=frame(), headers=H)
    assert r.json() == {"received": 1, "inserted": 0, "ignored": 1}
    assert client.get("/health").json()["frames"] == 1


def test_token_required_and_checked(client):
    assert client.post("/frames", json=frame()).status_code == 401
    assert client.post("/frames", json=frame(), headers={"X-Api-Token": "x"}).status_code == 401


def test_unknown_field_is_rejected(client):
    # Protege o schema: campo desconhecido vira 422, nao coluna perdida.
    r = client.post("/frames", json={**frame(), "bogus": 1}, headers=H)
    assert r.status_code == 422


def test_misspelled_contract_field_is_rejected(client):
    f = frame()
    f["rsii"] = f.pop("rssi")
    assert client.post("/frames", json=f, headers=H).status_code == 422


def test_null_inter_arrival_is_accepted(client):
    # ADR-007: primeiro quadro da sessao vem com null, nunca 0.
    r = client.post("/frames", json=frame(inter_arrival_ms=None), headers=H)
    assert r.status_code == 200
    row = client.get("/frames").json()[0]
    assert row["inter_arrival_ms"] is None


def test_live_requires_utc_but_serial_does_not(client):
    bad = frame(); bad.pop("rx_ts_utc")
    assert client.post("/frames", json=bad, headers=H).status_code == 422
    ok = frame(source="serial"); ok.pop("rx_ts_utc")
    assert client.post("/frames", json=ok, headers=H).status_code == 200


def test_batch_post(client):
    batch = [frame(fcnt=i, rx_ts_ms=1000 * i) for i in range(3)]
    r = client.post("/frames", json=batch, headers=H)
    assert r.json() == {"received": 3, "inserted": 3, "ignored": 0}


def test_sessions_summary_counts_lost_frames(client):
    # Sessao s1: fcnt 0,1,2 (0 perdidos). Sessao s2: fcnt 0,2,3 (1 perdido).
    s1 = [frame(session_id="s1", fcnt=i, rx_ts_ms=i) for i in (0, 1, 2)]
    s2 = [frame(session_id="s2", fcnt=i, rx_ts_ms=100 + i) for i in (0, 2, 3)]
    client.post("/frames", json=s1 + s2, headers=H)
    sess = {s["session_id"]: s for s in client.get("/sessions").json()}
    assert sess["s1"]["frames"] == 3 and sess["s1"]["lost"] == 0
    assert sess["s2"]["frames"] == 3 and sess["s2"]["lost"] == 1
    assert sess["s2"]["fcnt_min"] == 0 and sess["s2"]["fcnt_max"] == 3


def test_get_frames_filters_by_session(client):
    client.post("/frames", json=[frame(session_id="a", fcnt=1),
                                 frame(session_id="b", fcnt=1)], headers=H)
    assert len(client.get("/frames", params={"session_id": "a"}).json()) == 1
    assert len(client.get("/frames").json()) == 2


def test_contract_fields_survive_roundtrip(client):
    client.post("/frames", json=frame(), headers=H)
    row = client.get("/frames").json()[0]
    for k in ("dev_id", "fcnt", "rssi", "snr", "freq_mhz", "sf", "bw_khz", "cr",
              "rx_ts_ms", "inter_arrival_ms", "temp_c", "lux"):
        assert k in row, k
    assert row["rssi"] == -23.0 and row["fcnt"] == 42
    assert row["ingested_at"]  # preenchido pelo servidor
