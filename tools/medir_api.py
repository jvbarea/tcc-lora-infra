"""Mede memória e CPU da API para estimar o custo de hospedagem.

Sobe uma cópia da API numa porta separada, com banco TEMPORÁRIO, simula o
gateway (um POST por quadro e heartbeats), completa uma semana de quadros na
mesma sessão e mede um ciclo de atualização do dashboard. Não toca no
backend/lora.db. Resultado de 2026-10-01 em docs/plano-railway.md.

Só Windows: o processo do servidor é achado pela porta, via PowerShell, porque
o python.exe do venv no Windows é um lançador e o servidor real é o processo
filho. Usa o Python do backend (backend/.venv) para subir a API; este script
só usa a biblioteca padrão.

Uso:
    py tools/medir_api.py              # porta 8765
    py tools/medir_api.py --porta 8799
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BACKEND = ROOT / "backend"
VENV_PY = BACKEND / ".venv" / "Scripts" / "python.exe"
WEEK = 7 * 24 * 3600 // 5          # quadros em uma semana a 5 s
MONTH_S = 30 * 24 * 3600

# railway.com/pricing, conferido em 2026-10-01
PRICE_MEM_GB_MONTH = 10.0
PRICE_VCPU_MONTH = 20.0


def ps(cmd: str) -> str:
    return subprocess.run(["powershell", "-NoProfile", "-Command", cmd],
                          capture_output=True, text=True).stdout.strip()


def frame(fcnt: int, ts: int) -> dict:
    return {"dev_id": 1, "fcnt": fcnt, "rssi": -33.0, "snr": 12.5, "freq_mhz": 916.8, "sf": 7,
            "bw_khz": 125.0, "cr": 5, "rx_ts_ms": ts, "inter_arrival_ms": 5000 if fcnt else None,
            "temp_c": 25.0, "lux": 500, "gateway_id": "B446D609AF70", "session_id": "s1",
            "source": "live", "rx_ts_utc": "2026-10-01T12:00:00.000+00:00"}


HEARTBEAT = {"gateway_id": "B446D609AF70", "uptime_s": 1, "rx": 1, "rejected_replay": 0,
             "rejected_auth": 0, "rejected_crc": 0, "queued": 1, "delivered": 1, "backlog": 0,
             "post_failures": 0, "dropped_queue": 0, "dropped_backlog": 0, "wifi_up": True,
             "ntp_synced": True, "wifi_rssi": -50, "aead": "aes128gcm"}


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--porta", type=int, default=8765)
    port = ap.parse_args().porta
    base = f"http://127.0.0.1:{port}"

    if not VENV_PY.exists():
        sys.exit(f"venv do backend não encontrado em {VENV_PY}")
    if ps(f"Get-NetTCPConnection -LocalPort {port} -State Listen -ErrorAction SilentlyContinue"):
        sys.exit(f"porta {port} já está em uso; use --porta")

    tmp = Path(tempfile.mkdtemp(prefix="medir_api_"))
    env = dict(os.environ, LORA_DB=str(tmp / "medicao.db"), LORA_API_TOKEN="t")
    proc = subprocess.Popen([str(VENV_PY), "-m", "uvicorn", "app.main:app", "--host", "127.0.0.1",
                             "--port", str(port), "--log-level", "warning"], cwd=BACKEND, env=env)

    def get(path: str) -> bytes:
        with urllib.request.urlopen(base + path, timeout=300) as r:
            return r.read()

    def post(path: str, body) -> bytes:
        req = urllib.request.Request(base + path, data=json.dumps(body).encode(), method="POST",
                                     headers={"Content-Type": "application/json", "X-Api-Token": "t"})
        with urllib.request.urlopen(req, timeout=300) as r:
            return r.read()

    spid = None
    try:
        for _ in range(150):
            try:
                get("/health")
                break
            except Exception:
                time.sleep(0.2)
        spid = int(ps(f"(Get-NetTCPConnection -LocalPort {port} -State Listen).OwningProcess")
                   .splitlines()[0])

        def mem_cpu() -> tuple[float, float, float]:
            out = ps(f"$p=Get-Process -Id {spid}; \"$($p.WorkingSet64) $($p.PeakWorkingSet64) "
                     f"$($p.TotalProcessorTime.TotalMilliseconds)\"").split()
            return int(out[0]) / 2**20, int(out[1]) / 2**20, float(out[2].replace(",", "."))

        r: dict[str, float] = {}
        r["ocioso_mb"], _, c0 = mem_cpu()

        n = 1000                                   # tráfego do gateway: um POST por quadro
        for i in range(n):
            post("/frames", frame(i, i * 5000))
        _, _, c1 = mem_cpu()
        r["cpu_ms_por_post"] = (c1 - c0) / n
        for _ in range(200):
            post("/heartbeat", HEARTBEAT)
        r["apos_trafego_mb"], _, c2 = mem_cpu()
        r["cpu_ms_por_heartbeat"] = (c2 - c1) / 200

        i = n                                      # completa uma semana na mesma sessão
        while i < WEEK:
            post("/frames", [frame(k, k * 5000) for k in range(i, min(i + 2000, WEEK))])
            i += 2000
        db = tmp / "medicao.db"
        r["db_mb_semana"] = sum(p.stat().st_size for p in (db, Path(str(db) + "-wal"))
                                if p.exists()) / 2**20
        r["apos_semana_mb"], _, c3 = mem_cpu()

        q = "gateway_id=B446D609AF70&session_id=s1&dev_id=1"   # um ciclo do dashboard (janela 1 h)
        last = (WEEK - 1) * 5000
        cycles = 10
        t0 = time.perf_counter()
        for _ in range(cycles):
            get("/sessions")
            get(f"/stats?{q}&window_minutes=60")
            get(f"/frames?{q}&since_ms={last}&limit=10000")
            get("/heartbeat?gateway_id=B446D609AF70")
        r["ciclo_dashboard_s"] = (time.perf_counter() - t0) / cycles
        _, _, c4 = mem_cpu()
        r["cpu_ms_por_ciclo_dashboard"] = (c4 - c3) / cycles
        t0 = time.perf_counter()
        get(f"/stats?{q}")
        r["stats_semana_inteira_s"] = time.perf_counter() - t0
        r["final_mb"], r["pico_mb"], _ = mem_cpu()
    finally:
        if spid:
            ps(f"Stop-Process -Id {spid} -Force")
        proc.terminate()
        time.sleep(0.5)
        shutil.rmtree(tmp, ignore_errors=True)

    # Estimativa mensal. O dashboard espera 5 s depois de cada atualização.
    gateway_cpu_s = (MONTH_S / 5 + MONTH_S / 30) * r["cpu_ms_por_post"] / 1000
    dash_frac = (r["cpu_ms_por_ciclo_dashboard"] / 1000) / (5 + r["ciclo_dashboard_s"])
    est = {
        "memoria_usd_mes": [round(r["apos_semana_mb"] / 1024 * PRICE_MEM_GB_MONTH, 2),
                            round(r["final_mb"] / 1024 * PRICE_MEM_GB_MONTH, 2)],
        "cpu_gateway_usd_mes": round(gateway_cpu_s / MONTH_S * PRICE_VCPU_MONTH, 3),
        "dashboard_aberto_24h_usd_mes": round(dash_frac * PRICE_VCPU_MONTH, 2),
    }
    print(json.dumps({"medido": {k: round(v, 2) for k, v in r.items()}, "estimativa": est},
                     indent=1, ensure_ascii=False))


if __name__ == "__main__":
    main()
