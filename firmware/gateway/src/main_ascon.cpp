// Gateway, caminho Ascon (env gateway_ascon): quadro v3 com a biblioteca
// AsconSecure da frente de criptografia. ADR-013.
//
// O caminho AES-GCM (main.cpp, env gateway) fica intocado, como linha de base
// de comparação. Este arquivo repete a estrutura dele (dois núcleos, fila,
// log JSON, heartbeat) e troca só a camada de segurança:
//
//   AES  (v2): replay_check -> frame_decode -> replay_commit   (janela em RAM)
//   Ascon(v3): asconSecureUnwrap                               (tag, depois
//              replay, e o último contador aceito gravado na NVS)
//
// Na biblioteca, a tag é conferida ANTES do replay: um quadro forjado com
// contador alto não trava o nó legítimo. E como o contador aceito vai para a
// NVS, a proteção sobrevive a um reinício do gateway, o que a janela em RAM do
// caminho AES não faz. Custo: uma gravação na flash por quadro aceito (~ms),
// depois de o rádio já ter voltado a escutar e de o instante de recepção já ter
// sido registrado.
//
// Chave e prefixo do nó: node_keys.h, fora do git (o repositório é público).
// O bloco vem do firmware/provision, gravado UMA vez no nó.
//
// CONVENÇÃO DO LOG: '{' = dado (12 campos da seção 3.2.2), '#' = todo o resto.
// O log da biblioteca passa por DiagPrint, que prefixa '#' e usa o mutex.

#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include <esp_timer.h>
#include <AsconSecure.h>

#include "board_config.h"
#include "protocol.h"
#include "radio_init.h"
#include "ascon_link.h"

#include "rx_record.h"
#include "dev_tracker.h"
#include "serialize.h"

#include "log/serial_log.h"
#include "log/diag_print.h"
#include "net/uplink.h"

// Chaves dos nós fora do git. Sem o arquivo real, o build segue com o
// .example e o gateway avisa no boot: nenhum quadro vai autenticar.
#if __has_include("node_keys.h")
#include "node_keys.h"
#else
#warning "node_keys.h ausente: usando node_keys.h.example - nenhum quadro vai autenticar"
#include "node_keys.h.example"
#endif

static_assert(NO_SENSOR == NODE_DEV_ID,
              "NO_SENSOR do bloco do provisionamento precisa ser o NODE_DEV_ID do protocol.h");

// LED de atividade: uma piscada por quadro. DESLIGADO por padrão (coletas
// longas, à noite, e menos consumo). Para depurar na bancada, compilar com
// -D LED_ACTIVITY=1. Os padrões de FALHA continuam piscando: são o único
// diagnóstico de uma placa sem serial.
#ifndef LED_ACTIVITY
#define LED_ACTIVITY 0
#endif

static SX1262 radio = new Module(PIN_LORA_NSS, PIN_LORA_DIO1,
                                 PIN_LORA_RST, PIN_LORA_BUSY, lora_spi());

static bool      radio_ready = false;
static DiagPrint ascon_log;

// Medida de tempo da biblioteca. Com ASCON_SECURE_TIMING ela publica, a cada
// decifragem aceita, os ciclos da operação do Ascon e os da chamada inteira,
// mas só no log. O hook lê os dois números da linha; se o formato mudar ou a
// instrumentação for desligada, eles ficam em 0 e o campo não é enviado.
static uint32_t lib_op_cycles = 0;    // só o ascon128a_aead_decrypt
static uint32_t lib_call_cycles = 0;  // o asconSecureUnwrap inteiro, com a NVS

static void on_ascon_log_line(const char *line) {
    unsigned      bytes = 0;
    unsigned long op = 0, call = 0;
    if (sscanf(line, "asconSecure: decifra %u B: %lu ciclos (%*f us) | chamada inteira: %lu ciclos",
               &bytes, &op, &call) == 3) {
        lib_op_cycles   = (uint32_t)op;
        lib_call_cycles = (uint32_t)call;
    }
}

// Marcada por ISR: só pode ser tocada com volatile.
static volatile bool rx_flag = false;

