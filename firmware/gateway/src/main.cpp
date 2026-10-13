// Gateway — Marcos 5 + 7: RX por interrupção, quadro v2 autenticado,
// anti-replay, log JSON e uplink HTTP.
//
// Duas responsabilidades, dois núcleos:
//
//   núcleo 1 — este arquivo, o loop() do Arduino: o RÁDIO. Recebe, mede
//              RSSI/SNR, volta a escutar, valida o quadro, registra a linha
//              JSON na serial e deposita o registro numa fila. Nunca espera a
//              rede.
//   núcleo 0 — net/uplink.cpp: Wi-Fi, NTP, POST em lote, backlog com backfill.
//
// Ordem de validação de cada quadro (a mesma do LoRaWAN — FCnt, depois MIC):
//
//     replay_check  ->  frame_decode (autentica + decifra)  ->  replay_commit
//
// A janela anti-replay só avança DEPOIS de a tag conferir: um quadro forjado
// com fcnt alto nunca trava o nó legítimo. Há teste para isso (test_frame).
//
// A serial continua sendo o registro de verdade: a linha JSON sai SEMPRE, com
// ou sem backend, sob mutex (log/serial_log.cpp) para que o diagnóstico do
// uplink nunca corte uma linha de dado ao meio.
//
// CONVENÇÃO DO LOG: '{' = dado (12 campos da seção 3.2.2), '#' = todo o resto.
//
// Limitação declarada: a janela anti-replay vive em RAM. Um reinício do
// GATEWAY a zera, abrindo uma janela de replay até o primeiro quadro válido
// chegar. O LoRaWAN persiste o FCnt no network server; aqui fica como
// trabalho futuro (NVS no gateway com a mesma técnica de fcnt_store.h).
//
// TODO(cripto): o backend Ascon entra por -D HAVE_ASCON em aead.h.

#include <Arduino.h>
#include <string.h>

#include "board_config.h"
#include "protocol.h"
#include "radio_init.h"
#include "frame.h"
#include "replay.h"

#include "rx_record.h"
#include "dev_tracker.h"
#include "serialize.h"

#include "log/serial_log.h"
#include "net/uplink.h"

static SX1262 radio = new Module(PIN_LORA_NSS, PIN_LORA_DIO1,
                                 PIN_LORA_RST, PIN_LORA_BUSY, lora_spi());

static bool radio_ready = false;

// Marcada por ISR: só pode ser tocada com volatile.
static volatile bool rx_flag = false;

static dev_tracker_t  tracker;
static replay_state_t replay[256];   // uma janela por dev_id
static uint32_t       rx_count = 0;
static uint32_t       rejected_replay = 0;
static uint32_t       rejected_auth = 0;
static uint32_t       rejected_crc = 0;
static uint32_t       next_heartbeat_ms = 0;
static char           gateway_id[16];

static constexpr uint32_t HEARTBEAT_MS = 30000;

// Roda em contexto de interrupção: nada de Serial, nada de alocação, nada de
// chamada ao RadioLib aqui. Só levanta a flag e sai.
static IRAM_ATTR void on_packet_received() {
    rx_flag = true;
}

