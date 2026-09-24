#pragma once
//
// Rastreio por dev_id: intervalo entre quadros e deteccao de sessao.
//
// Uma sessao nova comeca quando o fcnt ANDA PARA TRAS — o no reiniciou. Nesse
// quadro o inter_arrival_ms e NULO (ADR-007): medir o intervalo contra o ultimo
// quadro da sessao anterior produz um numero que atravessa o reset e nao
// descreve cadencia nenhuma. Foi exatamente esse ponto (8313 ms) que deslocou a
// media de 5000,00 para 5003,35 e o desvio de 1,00 para 105 ms na primeira
// analise. Aqui o problema e resolvido NA ORIGEM, nao no ETL.
//
// Relacao com o anti-replay (Marco 7): regressao de fcnt que FALHA na
// autenticacao e replay (replay.h rejeita antes de chegar aqui); regressao que
// PASSA e reinicio legitimo, tratado aqui como sessao nova. Com o fcnt
// persistido no no (invariante do nonce), o segundo caso deixa de existir.
//
// Puro: sem Serial, sem radio. Testado em tests/test_gateway.

#include <Arduino.h>
#include <string.h>

typedef struct {
    bool     seen;
    uint32_t last_fcnt;
    uint32_t last_rx_ms;
    uint16_t session_n;
} dev_state_t;

// Indexado por dev_id (8 bits): 256 entradas, ~3 KB. Barato e sem alocacao.
typedef struct {
    dev_state_t d[256];
} dev_tracker_t;

typedef struct {
    int32_t  inter_arrival_ms;  // -1 = null
    uint16_t session_n;
    bool     new_session;
} dev_observation_t;

inline void dev_tracker_init(dev_tracker_t &t) {
    memset(&t, 0, sizeof(t));
}

inline dev_observation_t dev_tracker_observe(dev_tracker_t &t, uint8_t dev_id,
                                             uint32_t fcnt, uint32_t rx_ms) {
    dev_state_t &s = t.d[dev_id];
    dev_observation_t o;

    if (!s.seen) {
        s.seen = true;
        s.session_n = 1;
        o.new_session = true;
        o.inter_arrival_ms = -1;
    } else if (fcnt < s.last_fcnt) {
        s.session_n++;
        o.new_session = true;
        o.inter_arrival_ms = -1;
    } else {
        o.new_session = false;
        // Subtracao sem sinal trata o wraparound do millis() (~49,7 dias).
        o.inter_arrival_ms = (int32_t)(rx_ms - s.last_rx_ms);
    }

    s.last_fcnt = fcnt;
    s.last_rx_ms = rx_ms;
    o.session_n = s.session_n;
    return o;
}
