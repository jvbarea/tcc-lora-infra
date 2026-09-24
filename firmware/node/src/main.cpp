// Nó sensor — Marcos 3 + 7: TX periódico do quadro v2 autenticado.
//
// A cada TX_PERIOD_MS: monta o node_payload_t (10 B lógicos), codifica no
// quadro v2 (26 B: cabeçalho em claro autenticado + app cifrada + tag, com
// nonce derivado de dev_id+fcnt — frame.h / ADR-012) e transmite.
//
// O fcnt é PERSISTIDO na NVS (fcnt_store.h) e sobrevive a reinícios. É a
// invariante do nonce: (chave, dev_id, fcnt) nunca se repete. Um nó que
// reiniciasse em fcnt=0 sob a mesma chave estaria reusando nonce — e teria
// todos os quadros rejeitados pela janela anti-replay do gateway.
//
// Semântica do fcnt: é consumido ANTES de transmitir, e não volta atrás se o
// TX falhar. O nonce já foi usado na cifragem; reusá-lo "porque não foi ao ar"
// seria reuso de nonce. Uma falha de TX aparece no gateway como buraco de fcnt
// (perda), que é a leitura honesta. Isto muda a regra do Marco 3, que
// incrementava só em sucesso — aquela regra era correta sem criptografia e
// deixa de ser com ela.
//
// O CRC do LoRa continua ligado (ruído), e a tag AEAD cobre adversário.
//
// TODO(marco 4): trocar as senoides por sensores reais (temp_c e lux).
// TODO(cripto):  o backend Ascon entra por -D HAVE_ASCON em aead.h.

#include <Arduino.h>
#include <math.h>
#include "board_config.h"
#include "protocol.h"
#include "radio_init.h"
#include "frame.h"
#include "fcnt_store.h"

static SX1262 radio = new Module(PIN_LORA_NSS, PIN_LORA_DIO1,
                                 PIN_LORA_RST, PIN_LORA_BUSY, lora_spi());

static bool      radio_ready = false;
static FcntStore fcnt_store;
static uint32_t  next_tx_ms = 0;

static void led_pulse(uint16_t ms) {
    digitalWrite(PIN_LED_WHITE, HIGH);
    delay(ms);
    digitalWrite(PIN_LED_WHITE, LOW);
}

// Senoides determinísticas, em quadratura, com período de 1 minuto. Valores
// previsíveis são proposital: se o que chegar no gateway não seguir a curva, o
// problema é corrupção de payload, não sensor ruim. Vira leitura real no Marco 4.
static void fill_fake_sensors(node_payload_t &p) {
    const float phase = (millis() % 60000UL) / 60000.0f * TWO_PI;
    p.temp_c_x100 = (int16_t)(2500.0f + 500.0f * sinf(phase));           // 20–30 °C
    p.lux         = (uint16_t)(500.0f + 450.0f * sinf(phase + HALF_PI));  // 50–950 lux
}

void setup() {
    Serial.begin(115200);

    pinMode(PIN_LED_WHITE, OUTPUT);
    digitalWrite(PIN_LED_WHITE, LOW);

    const uint32_t deadline = millis() + 2000;
    while (!Serial && millis() < deadline) {
        delay(10);
    }

    Serial.println();
    Serial.println(F("=== TCC LoRa — role: NODE (marcos 3+7) ==="));
    Serial.printf("efuse MAC:  %012llX\n", ESP.getEfuseMac());
    Serial.printf("dev_id:     %u\n", (unsigned)NODE_DEV_ID);
    Serial.printf("periodo:    %lu ms\n", (unsigned long)TX_PERIOD_MS);
    Serial.printf("quadro:     v%u, %u bytes no ar, aead %s\n",
                  (unsigned)PAYLOAD_VERSION, (unsigned)FRAME_WIRE_LEN, AEAD_BACKEND_NAME);

    // Persistência do fcnt: recomeça acima de tudo que já foi usado.
    const uint32_t first = fcnt_store.begin();
    Serial.printf("fcnt:       recomeca em %lu (teto gravado %lu, intervalo %lu)\n",
                  (unsigned long)first, (unsigned long)fcnt_store.ceiling(),
                  (unsigned long)FCNT_STORE_INTERVAL);

    const int16_t state = radio_setup(radio);
    radio_ready = (state == RADIOLIB_ERR_NONE);
    radio_report(state);

    if (radio_ready) {
        // Tempo no ar do quadro REAL (26 B). Limita a cadência máxima e entra
        // na discussão de duty cycle e de energia por transmissão.
        const uint32_t toa_us = radio.getTimeOnAir(FRAME_WIRE_LEN);
        Serial.printf("time-on-air teorico: %.1f ms para %u bytes\n",
                      toa_us / 1000.0f, (unsigned)FRAME_WIRE_LEN);
    }

    next_tx_ms = millis() + TX_PERIOD_MS;
}

void loop() {
    if (!radio_ready) {
        // Rádio falhado: pisca 3x rápido, diagnosticável de longe sem serial.
        for (uint8_t i = 0; i < 3; i++) {
            led_pulse(60);
            delay(60);
        }
        delay(1500);
        return;
    }

    // Agendamento em tempo ABSOLUTO (ADR-006): o período não acumula o tempo
    // gasto cifrando, transmitindo, imprimindo e piscando. inter_arrival_ms é
    // variável dos modelos; jitter daqui entraria no dataset como rede.
    // A comparação com sinal trata o wraparound do millis() (~49,7 dias).
    if ((int32_t)(millis() - next_tx_ms) < 0) {
        delay(2);
        return;
    }
    next_tx_ms += TX_PERIOD_MS;

    node_payload_t p = {};
    p.version = PAYLOAD_VERSION;
    p.dev_id  = NODE_DEV_ID;
    p.fcnt    = fcnt_store.next();   // consumido aqui, antes de qualquer coisa
    fill_fake_sensors(p);

    uint8_t wire[FRAME_WIRE_LEN];
    if (frame_encode(p, NETWORK_KEY, wire) != 0) {
        // Não deveria acontecer com chave e tamanhos fixos. Se acontecer, o
        // fcnt já foi consumido — e é assim que tem de ser.
        Serial.printf("[node] encode FALHOU fcnt=%lu\n", (unsigned long)p.fcnt);
        return;
    }

    // transmit() bloqueante espera o DIO1 sinalizar "TX concluido" — não é uma
    // espera por tempo fixo. DIO1 no pino errado daria RADIOLIB_ERR_TX_TIMEOUT.
    const uint32_t t0 = millis();
    const int16_t state = radio.transmit(wire, sizeof(wire));
    const uint32_t elapsed = millis() - t0;

    if (state == RADIOLIB_ERR_NONE) {
        Serial.printf("[node] tx fcnt=%lu temp=%.2f lux=%u em %lu ms\n",
                      (unsigned long)p.fcnt, p.temp_c_x100 / 100.0f,
                      (unsigned)p.lux, (unsigned long)elapsed);
        led_pulse(30);
    } else {
        Serial.printf("[node] tx FALHOU fcnt=%lu codigo %d\n",
                      (unsigned long)p.fcnt, state);
        Serial.printf("  -> %s\n", radio_error_hint(state));
    }
}
