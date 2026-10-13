// Nó sensor, caminho Ascon (env node_ascon): quadro v3 com a biblioteca
// AsconSecure da frente de criptografia. ADR-013.
//
// O caminho AES-GCM (main.cpp, env node) fica intocado, como linha de base de
// comparação. Este arquivo repete a estrutura dele e muda três coisas:
//
// 1. Chave e contador são da biblioteca. A placa precisa ter rodado o
//    firmware/provision UMA vez: ele gera a chave nesta placa, grava na NVS e
//    imprime o bloco que vai no gateway. O contador dela tem a semântica do
//    nosso fcnt_store: reserva de 32 na NVS, salto para o próximo múltiplo de
//    32 ao reiniciar, nunca repete.
//
// 2. O quadro é cifrado ANTES do instante agendado, logo depois da transmissão
//    anterior. O Wrap grava a reserva do contador na NVS a cada 32 mensagens, e
//    essa gravação, entre o instante agendado e o TX, atrasava em ~4 ms o quadro
//    múltiplo de 32 (achado de 24/09, docs/plano-railway.md, pré-requisito 2).
//    Com o quadro pronto, no instante agendado só o rádio trabalha: nem a NVS
//    nem o custo da cifra entram no inter_arrival_ms, que é variável dos
//    modelos. Custo: a leitura do sensor vai ao ar com 5 s de idade, irrelevante
//    para temperatura e luz.
//
// 3. Semântica do fcnt mantida: consumido ao cifrar, nunca reaproveitado. Se o
//    TX falhar ou a placa reiniciar entre cifrar e transmitir, o gateway vê um
//    buraco, que é a leitura honesta.
//
// TODO(marco 4): trocar as senoides por sensores reais (temp_c e lux).

#include <Arduino.h>
#include <math.h>
#include <AsconSecure.h>

#include "board_config.h"
#include "protocol.h"
#include "radio_init.h"
#include "ascon_link.h"

// LED de atividade: uma piscada por quadro. DESLIGADO por padrão (coletas
// longas, à noite, e menos consumo). Para depurar na bancada, compilar com
// -D LED_ACTIVITY=1. Os padrões de FALHA continuam piscando: são o único
// diagnóstico de uma placa sem serial.
#ifndef LED_ACTIVITY
#define LED_ACTIVITY 0
#endif

static SX1262 radio = new Module(PIN_LORA_NSS, PIN_LORA_DIO1,
                                 PIN_LORA_RST, PIN_LORA_BUSY, lora_spi());

static bool              radio_ready = false;
static AsconSecureStatus ascon_status = ASCON_SECURE_ERR_NOT_READY;
static uint32_t          next_tx_ms = 0;

// Próximo quadro, já cifrado e pronto para o rádio.
static uint8_t     wire[FRAME_ASCON_WIRE_LEN];
static bool        wire_ready = false;
static uint32_t    wire_fcnt = 0;
static ascon_app_t wire_app;

static void led_pulse(uint16_t ms) {
    digitalWrite(PIN_LED_WHITE, HIGH);
    delay(ms);
    digitalWrite(PIN_LED_WHITE, LOW);
}

// As mesmas senoides do main.cpp: se o que chegar no gateway não seguir a
// curva, o problema é corrupção de payload, não sensor.
static void fill_fake_sensors(ascon_app_t &a) {
    const float phase = (millis() % 60000UL) / 60000.0f * TWO_PI;
    a.temp_c_x100 = (int16_t)(2500.0f + 500.0f * sinf(phase));           // 20–30 °C
    a.lux         = (uint16_t)(500.0f + 450.0f * sinf(phase + HALF_PI));  // 50–950 lux
}

