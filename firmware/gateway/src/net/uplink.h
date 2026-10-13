#pragma once
//
// Uplink para o backend: Wi-Fi, NTP, fila entre nucleos, POST em lote, backlog.
//
// Roda numa tarefa propria FIXADA NO NUCLEO 0. A recepcao LoRa vive no loop()
// do Arduino, no nucleo 1. Entre os dois, uma fila FreeRTOS: o loop deposita o
// registro e volta imediatamente para o radio — NUNCA espera a rede. Se o POST
// travar 5 s, o quadro seguinte continua sendo recebido e logado na serial.
//
// Quedas de Wi-Fi ou do backend nao perdem dado em silencio: os registros ficam
// num backlog e sao entregues depois marcados como `backfill` (ADR-008). Se o
// backlog encher, o mais antigo e descartado do CAMINHO HTTP — e ja esta na
// serial, que e o registro de verdade. Tudo isso e contado e reportado no
// heartbeat.

#include <Arduino.h>
#include "rx_record.h"

typedef struct {
    uint32_t enqueued;         // registros aceitos pelo loop
    uint32_t delivered;        // confirmados pelo backend (HTTP 200)
    uint32_t dropped_queue;    // fila cheia: o loop nao conseguiu depositar
    uint32_t dropped_backlog;  // backlog cheio: mais antigo descartado
    uint32_t post_failures;    // tentativas de POST sem 200
    uint32_t backlog;          // registros aguardando entrega agora
    bool     wifi_up;
    bool     ntp_synced;
} uplink_stats_t;

void           uplink_begin(const char *gateway_id);   // cria fila e tarefa
bool           uplink_enqueue(const rx_record_t &r);   // do loop; nunca bloqueia
// Igual, mas leva as medidas de tempo do quadro, que vao junto no POST.
bool           uplink_enqueue_timed(const rx_record_t &r, const rx_timing_t &t);
uplink_stats_t uplink_stats(void);

// Contadores do lado do radio (nucleo 1), chamados no tick do heartbeat. A
// tarefa de uplink os envia em POST /heartbeat na proxima volta — e o que
// alimenta os paineis de seguranca e de uplink do dashboard. Nunca bloqueia.
void uplink_note_link(uint32_t rx, uint32_t rejected_replay,
                      uint32_t rejected_auth, uint32_t rejected_crc);
