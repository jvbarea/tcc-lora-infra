"""Classificacao de buracos de fcnt: perda de RF ou salto por reinicio do no.

Regra (ver ADR-012, adendo de 2026-09-23, e CLAUDE.md "Armadilhas"):

- O no persiste o fcnt em blocos de FCNT_STORE_INTERVAL. Ao reiniciar, recomeca
  no proximo multiplo — os numeros pulados NUNCA foram transmitidos.
- Perda de RF: o no transmitiu, o gateway nao recebeu. O intervalo entre os dois
  quadros recebidos e ~ (faltam + 1) x periodo, porque o no seguiu o relogio.
- Salto por reinicio: o intervalo e MENOR que isso (o no reiniciou e voltou a
  transmitir em segundos) e o fcnt novo cai num multiplo do intervalo de
  gravacao.

Um reinicio que coincida com perda real nao e separavel; conta como reinicio.
Mesma regra em tools/analyze_log.py.
"""

from __future__ import annotations

import statistics
from typing import Iterable, Optional

# Espelha firmware/libs/lora_contract/src/fcnt_store.h. Mudou la, muda aqui.
FCNT_STORE_INTERVAL = 32
DEFAULT_PERIOD_MS = 5000.0
RESET_TOLERANCE = 0.75  # intervalo abaixo de 75% do esperado para perda => reinicio


def classify_gap(missing: int, interval_ms: float, to_fcnt: int, period_ms: float) -> str:
    """'reset' ou 'rf' para UM buraco de `missing` contadores. A regra mora so aqui:
    quem acha os buracos (classify_gaps em memoria, ou o banco em SQL) chama esta
    funcao para decidir."""
    expected_if_rf = (missing + 1) * period_ms
    is_reset = (to_fcnt % FCNT_STORE_INTERVAL == 0) and (interval_ms < RESET_TOLERANCE * expected_if_rf)
    return "reset" if is_reset else "rf"


def classify_gaps(rows: Iterable[tuple[int, int]], period_ms: Optional[float] = None) -> dict:
    """rows: (fcnt, rx_ts_ms) de UMA sessao. Devolve contagens e a lista de buracos."""
    rows = sorted(rows, key=lambda r: r[1])
    n = len(rows)
    if n == 0:
        return {"received": 0, "expected": 0, "lost_total": 0, "skipped_reset": 0,
                "lost_rf": 0, "period_ms": period_ms or DEFAULT_PERIOD_MS, "gaps": [],
                "interval": {"n": 0, "mean": None, "std": None, "min": None, "max": None}}

    fc = [r[0] for r in rows]
    ts = [r[1] for r in rows]

    # Cadencia medida SO entre quadros consecutivos (fcnt+1): buracos nao entram.
    consecutive = [ts[i] - ts[i - 1] for i in range(1, n) if fc[i] - fc[i - 1] == 1]
    if period_ms is None:
        period_ms = statistics.median(consecutive) if consecutive else DEFAULT_PERIOD_MS

    skipped = lost = 0
    gaps = []
    for i in range(1, n):
        g = fc[i] - fc[i - 1] - 1
        if g <= 0:
            continue
        dt = ts[i] - ts[i - 1]
        kind = classify_gap(g, dt, fc[i], period_ms)
        gaps.append({"from_fcnt": fc[i - 1], "to_fcnt": fc[i], "missing": g,
                     "interval_ms": dt, "kind": kind})
        if kind == "reset":
            skipped += g
        else:
            lost += g

    expected = max(fc) - min(fc) + 1
    interval = {
        "n": len(consecutive),
        "mean": round(statistics.fmean(consecutive), 2) if consecutive else None,
        "std": round(statistics.stdev(consecutive), 2) if len(consecutive) > 1 else None,
        "min": min(consecutive) if consecutive else None,
        "max": max(consecutive) if consecutive else None,
    }
    return {"received": n, "expected": expected, "lost_total": expected - n,
            "skipped_reset": skipped, "lost_rf": lost, "period_ms": period_ms,
            "gaps": gaps, "interval": interval}
