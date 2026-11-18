// Rajadas de TX para medir a energia do rádio LoRa do nó, com shunt e
// osciloscópio. Mesma montagem, mesmo gatilho e mesma conta do sketch de
// cifragem (firmware/energy_burst), para os dois resultados saírem do mesmo
// jeito e poderem ser comparados.
//
// Montagem: fonte de 3,3 V no pino 3V3, GND da placa -> resistor shunt -> GND
// da fonte. CH2 do osciloscópio no shunt, CH1 no GPIO 4 (gatilho). As duas
// garras de terra no GND da fonte. USB DESLIGADO durante a medição.
//
// AVISO: a antena IPEX precisa estar conectada. Os casos de TX transmitem de
// verdade, e transmitir sem antena degrada o PA do SX1262.
//
// Sem cifra e sem segurança: o quadro tem 26 bytes de conteúdo fixo, o mesmo
// tamanho no ar do quadro v3 (61,7 ms em SF7, 1646,6 ms em SF12). O rádio é
// configurado pelo mesmo radio_setup() do nó, então frequência, BW, CR, TCXO e
// switch de antena são os da coleta. O primeiro byte não é uma versão de quadro
// conhecida: um gateway ligado por perto descarta esses quadros.
//
// O que a placa faz, em ciclo, para cada caso:
//   repouso (IDLE_MS, rádio em standby como no nó entre dois envios)
//   -> GPIO 4 alto -> N operações -> GPIO 4 baixo -> pausa curta
//   -> k pulsos curtos no GPIO 4 (k identifica o caso)
//
// Casos (k pulsos):
//   1  controle: CPU em espera ocupada pelo tempo de um TX, rádio em standby
//   2  TX SF7, 5 dBm  (a configuração da coleta)
//   3  TX SF7, 14 dBm
//   4  TX SF12, 5 dBm
//   5  rádio dormindo (sleep), CPU ociosa
//
// Contas, com V = 3,3 V e T = largura do retângulo no CH1:
//   energia por quadro, placa inteira = V * (I_rajada - I_repouso)  * T / N
//   energia por quadro, só o rádio    = V * (I_rajada - I_controle) * T / N
//   custo do rádio parado em standby  = V * (I_repouso - I_dormindo)
// O controle existe porque o transmit() do RadioLib espera o fim do envio com a
// CPU acordada: a diferença entre a rajada e o controle tira essa espera e
// deixa só o rádio.
//
// T e o tempo por quadro também saem na serial quando o USB estiver ligado.
// Se o rádio não inicializar, o GPIO 4 pisca rápido para sempre.

#include <Arduino.h>

#include "board_config.h"
#include "protocol.h"
#include "radio_init.h"

static constexpr int8_t   PIN_TRIGGER = 4;      // conferir na serigrafia da placa
static constexpr uint32_t IDLE_MS     = 10000;
static constexpr uint32_t GAP_MS      = 200;
static constexpr uint32_t PULSE_MS    = 50;
static constexpr uint32_t SLEEP_MS    = 5000;   // duração do caso 5
static constexpr uint16_t N_SF7       = 50;     // ~3,5 s de rajada
static constexpr uint16_t N_SF12      = 10;     // ~16,5 s de rajada

static constexpr size_t   FRAME_LEN   = 26;     // mesmo tamanho no ar do quadro v3
static constexpr uint8_t  TEST_MARK   = 0xEE;   // não é versão de quadro: gateway descarta

enum CaseKind : uint8_t { CASE_CONTROL, CASE_TX, CASE_SLEEP };

struct BurstCase {
    const char *name;
    uint8_t     pulses;
    CaseKind    kind;
    uint8_t     sf;
    int8_t      dbm;
    uint16_t    count;
};

static const BurstCase CASES[] = {
    { "controle (CPU ocupada)",  1, CASE_CONTROL, RADIO_SF, RADIO_TX_DBM, N_SF7  },
    { "TX SF7 5 dBm (coleta)",   2, CASE_TX,      RADIO_SF, RADIO_TX_DBM, N_SF7  },
    { "TX SF7 14 dBm",           3, CASE_TX,      7,        14,           N_SF7  },
    { "TX SF12 5 dBm",           4, CASE_TX,      12,       RADIO_TX_DBM, N_SF12 },
    { "radio dormindo",          5, CASE_SLEEP,   0,        0,            0      },
};
static constexpr size_t CASE_COUNT = sizeof(CASES) / sizeof(CASES[0]);

static SX1262 radio = new Module(PIN_LORA_NSS, PIN_LORA_DIO1,
                                 PIN_LORA_RST, PIN_LORA_BUSY, lora_spi());

static uint8_t  frame[FRAME_LEN];
static uint32_t frame_counter = 0;
static uint32_t tx_us_sf7     = 0;  // duração de um transmit() em SF7, medida no setup

// ---------------------------------------------------------------------------

static void pulses(uint8_t count) {
    for (uint8_t i = 0; i < count; i++) {
        digitalWrite(PIN_TRIGGER, HIGH);
        delay(PULSE_MS);
        digitalWrite(PIN_TRIGGER, LOW);
        delay(PULSE_MS);
    }
}