static dev_tracker_t tracker;
static uint32_t      rx_count = 0;
static uint32_t      rejected_replay = 0;
static uint32_t      rejected_auth = 0;
static uint32_t      rejected_crc = 0;
static uint32_t      next_heartbeat_ms = 0;
static char          gateway_id[16];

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
        // O CRC do LoRa reprovou: ruído, não adversário.
        rejected_crc++;
        serial_log_diag("crc invalido, rssi=%.1f snr=%.2f", rssi, snr);
        return;
    }
    if (state != RADIOLIB_ERR_NONE) {
        serial_log_diag("erro de recepcao, codigo %d", state);
        return;
    }
    if (len != FRAME_ASCON_WIRE_LEN) {
        serial_log_diag("quadro de %u bytes descartado (esperado %u)",
                        (unsigned)len, (unsigned)FRAME_ASCON_WIRE_LEN);
        return;
    }
    if (wire[0] != FRAME_ASCON_VERSION) {
        serial_log_diag("quadro versao %u descartado (esperado %u: no e gateway em caminhos diferentes?)",
                        (unsigned)wire[0], (unsigned)FRAME_ASCON_VERSION);
        return;
    }

    // Em claro e ainda NÃO autenticados: escolhem a chave e vão para o
    // diagnóstico. Só valem depois do Unwrap.
    const uint8_t  dev_id = wire[1];
    const uint32_t fcnt   = ascon_frame_fcnt(wire);

    // A linha de tempo da biblioteca fica retida até o fim da chamada: a
    // serial não entra no cronômetro.
    lib_op_cycles = 0;
    lib_call_cycles = 0;
    ascon_log.hold();
    const int64_t t0_us = esp_timer_get_time();

    ascon_app_t app;
    const AsconSecureStatus st = ascon_frame_open(wire, app);

    const uint32_t call_us = (uint32_t)(esp_timer_get_time() - t0_us);
    ascon_log.release();
    if (st == ASCON_SECURE_ERR_REPLAY) {
        rejected_replay++;
        serial_log_diag("REPLAY rejeitado dev=%u fcnt=%lu rssi=%.1f",
                        (unsigned)dev_id, (unsigned long)fcnt, rssi);
        return;
    }
    if (st != ASCON_SECURE_OK) {
        // Tag inválida ou nó não registrado: o quadro não provou vir de um nó
        // conhecido. Os outros erros (NVS, buffer) aparecem só no diagnóstico.
        if (st == ASCON_SECURE_ERR_AUTH || st == ASCON_SECURE_ERR_PEER) {
            rejected_auth++;
        }
        serial_log_diag("REJEITADO dev=%u fcnt=%lu rssi=%.1f snr=%.2f: %s",
                        (unsigned)dev_id, (unsigned long)fcnt, rssi, snr,
                        asconSecureStatusText(st));
        return;
    }

    // Daqui em diante, igual ao main.cpp: sessão, linha JSON, fila.
    const dev_observation_t o = dev_tracker_observe(tracker, dev_id, fcnt, rx_ts);
    if (o.new_session) {
        serial_log_diag("sessao nova dev=%u s=%u (fcnt=%lu)",
                        (unsigned)dev_id, (unsigned)o.session_n, (unsigned long)fcnt);
    }

    rx_record_t r;
    r.dev_id           = dev_id;
    r.fcnt             = fcnt;
    r.rssi             = rssi;
    r.snr              = snr;
    r.rx_ts_ms         = rx_ts;
    r.inter_arrival_ms = o.inter_arrival_ms;
    r.temp_c_x100      = app.temp_c_x100;
    r.lux              = app.lux;
    r.session_n        = o.session_n;

    // 1) Serial: o registro de verdade. Sai antes e independentemente da rede.
    char line[256];
    if (serialize_serial_line(r, line, sizeof(line)) > 0) {
        serial_log_line(line);
    } else {
        serial_log_diag("linha JSON nao coube no buffer (fcnt=%lu)", (unsigned long)fcnt);
    }

    // Medidas de tempo deste quadro, que seguem no POST ao lado do registro. A
    // operação do Ascon vem da biblioteca; a chamada inteira também, quando ela
    // mede, e do nosso cronômetro quando não mede (aí não houve log a formatar).
    rx_timing_t tm = {};
    tm.aead_cycles = lib_op_cycles;
    tm.sec_call_us = (lib_call_cycles != 0)
                         ? (uint32_t)(lib_call_cycles / getCpuFrequencyMhz())
                         : call_us;

    // 2) Fila para o uplink, com espera zero: o rádio nunca espera a rede.
    if (!uplink_enqueue_timed(r, tm)) {
        serial_log_diag("fila de uplink cheia: fcnt=%lu so na serial", (unsigned long)fcnt);
    }

    rx_count++;

    if (LED_ACTIVITY) {
        digitalWrite(PIN_LED_WHITE, HIGH);
        delay(20);
        digitalWrite(PIN_LED_WHITE, LOW);
    }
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

    serial_log_diag("=== TCC LoRa — role: GATEWAY (Ascon, AsconSecure) ===");
    serial_log_diag("gateway_id: %s | quadro v%u (%u B) | aead: ascon128a (AsconSecure)",
                    gateway_id, (unsigned)FRAME_ASCON_VERSION, (unsigned)FRAME_ASCON_WIRE_LEN);

    // A biblioteca registra falhas de configuração (e, com ASCON_SECURE_TIMING,
    // os ciclos de cada decifragem) neste Print, que vira linhas '#'.
    ascon_log.on_line(on_ascon_log_line);
    asconSecureLogTo(ascon_log);
    if (asconSecureReceiverBegin() == ASCON_SECURE_OK &&
        asconSecureAddPeer(NO_SENSOR, chaveNo, prefixoNo) == ASCON_SECURE_OK) {
        serial_log_diag("no %u registrado (chave do provisionamento)", (unsigned)NO_SENSOR);
    }
#ifdef NODE_KEYS_EXAMPLE
    serial_log_diag("AVISO: NODE_KEYS_EXAMPLE definido. Se node_keys.h nao existe, as chaves sao");
    serial_log_diag("       as de EXEMPLO e nenhum quadro autentica; se existe, apague essa linha dele.");
    serial_log_diag("       grave firmware/provision no no e cole o bloco em src/node_keys.h");
#endif

    dev_tracker_init(tracker);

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

    // Heartbeat esparso, igual ao main.cpp: os mesmos contadores vão para a API.
    if ((int32_t)(millis() - next_heartbeat_ms) >= 0) {
        next_heartbeat_ms += HEARTBEAT_MS;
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