// Cifra o próximo quadro. Chamado no setup e logo depois de cada TX, nunca
// entre o instante agendado e a transmissão.
static void seal_next() {
    fill_fake_sensors(wire_app);
    const AsconSecureStatus st = ascon_frame_seal(NODE_DEV_ID, wire_app, wire, wire_fcnt);
    wire_ready = (st == ASCON_SECURE_OK);
    if (!wire_ready) {
        Serial.printf("[node] cifragem FALHOU: %s\n", asconSecureStatusText(st));
    }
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
    Serial.println(F("=== TCC LoRa — role: NODE (Ascon, AsconSecure) ==="));
    Serial.printf("efuse MAC:  %012llX\n", ESP.getEfuseMac());
    Serial.printf("dev_id:     %u\n", (unsigned)NODE_DEV_ID);
    Serial.printf("periodo:    %lu ms\n", (unsigned long)TX_PERIOD_MS);
    Serial.printf("quadro:     v%u, %u bytes no ar, aead ascon128a (AsconSecure)\n",
                  (unsigned)FRAME_ASCON_VERSION, (unsigned)FRAME_ASCON_WIRE_LEN);

    // A biblioteca explica sozinha qualquer falha, e com ASCON_SECURE_TIMING
    // imprime os ciclos de cada cifragem. A serial do nó não é o log de dados.
    asconSecureLogTo(Serial);
    ascon_status = asconSecureBegin();
    if (ascon_status == ASCON_SECURE_ERR_NOT_PROVISIONED) {
        Serial.println(F("[node] placa sem chave: grave firmware/provision nesta placa (uma vez)"));
        Serial.println(F("       e cole o bloco impresso em firmware/gateway/src/node_keys.h"));
    }

    const int16_t state = radio_setup(radio);
    radio_ready = (state == RADIOLIB_ERR_NONE);
    radio_report(state);

    if (radio_ready) {
        const uint32_t toa_us = radio.getTimeOnAir(FRAME_ASCON_WIRE_LEN);
        Serial.printf("time-on-air teorico: %.1f ms para %u bytes\n",
                      toa_us / 1000.0f, (unsigned)FRAME_ASCON_WIRE_LEN);
    }

    if (ascon_status == ASCON_SECURE_OK) {
        seal_next();  // o primeiro quadro já fica pronto antes do primeiro instante
        if (wire_ready) {
            Serial.printf("fcnt:       recomeca em %lu (contador da AsconSecure)\n",
                          (unsigned long)wire_fcnt);
        }
    }

    next_tx_ms = millis() + TX_PERIOD_MS;
}

void loop() {
    if (!radio_ready) {
        // Rádio falhado: pisca 3x rápido, como no main.cpp.
        for (uint8_t i = 0; i < 3; i++) {
            led_pulse(60);
            delay(60);
        }
        delay(1500);
        return;
    }
    if (ascon_status != ASCON_SECURE_OK) {
        // Sem chave carregada: 2 piscadas longas. Nada vai ao ar sem cifra.
        for (uint8_t i = 0; i < 2; i++) {
            led_pulse(500);
            delay(300);
        }
        delay(1500);
        return;
    }

    // Agendamento em tempo ABSOLUTO (ADR-006), com a comparação com sinal que
    // trata o wraparound do millis().
    if ((int32_t)(millis() - next_tx_ms) < 0) {
        delay(2);
        return;
    }
    next_tx_ms += TX_PERIOD_MS;

    if (!wire_ready) {
        // A cifragem da volta anterior falhou: tenta de novo aqui, fora do
        // caminho normal. Se falhar outra vez, este instante fica sem quadro.
        seal_next();
        if (!wire_ready) return;
    }

    const uint32_t t0 = millis();
    const int16_t state = radio.transmit(wire, FRAME_ASCON_WIRE_LEN);
    const uint32_t elapsed = millis() - t0;
    wire_ready = false;  // fcnt consumido: não volta atrás, nem se o TX falhou

    if (state == RADIOLIB_ERR_NONE) {
        Serial.printf("[node] tx fcnt=%lu temp=%.2f lux=%u em %lu ms\n",
                      (unsigned long)wire_fcnt, wire_app.temp_c_x100 / 100.0f,
                      (unsigned)wire_app.lux, (unsigned long)elapsed);
        if (LED_ACTIVITY) led_pulse(30);
    } else {
        Serial.printf("[node] tx FALHOU fcnt=%lu codigo %d\n",
                      (unsigned long)wire_fcnt, state);
        Serial.printf("  -> %s\n", radio_error_hint(state));
    }

    // O próximo quadro é cifrado agora, longe do próximo instante agendado.
    seal_next();
}
