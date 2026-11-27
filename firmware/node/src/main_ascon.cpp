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

// Teste de alcance (docs/teste-alcance.md): com -D RANGE_BURST=N o nó transmite
// N quadros a cada energização e para, com o LED aceso fixo ("pode desligar").
// Com N = 32, cada energização consome exatamente um bloco do contador da
// AsconSecure: os quadros de um ponto têm todos o mesmo fcnt / 32, religadas
// seguidas ocupam blocos seguidos, e um ponto em que nada chegou aparece no
// registro do gateway como bloco ausente. Padrão 0: transmite para sempre, que
// é o comportamento das coletas.
#ifndef RANGE_BURST
#define RANGE_BURST 0
#endif
#if RANGE_BURST > 32
#error "RANGE_BURST acima de 32 atravessa o bloco do contador e mistura dois pontos"
#endif

// Baixo consumo (env node_ascon_lp, -D LOW_POWER=1). A medição de 26/11/2026
// (docs/medicao-energia-2026-11-26.md) mostrou que 98% da energia de um ciclo
// é o nó acordado esperando o próximo envio. Com a opção ligada:
//   - o processador entra em sono leve entre um envio e o seguinte, e acorda
//     LP_GUARD_MS antes do instante agendado;
//   - o rádio dorme junto e volta ao standby nessa folga;
//   - o relógio da CPU cai para LP_CPU_MHZ.
// Sono leve, e não profundo: no profundo cada despertar é um boot, e a
// AsconSecure recomeça do próximo bloco de 32 contadores e grava a NVS a cada
// boot. Com período de 5 s isso gastaria a flash em semanas.
// O que muda para o dataset: durante o sono o tempo é contado pelo oscilador
// lento do chip, menos preciso que o cristal. O agendamento continua absoluto,
// mas o intervalo entre quadros pode variar mais do que nas coletas. Por isso
// é um ambiente separado, e seus dados não se misturam com os anteriores.
// Padrão 0: nada disto é compilado.
#ifndef LOW_POWER
#define LOW_POWER 0
#endif
#ifndef LP_CPU_MHZ
#define LP_CPU_MHZ 80   // abaixo de 80 MHz o barramento APB muda e o SPI do rádio sai da frequência
#endif
#ifndef LP_GUARD_MS
#define LP_GUARD_MS 30  // folga para acordar o rádio antes do instante agendado
#endif
#if LOW_POWER
#include <esp_sleep.h>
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

#if RANGE_BURST > 0
// Quadros que já foram ao rádio desde a energização (conta também TX falhado:
// o contador foi consumido do mesmo jeito).
static uint32_t burst_sent = 0;
#endif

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

#if LOW_POWER
static bool radio_asleep = false;

// Espera o próximo envio dormindo. Chamado só quando ainda falta tempo.
// Acorda LP_GUARD_MS antes: o resto da espera é o laço normal do loop(), no
// relógio preciso, e é nessa folga que o rádio volta do sono.
static void low_power_wait() {
    const int32_t remaining = (int32_t)(next_tx_ms - millis());
    if (remaining > (int32_t)LP_GUARD_MS) {
        if (!radio_asleep) {
            radio.sleep();  // sono "morno": a configuração do rádio é mantida
            radio_asleep = true;
        }
        Serial.flush();     // a serial não pode estar no meio de uma linha ao dormir
        esp_sleep_enable_timer_wakeup((uint64_t)(remaining - LP_GUARD_MS) * 1000ULL);
        esp_light_sleep_start();
        return;
    }
    if (radio_asleep) {
        radio.standby();
        radio_asleep = false;
    }
    delay(1);
}
#endif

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
#if RANGE_BURST > 0
    Serial.printf("alcance:    rajada de %u quadros por energizacao, depois LED fixo\n",
                  (unsigned)RANGE_BURST);
#endif
#if LOW_POWER
    setCpuFrequencyMhz(LP_CPU_MHZ);
    Serial.printf("consumo:    sono leve entre envios, CPU a %u MHz, folga de %u ms\n",
                  (unsigned)getCpuFrequencyMhz(), (unsigned)LP_GUARD_MS);
#endif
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

#if RANGE_BURST > 0
    if (burst_sent >= RANGE_BURST) {
        // Rajada completa. LED fixo, e não piscando, para não se confundir com
        // os dois padrões de falha acima. Nada mais vai ao ar até religar.
        digitalWrite(PIN_LED_WHITE, HIGH);
        delay(200);
        return;
    }
#endif

    // Agendamento em tempo ABSOLUTO (ADR-006), com a comparação com sinal que
    // trata o wraparound do millis().
    if ((int32_t)(millis() - next_tx_ms) < 0) {
#if LOW_POWER
        low_power_wait();
#else
        delay(2);
#endif
        return;
    }
#if LOW_POWER
    if (radio_asleep) {
        // Só acontece se a folga foi curta demais: acorda aqui, atrasado, em
        // vez de transmitir com o rádio dormindo.
        radio.standby();
        radio_asleep = false;
    }
#endif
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

#if RANGE_BURST > 0
    burst_sent++;
    if (burst_sent >= RANGE_BURST) {
        // Não cifra o quadro seguinte: cifrar consumiria o primeiro contador do
        // próximo bloco, e a próxima energização pularia um bloco inteiro.
        Serial.printf("[node] rajada completa: %lu quadros. Pode desligar.\n",
                      (unsigned long)burst_sent);
        return;
    }
#endif

    // O próximo quadro é cifrado agora, longe do próximo instante agendado.
    seal_next();
}
