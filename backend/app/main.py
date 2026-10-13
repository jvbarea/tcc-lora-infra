"""API de ingestao + dashboard. O gateway e CLIENTE (POST); o servidor persiste.

Seguranca do enlace gateway -> API (ADR-008): HTTP simples numa LAN confiavel
com token no header `X-Api-Token`. O ESP32 nao toca a internet. Isto e decisao
de escopo declarada, nao esquecimento — ver docs/dossie-tcc.md §6.4.

Documentacao interativa gerada pelo FastAPI: /docs (Swagger UI) e /redoc.
"""

from __future__ import annotations

import hmac
import os
from datetime import datetime, timezone
from pathlib import Path
from typing import Optional, Union

from fastapi import Body, Depends, FastAPI, Header, HTTPException, Query
from fastapi.responses import FileResponse

from . import db as dbm
from .schemas import FrameIn, HeartbeatIn

STATIC_DIR = Path(__file__).parent / "static"

TAGS = [
    {"name": "ingestao", "description": "O que o gateway envia: quadros e heartbeat. Exigem `X-Api-Token`."},
    {"name": "consulta", "description": "Leitura para o dashboard, o ETL e a frente de ML."},
    {"name": "dashboard", "description": "Pagina de monitoramento servida pelo proprio backend."},
]


def create_app(db_path: Optional[str] = None, token: Optional[str] = None) -> FastAPI:
    db_path = db_path or os.environ.get("LORA_DB", "lora.db")
    token = token or os.environ.get("LORA_API_TOKEN", "dev-token")
    dbm.init(db_path)

    app = FastAPI(
        title="tcc-lora-infra backend",
        version="0.2.0",
        description=(
            "Ingestao dos quadros do gateway LoRa (contrato da secao 3.2.2 + metadados de "
            "ingestao) em SQLite, com consultas para dashboard e ETL. Reenvio e idempotente."
        ),
        openapi_tags=TAGS,
    )

    def get_con():
        con = dbm.connect(db_path)
        try:
            yield con
        finally:
            con.close()

    def require_token(x_api_token: Optional[str] = Header(default=None)):
        # compare_digest: comparacao em tempo constante (nao vaza por timing).
        if x_api_token is None or not hmac.compare_digest(x_api_token, token):
            raise HTTPException(status_code=401, detail="token invalido ou ausente")

    def now_iso() -> str:
        return datetime.now(timezone.utc).isoformat(timespec="milliseconds")

    # ------------------------------------------------------------------ dashboard
    @app.get("/", tags=["dashboard"], include_in_schema=False)
    def dashboard():
        return FileResponse(STATIC_DIR / "index.html")

    @app.get("/health", tags=["consulta"], summary="Vivo + contagem de quadros")
    def health(con=Depends(get_con)):
        return {"status": "ok", "frames": dbm.count(con), "db": db_path, "server_utc": now_iso()}

    # ------------------------------------------------------------------ ingestao
    @app.post("/frames", tags=["ingestao"], dependencies=[Depends(require_token)],
              summary="Recebe um quadro ou uma lista; reenvio e ignorado, nao duplicado")
    def post_frames(
        body: Union[list[FrameIn], FrameIn] = Body(...),
        con=Depends(get_con),
    ):
        # `filled`: quadros que ja existiam e ganharam uma medida de tempo que
        # faltava (ver db.insert_frames). Nada alem disso muda num reenvio.
        frames = body if isinstance(body, list) else [body]
        if not frames:
            return {"received": 0, "inserted": 0, "ignored": 0, "filled": 0}
        payload = [f.model_dump(mode="json") for f in frames]
        inserted, filled, ignored = dbm.insert_frames(con, payload, now_iso())
        return {"received": len(frames), "inserted": inserted, "ignored": ignored, "filled": filled}

    @app.post("/heartbeat", tags=["ingestao"], dependencies=[Depends(require_token)],
              summary="Contadores do gateway (seguranca e uplink), a cada ~30 s")
    def post_heartbeat(body: HeartbeatIn, con=Depends(get_con)):
        dbm.insert_heartbeat(con, body.model_dump(mode="json"), now_iso())
        return {"ok": True}

    # ------------------------------------------------------------------ consulta
    @app.get("/frames", tags=["consulta"], summary="Quadros, com filtros")
    def get_frames(
        dev_id: Optional[int] = Query(default=None, ge=0, le=255),
        session_id: Optional[str] = None,
        gateway_id: Optional[str] = None,
        since_ms: Optional[int] = Query(default=None, ge=0, description="rx_ts_ms minimo"),
        newest_first: bool = False,
        limit: int = Query(default=1000, ge=1, le=10000),
        offset: int = Query(default=0, ge=0),
        con=Depends(get_con),
    ):
        return dbm.list_frames(con, dev_id=dev_id, session_id=session_id, gateway_id=gateway_id,
                               since_ms=since_ms, newest_first=newest_first,
                               limit=limit, offset=offset)

    @app.get("/sessions", tags=["consulta"],
             summary="Resumo por sessao: quadros, faixa de fcnt, perda de RF e saltos por reinicio")
    def get_sessions(con=Depends(get_con)):
        return dbm.sessions(con)

    @app.get("/stats", tags=["consulta"],
             summary="Agregados de uma sessao (padrao: a mais recente), opcionalmente numa janela")
    def get_stats(
        session_id: Optional[str] = None,
        gateway_id: Optional[str] = None,
        dev_id: Optional[int] = Query(default=None, ge=0, le=255),
        window_minutes: Optional[int] = Query(default=None, ge=1, le=100000),
        con=Depends(get_con),
    ):
        if session_id is None or gateway_id is None or dev_id is None:
            latest = dbm.latest_session(con)
            if latest is None:
                raise HTTPException(status_code=404, detail="nenhum quadro no banco")
            gateway_id = gateway_id or latest["gateway_id"]
            session_id = session_id or latest["session_id"]
            dev_id = latest["dev_id"] if dev_id is None else dev_id
        s = dbm.stats(con, gateway_id, session_id, dev_id, window_minutes)
        # Idade do ultimo quadro pelo relogio do SERVIDOR. Se o notebook nao estiver
        # sincronizado com o NTP do gateway, isto carrega esse desvio (visto: ~0,5 s).
        s["last_age_s"] = None
        if s["last_utc"]:
            try:
                last = datetime.fromisoformat(s["last_utc"])
                s["last_age_s"] = round((datetime.now(timezone.utc) - last).total_seconds(), 1)
            except ValueError:
                pass
        s["server_utc"] = now_iso()
        return s

    @app.get("/heartbeat", tags=["consulta"], summary="Ultimo heartbeat do gateway")
    def get_heartbeat(gateway_id: Optional[str] = None, con=Depends(get_con)):
        hb = dbm.latest_heartbeat(con, gateway_id)
        if hb is None:
            raise HTTPException(status_code=404, detail="nenhum heartbeat recebido")
        return hb

    return app


# Para `uvicorn app.main:app`.
app = create_app()
