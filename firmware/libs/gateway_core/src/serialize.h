#pragma once
//
// Serializacao JSON do rx_record_t — a UNICA definicao do schema do log.
//
//   serialize_serial_line : os 12 campos do contrato (secao 3.2.2), nesta ordem,
//                           nada mais. E a linha que vai para a serial.
//   serialize_http_object : a MESMA linha + metadados de ingestao (ADR-008).
//                           Reusa a primeira, entao o objeto HTTP e por
//                           construcao um superconjunto da linha da serial.
//
// Nunca remover nem renomear campo: e o que mantem a comparabilidade com o
// dataset Tour Perret. Acrescentar campo e permitido — no objeto HTTP.
//
// Puro (snprintf em buffer do chamador). Testado byte a byte em tests/test_gateway.

#include <Arduino.h>
#include <stdio.h>

#include "protocol.h"
#include "rx_record.h"

// Devolve o tamanho escrito, ou -1 se nao coube em `n`.
inline int serialize_serial_line(const rx_record_t &r, char *out, size_t n) {
    int w = snprintf(out, n,
                     "{\"dev_id\":%u,\"fcnt\":%lu,\"rssi\":%.1f,\"snr\":%.2f,"
                     "\"freq_mhz\":%.1f,\"sf\":%u,\"bw_khz\":%.1f,\"cr\":%u,"
                     "\"rx_ts_ms\":%lu,\"inter_arrival_ms\":",
                     (unsigned)r.dev_id, (unsigned long)r.fcnt, r.rssi, r.snr,
                     RADIO_FREQ_MHZ, (unsigned)RADIO_SF, RADIO_BW_KHZ, (unsigned)RADIO_CR,
                     (unsigned long)r.rx_ts_ms);
    if (w < 0 || (size_t)w >= n) return -1;

    // null no primeiro quadro da sessao (ADR-007). Nunca 0 inventado.
    int w2 = (r.inter_arrival_ms < 0)
                 ? snprintf(out + w, n - w, "null")
                 : snprintf(out + w, n - w, "%ld", (long)r.inter_arrival_ms);
    if (w2 < 0 || (size_t)(w + w2) >= n) return -1;
    w += w2;

    w2 = snprintf(out + w, n - w, ",\"temp_c\":%.2f,\"lux\":%u}",
                  r.temp_c_x100 / 100.0f, (unsigned)r.lux);
    if (w2 < 0 || (size_t)(w + w2) >= n) return -1;
    return w + w2;
}

// gateway_id, session_id, source e rx_ts_utc sao ASCII gerados por nos — nao
// precisam de escape JSON.
inline int serialize_http_object(const rx_record_t &r, const char *gateway_id,
                                 const char *session_id, const char *source,
                                 const char *rx_ts_utc, char *out, size_t n) {
    int w = serialize_serial_line(r, out, n);
    if (w < 0) return -1;
    w -= 1;  // sobrescreve o '}' final e continua o mesmo objeto
    int w2 = snprintf(out + w, n - w,
                      ",\"gateway_id\":\"%s\",\"session_id\":\"%s\","
                      "\"source\":\"%s\",\"rx_ts_utc\":\"%s\"}",
                      gateway_id, session_id, source, rx_ts_utc);
    if (w2 < 0 || (size_t)(w + w2) >= n) return -1;
    return w + w2;
}

// Objeto HTTP com as medidas de tempo: superconjunto do serialize_http_object.
// Os campos novos vem DEPOIS de todos os outros, e nenhum existente muda.
//   delivery_ms          idade do registro quando o POST foi montado, pelo
//                        relogio monotonico do gateway (fila + backlog). Sempre.
//   aead_cycles, aead_us so quando t->aead_cycles != 0; aead_us = ciclos / cpu_mhz.
//   sec_call_us          so quando t->sec_call_us != 0.
// t pode ser NULL (caminho que nao mede).
inline int serialize_http_object_timed(const rx_record_t &r, const char *gateway_id,
                                       const char *session_id, const char *source,
                                       const char *rx_ts_utc, uint32_t delivery_ms,
                                       const rx_timing_t *t, uint32_t cpu_mhz,
                                       char *out, size_t n) {
    int w = serialize_http_object(r, gateway_id, session_id, source, rx_ts_utc, out, n);
    if (w < 0) return -1;
    w -= 1;  // sobrescreve o '}' final e continua o mesmo objeto

    int w2 = snprintf(out + w, n - w, ",\"delivery_ms\":%lu", (unsigned long)delivery_ms);
    if (w2 < 0 || (size_t)(w + w2) >= n) return -1;
    w += w2;

    if (t != NULL && t->aead_cycles != 0 && cpu_mhz != 0) {
        w2 = snprintf(out + w, n - w, ",\"aead_cycles\":%lu,\"aead_us\":%.1f",
                      (unsigned long)t->aead_cycles,
                      (float)t->aead_cycles / (float)cpu_mhz);
        if (w2 < 0 || (size_t)(w + w2) >= n) return -1;
        w += w2;
    }
    if (t != NULL && t->sec_call_us != 0) {
        w2 = snprintf(out + w, n - w, ",\"sec_call_us\":%lu", (unsigned long)t->sec_call_us);
        if (w2 < 0 || (size_t)(w + w2) >= n) return -1;
        w += w2;
    }

    if ((size_t)(w + 1) >= n) return -1;
    out[w++] = '}';
    out[w] = '\0';
    return w;
}

// session_id: token de boot do gateway + numero da sessao do dev. O token
// (esp_random no boot) garante unicidade entre reinicios do GATEWAY sem
// depender de NTP nem de NVS. Cabe nos 64 chars que o backend aceita.
inline int format_session_id(uint32_t boot_token, uint16_t session_n, char *out, size_t n) {
    const int w = snprintf(out, n, "b%08lX-s%u", (unsigned long)boot_token, (unsigned)session_n);
    return (w > 0 && (size_t)w < n) ? w : -1;
}

// Quadro entregue depois de `threshold_ms` da recepcao foi retido por queda de
// rede: marca-se `backfill`, para o dataset distinguir perda de RF de perda de
// backend (ADR-008). O limiar deve ser alguns periodos de TX.
inline const char *source_for_age(uint32_t age_ms, uint32_t threshold_ms) {
    return (age_ms >= threshold_ms) ? "backfill" : "live";
}