static void handle_packet() {
    const uint32_t rx_ts = millis();

    const size_t len = radio.getPacketLength();
    uint8_t wire[64];
    const size_t to_read = (len < sizeof(wire)) ? len : sizeof(wire);

    // readData precisa ser chamado mesmo em erro, para limpar o IRQ do rádio.
    const int16_t state = radio.readData(wire, to_read);

    // Métricas de recepção lidas antes de voltar para escuta.
    const float rssi = radio.getRSSI();
    const float snr  = radio.getSNR();

    radio.startReceive();

    if (state == RADIOLIB_ERR_CRC_MISMATCH) {
        // O CRC do LoRa reprovou: ruído, não adversário. Não vira linha de
        // dado, mas o evento é informação de qualidade de enlace.
        rejected_crc++;
        serial_log_diag("crc invalido, rssi=%.1f snr=%.2f", rssi, snr);
        return;
    }
    if (state != RADIOLIB_ERR_NONE) {
        serial_log_diag("erro de recepcao, codigo %d", state);
        return;
    }
    if (len != FRAME_WIRE_LEN) {
        serial_log_diag("quadro de %u bytes descartado (esperado %u)",
                        (unsigned)len, (unsigned)FRAME_WIRE_LEN);
        return;
    }

    // Cabeçalho em claro: lido SEM confiar nele — serve só para decidir se
    // vale a pena decifrar.
    uint8_t  version, dev_id;
    uint32_t fcnt;
    frame_peek_header(wire, len, version, dev_id, fcnt);

    // 1) Anti-replay, antes de gastar a decifragem. A janela NÃO avança aqui.
    if (!replay_check(replay[dev_id], fcnt)) {
        rejected_replay++;
        serial_log_diag("REPLAY rejeitado dev=%u fcnt=%lu (ultimo aceito %lu) rssi=%.1f",
                        (unsigned)dev_id, (unsigned long)fcnt,
                        (unsigned long)replay[dev_id].last_fcnt, rssi);
        return;
    }

    // 2) Autenticação + decifragem. Tag errada = cabeçalho ou dados
    //    adulterados, forja, ou chave diferente.
    node_payload_t p;
    const frame_result_t fr = frame_decode(wire, len, NETWORK_KEY, p);
    if (fr == FRAME_BAD_VERSION) {
        serial_log_diag("payload versao %u desconhecida (esperado %u)",
                        (unsigned)version, (unsigned)PAYLOAD_VERSION);
        return;
    }
    if (fr != FRAME_OK) {
        rejected_auth++;
        serial_log_diag("AUTENTICACAO falhou dev=%u fcnt=%lu rssi=%.1f snr=%.2f",
                        (unsigned)dev_id, (unsigned long)fcnt, rssi, snr);
        return;
    }

    // 3) Só agora a janela avança: o quadro provou ser do nó legítimo.
    replay_commit(replay[dev_id], fcnt);

    // Intervalo e sessão por dev_id. Com o fcnt persistido no nó e a janela
    // anti-replay, uma regressão autenticada não deveria mais acontecer; se
    // acontecer (reprovisionamento manual), vira sessão nova com intervalo nulo.
    const dev_observation_t o = dev_tracker_observe(tracker, p.dev_id, p.fcnt, rx_ts);
    if (o.new_session) {
        serial_log_diag("sessao nova dev=%u s=%u (fcnt=%lu)",
                        (unsigned)p.dev_id, (unsigned)o.session_n, (unsigned long)p.fcnt);
    }

    rx_record_t r;
    r.dev_id           = p.dev_id;
    r.fcnt             = p.fcnt;
    r.rssi             = rssi;
    r.snr              = snr;
    r.rx_ts_ms         = rx_ts;
    r.inter_arrival_ms = o.inter_arrival_ms;
    r.temp_c_x100      = p.temp_c_x100;
    r.lux              = p.lux;
    r.session_n        = o.session_n;

    // 1) Serial: o registro de verdade. Sai antes e independentemente da rede.
    char line[256];
    if (serialize_serial_line(r, line, sizeof(line)) > 0) {
        serial_log_line(line);
    } else {
        serial_log_diag("linha JSON nao coube no buffer (fcnt=%lu)", (unsigned long)p.fcnt);
    }

    // 2) Fila para o uplink. Espera zero: se estiver cheia, o quadro fica só
    //    na serial e o fato é contado — o rádio nunca espera a rede.
    if (!uplink_enqueue(r)) {
        serial_log_diag("fila de uplink cheia: fcnt=%lu so na serial", (unsigned long)p.fcnt);
    }

    rx_count++;

    // Pulso curto, já com o rádio de volta em escuta.
    digitalWrite(PIN_LED_WHITE, HIGH);
    delay(20);
    digitalWrite(PIN_LED_WHITE, LOW);
}