static void halt_blinking(int16_t state) {
    Serial.printf("radio FALHOU: codigo %d\n  -> %s\n", state, radio_error_hint(state));
    for (;;) {
        digitalWrite(PIN_TRIGGER, HIGH);
        delay(50);
        digitalWrite(PIN_TRIGGER, LOW);
        delay(50);
    }
}

// Conteúdo não importa para a energia (a modulação LoRa tem envoltória
// constante); o contador só deixa os quadros distinguíveis num receptor.
static void next_frame() {
    frame[0] = TEST_MARK;
    frame[1] = TEST_MARK;
    frame[2] = (uint8_t)(frame_counter >> 24);
    frame[3] = (uint8_t)(frame_counter >> 16);
    frame[4] = (uint8_t)(frame_counter >> 8);
    frame[5] = (uint8_t)(frame_counter);
    frame_counter++;
}

// Mesma espera do transmit() do RadioLib (laço com yield), sem o rádio.
static void busy_wait_us(uint32_t us) {
    const uint32_t t0 = micros();
    while ((uint32_t)(micros() - t0) < us) {
        yield();
    }
}

// Executa N operações do caso. Devolve quantos TX falharam.
static uint16_t run_case(const BurstCase &c) {
    uint16_t failures = 0;
    switch (c.kind) {
        case CASE_CONTROL:
            for (uint16_t i = 0; i < c.count; i++) busy_wait_us(tx_us_sf7);
            break;
        case CASE_TX:
            for (uint16_t i = 0; i < c.count; i++) {
                next_frame();
                if (radio.transmit(frame, FRAME_LEN) != RADIOLIB_ERR_NONE) failures++;
            }
            break;
        case CASE_SLEEP:
            radio.sleep();
            delay(SLEEP_MS);
            break;
    }
    return failures;
}

// Configura o rádio para o caso FORA da janela medida: trocar SF e potência
// conversa com o chip por SPI, e isso não faz parte do custo de transmitir.
static void prepare(const BurstCase &c) {
    if (c.kind != CASE_TX) return;
    radio.setSpreadingFactor(c.sf);
    radio.setOutputPower(c.dbm);
}

// Volta à configuração da coleta, também fora da janela.
static void restore(const BurstCase &c) {
    if (c.kind == CASE_SLEEP) {
        radio.standby();
    } else if (c.kind == CASE_TX) {
        radio.setSpreadingFactor(RADIO_SF);
        radio.setOutputPower(RADIO_TX_DBM);
    }
}

// ---------------------------------------------------------------------------

void setup() {
    pinMode(PIN_TRIGGER, OUTPUT);
    digitalWrite(PIN_TRIGGER, LOW);

    // Tudo que consome e não faz parte da medição fica desligado.
    pinMode(PIN_LED_WHITE, OUTPUT);
    digitalWrite(PIN_LED_WHITE, LOW);
    pinMode(PIN_VEXT_CTRL, OUTPUT);
    digitalWrite(PIN_VEXT_CTRL, HIGH);  // Vext é ativo em LOW: HIGH desliga o OLED

    Serial.begin(115200);
    delay(3000);

    const int16_t state = radio_setup(radio);
    if (state != RADIOLIB_ERR_NONE) halt_blinking(state);

    // Um envio de calibração, fora de qualquer janela: dá a duração do
    // transmit() em SF7 que o caso de controle reproduz.
    next_frame();
    const uint32_t t0 = micros();
    const int16_t tx = radio.transmit(frame, FRAME_LEN);
    tx_us_sf7 = micros() - t0;
    if (tx != RADIOLIB_ERR_NONE) halt_blinking(tx);

    Serial.println();
    Serial.println("=== Energia por rajada: radio LoRa do no, sem cifra ===");
    radio_report(state);
    Serial.printf("quadro %u B | SF7 %u quadros, SF12 %u quadros | repouso %lu ms | GPIO %d\n",
                  (unsigned)FRAME_LEN, (unsigned)N_SF7, (unsigned)N_SF12,
                  (unsigned long)IDLE_MS, PIN_TRIGGER);
    Serial.printf("CPU %u MHz | transmit() em SF7: %lu us | antena conectada?\n",
                  (unsigned)getCpuFrequencyMhz(), (unsigned long)tx_us_sf7);
    Serial.println("Desligue o USB para medir. Cada rajada termina com k pulsos: k = numero do caso.");
    Serial.println();
}

void loop() {
    for (size_t i = 0; i < CASE_COUNT; i++) {
        const BurstCase &c = CASES[i];

        delay(IDLE_MS);
        prepare(c);

        digitalWrite(PIN_TRIGGER, HIGH);
        const uint32_t start = micros();
        const uint16_t failures = run_case(c);
        const uint32_t elapsed = micros() - start;
        digitalWrite(PIN_TRIGGER, LOW);

        restore(c);
        delay(GAP_MS);
        pulses(c.pulses);

        if (c.kind == CASE_SLEEP) {
            Serial.printf("[%u] %-24s rajada %lu us\n", c.pulses, c.name, (unsigned long)elapsed);
        } else {
            Serial.printf("[%u] %-24s rajada %lu us | %u x %.2f ms%s\n",
                          c.pulses, c.name, (unsigned long)elapsed, (unsigned)c.count,
                          elapsed / 1000.0 / c.count,
                          failures ? "  !! TX FALHOU" : "");
        }
    }
    Serial.println();
}
