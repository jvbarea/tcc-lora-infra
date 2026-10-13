"""Schemas de entrada da API.

FrameIn: os 12 primeiros campos sao o contrato da secao 3.2.2 — o mesmo JSON que
o gateway imprime na serial. NUNCA renomear: e o que permite comparar com o
dataset Tour Perret sem retrabalho de ETL. `extra="forbid"` e deliberado: um
campo com nome errado ("rsii") vira 422 na hora, em vez de entrar no banco como
coluna ignorada e sumir do dataset.

HeartbeatIn: os contadores do heartbeat do gateway (os mesmos da linha `# vivo`
da serial). Sem eles o dashboard nao teria replay/auth/crc nem estado do uplink.
"""

from __future__ import annotations

from datetime import datetime
from enum import Enum
from typing import Optional

from pydantic import BaseModel, ConfigDict, Field, field_validator, model_validator


class Source(str, Enum):
    """De onde o quadro veio. Distingue perda de RF de perda de backend.

    live     — recebido pelo radio e postado na hora
    backfill — retido no buffer do gateway por queda do backend, postado depois
    serial   — relido de um log serial (tools/replay_csv.py)
    """

    live = "live"
    backfill = "backfill"
    serial = "serial"


class FrameIn(BaseModel):
    """Um quadro recebido pelo gateway: contrato 3.2.2 + metadados de ingestao."""

    model_config = ConfigDict(extra="forbid")

    # --- contrato 3.2.2: metadados de recepcao + payload logico ---
    dev_id: int = Field(ge=0, le=255, description="Identificador do no (cabecalho em claro).")
    fcnt: int = Field(ge=0, le=0xFFFFFFFF, description="Frame counter monotonico do no.")
    rssi: float = Field(description="RSSI medido pelo gateway, dBm.")
    snr: float = Field(description="SNR medido pelo gateway, dB.")
    freq_mhz: float = Field(gt=0, description="Frequencia do enlace, MHz.")
    sf: int = Field(ge=5, le=12, description="Spreading factor.")
    bw_khz: float = Field(gt=0, description="Largura de banda, kHz.")
    cr: int = Field(ge=5, le=8, description="Coding rate 4/N.")
    rx_ts_ms: int = Field(ge=0, description="millis() do gateway na recepcao (monotonico).")
    inter_arrival_ms: Optional[int] = Field(
        default=None, ge=0,
        description="Intervalo desde o quadro anterior. null no 1o quadro da sessao (ADR-007).")
    temp_c: Optional[float] = Field(default=None, description="Temperatura, C.")
    lux: Optional[int] = Field(default=None, ge=0, description="Iluminancia, lux.")

    # --- metadados de ingestao (ADR-008) ---
    gateway_id: str = Field(min_length=1, max_length=32, description="MAC do gateway.")
    session_id: str = Field(min_length=1, max_length=64,
                            description="Definido pelo gateway: token de boot + sessao do no.")
    source: Source = Field(default=Source.live)
    rx_ts_utc: Optional[str] = Field(
        default=None, description="ISO-8601 UTC. Obrigatorio para `live`.")

    # --- medidas de tempo do gateway, opcionais (ADR-013, adendo) ---
    # Ficam fora da linha de 12 campos da serial: sao do objeto HTTP apenas.
    delivery_ms: Optional[int] = Field(
        default=None, ge=0,
        description="Idade do registro quando o gateway montou o POST, pelo relogio "
                    "monotonico dele: tempo na fila e no backlog.")
    aead_cycles: Optional[int] = Field(
        default=None, ge=0,
        description="Ciclos de CPU da operacao AEAD de decifragem no gateway (so a primitiva).")
    aead_us: Optional[float] = Field(
        default=None, ge=0, description="A mesma operacao, em microssegundos.")
    sec_call_us: Optional[int] = Field(
        default=None, ge=0,
        description="Microssegundos da validacao inteira no gateway: tag, replay e "
                    "gravacao do contador na flash.")

    @field_validator("rx_ts_utc")
    @classmethod
    def _iso8601(cls, v: Optional[str]) -> Optional[str]:
        if v is None:
            return None
        try:
            datetime.fromisoformat(v)
        except ValueError as exc:
            raise ValueError("rx_ts_utc precisa ser ISO-8601") from exc
        return v

    @model_validator(mode="after")
    def _live_needs_utc(self) -> "FrameIn":
        if self.source == Source.live and self.rx_ts_utc is None:
            raise ValueError("quadro live exige rx_ts_utc (o gateway tem NTP)")
        return self


class HeartbeatIn(BaseModel):
    """Contadores do gateway, os mesmos da linha `# vivo` da serial."""

    model_config = ConfigDict(extra="forbid")

    gateway_id: str = Field(min_length=1, max_length=32)
    uptime_s: int = Field(ge=0)
    rx: int = Field(ge=0, description="Quadros aceitos (autenticados) desde o boot.")
    rejected_replay: int = Field(ge=0)
    rejected_auth: int = Field(ge=0)
    rejected_crc: int = Field(ge=0)
    queued: int = Field(ge=0, description="Aceitos pela fila do uplink.")
    delivered: int = Field(ge=0, description="Confirmados pelo backend (HTTP 200).")
    backlog: int = Field(ge=0)
    post_failures: int = Field(ge=0)
    dropped_queue: int = Field(ge=0)
    dropped_backlog: int = Field(ge=0)
    wifi_up: bool
    ntp_synced: bool
    wifi_rssi: Optional[int] = None
    aead: Optional[str] = Field(default=None, max_length=16, description="Backend AEAD em uso.")