void setup() {
    serial_log_begin(115200);

    pinMode(PIN_LED_WHITE, OUTPUT);
    digitalWrite(PIN_LED_WHITE, LOW);

    const uint32_t deadline = millis() + 2000;
    while (!Serial && millis() < deadline) {
        delay(10);
    }

    snprintf(gateway_id, sizeof(gateway_id), "%012llX", ESP.getEfuseMac());

    serial_log_diag("=== TCC LoRa — role: GATEWAY (marcos 5+7) ===");
    serial_log_diag("gateway_id: %s | quadro v%u (%u B) | aead: %s",
                    gateway_id, (unsigned)PAYLOAD_VERSION, (unsigned)FRAME_WIRE_LEN,
                    AEAD_BACKEND_NAME);

    dev_tracker_init(tracker);
    for (size_t i = 0; i < 256; i++) replay_reset(replay[i]);

    const int16_t state = radio_setup(radio);
    radio_ready = (state == RADIOLIB_ERR_NONE);
    if (!radio_ready) {
        serial_log_diag("radio FALHOU: codigo %d -> %s", state, radio_error_hint(state));
        return;
    }
    serial_log_diag("radio OK: %.1f MHz SF%u BW%.0f CR4/%u sync0x%02X",
                    RADIO_FREQ_MHZ, (unsigned)RADIO_SF, RADIO_BW_KHZ,
                    (unsigned)RADIO_CR, (unsigned)RADIO_SYNC_WORD);

    radio.setPacketReceivedAction(on_packet_received);

    const int16_t rx_state = radio.startReceive();
    if (rx_state != RADIOLIB_ERR_NONE) {
        serial_log_diag("startReceive falhou: codigo %d", rx_state);
        radio_ready = false;
        return;
    }
    serial_log_diag("escutando");

    // Só depois do rádio: sem recepção não há o que enviar.
    uplink_begin(gateway_id);

    next_heartbeat_ms = millis() + HEARTBEAT_MS;
}

void loop() {
    if (!radio_ready) {
        for (uint8_t i = 0; i < 3; i++) {
            digitalWrite(PIN_LED_WHITE, HIGH);
            delay(60);
            digitalWrite(PIN_LED_WHITE, LOW);
            delay(60);
        }
        delay(1500);
        return;
    }

    if (rx_flag) {
        rx_flag = false;
        handle_packet();
    }

    // Heartbeat esparso: prova que o gateway está vivo quando não chega nada —
    // silêncio por falta de quadro e silêncio por travamento são sintomas
    // diferentes. Expõe também segurança e uplink.
    if ((int32_t)(millis() - next_heartbeat_ms) >= 0) {
        next_heartbeat_ms += HEARTBEAT_MS;
        // Os mesmos contadores vão para a API (POST /heartbeat, no núcleo 0).
        uplink_note_link(rx_count, rejected_replay, rejected_auth, rejected_crc);
        const uplink_stats_t u = uplink_stats();
        serial_log_diag("vivo, uptime %lu s, rx %lu, replay %lu, auth %lu, crc %lu | uplink: fila %lu "
                        "entregues %lu backlog %lu falhas %lu descartados %lu/%lu | wifi %s ntp %s",
                        (unsigned long)(millis() / 1000), (unsigned long)rx_count,
                        (unsigned long)rejected_replay, (unsigned long)rejected_auth,
                        (unsigned long)rejected_crc,
                        (unsigned long)u.enqueued, (unsigned long)u.delivered,
                        (unsigned long)u.backlog, (unsigned long)u.post_failures,
                        (unsigned long)u.dropped_queue, (unsigned long)u.dropped_backlog,
                        u.wifi_up ? "ok" : "off", u.ntp_synced ? "ok" : "--");
    }

    delay(2);
}
