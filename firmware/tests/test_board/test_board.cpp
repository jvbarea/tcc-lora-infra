// Teste de bring-up da placa — roda NA placa, via Unity (pio test).
//
// Três papéis, nesta ordem de importância:
//
//   1. Bring-up de hardware: prova que a placa na sua mão é a esperada e que o
//      GPIO responde. É o critério de aceite do Marco 1, executável.
//   2. Guarda de regressão do contrato do payload: o layout de bytes do
//      node_payload_t é interface com as frentes de criptografia (Ascon-128a) e
//      de machine learning. Se alguém trocar um campo de ordem ou de tipo, o
//      dataset já coletado deixa de ser comparável e a mudança precisa ser
//      consciente — não silenciosa.
//   3. Guarda regulatória e metodológica dos parâmetros de rádio: frequência
//      dentro da faixa ANATEL e potência de bancada travada em 5 dBm.
//
// Não substitui a validação visual: o teste confirma que o pad do GPIO35 muda de
// nível, não que o LED acende. Se todos passarem e o LED continuar apagado,
// suspeite do LED, não do firmware.

#include <Arduino.h>
#include <unity.h>
#include <stddef.h>
#include "board_config.h"
#include "protocol.h"

// ---------------------------------------------------------------------------
// 1. Identidade do hardware
// ---------------------------------------------------------------------------

void test_chip_is_esp32s3(void) {
    TEST_ASSERT_NOT_NULL(ESP.getChipModel());
    TEST_ASSERT_EQUAL_STRING("ESP32-S3", ESP.getChipModel());
}

void test_flash_is_8mb(void) {
    // ESP32-S3FN8: 8 MB de flash embutida no encapsulamento.
    TEST_ASSERT_EQUAL_UINT32(8u * 1024u * 1024u, ESP.getFlashChipSize());
}

void test_efuse_mac_is_programmed(void) {
    // MAC zerado indica chip virgem ou leitura falhando — não deve acontecer.
    TEST_ASSERT_NOT_EQUAL(0ULL, ESP.getEfuseMac());
}

// ---------------------------------------------------------------------------
// 2. Contrato do payload — interface com as frentes de cripto e de ML
// ---------------------------------------------------------------------------

void test_payload_is_exactly_10_bytes(void) {
    TEST_ASSERT_EQUAL_UINT32(10u, sizeof(node_payload_t));
}

void test_payload_field_offsets_are_stable(void) {
    // Travar os offsets, e não só o tamanho: dois campos trocados de lugar
    // mantêm os 10 bytes mas corrompem todo o dataset já coletado.
    TEST_ASSERT_EQUAL_UINT32(0u, offsetof(node_payload_t, version));
    TEST_ASSERT_EQUAL_UINT32(1u, offsetof(node_payload_t, dev_id));
    TEST_ASSERT_EQUAL_UINT32(2u, offsetof(node_payload_t, fcnt));
    TEST_ASSERT_EQUAL_UINT32(6u, offsetof(node_payload_t, temp_c_x100));
    TEST_ASSERT_EQUAL_UINT32(8u, offsetof(node_payload_t, lux));
}

void test_payload_survives_byte_roundtrip(void) {
    // Simula o caminho real: struct -> buffer de bytes -> struct. É assim que o
    // payload entra e sai do rádio (e, no futuro, do Ascon).
    node_payload_t tx = {};
    tx.version     = PAYLOAD_VERSION;
    tx.dev_id      = 0x2A;
    tx.fcnt        = 0xDEADBEEF;
    tx.temp_c_x100 = -1234;  // -12.34 °C, exercita o sinal
    tx.lux         = 60000;  // exercita o topo do uint16

    uint8_t wire[sizeof(node_payload_t)];
    memcpy(wire, &tx, sizeof(wire));

    node_payload_t rx = {};
    memcpy(&rx, wire, sizeof(wire));

    TEST_ASSERT_EQUAL_UINT8(PAYLOAD_VERSION, rx.version);
    TEST_ASSERT_EQUAL_UINT8(0x2A, rx.dev_id);
    TEST_ASSERT_EQUAL_UINT32(0xDEADBEEF, rx.fcnt);
    TEST_ASSERT_EQUAL_INT16(-1234, rx.temp_c_x100);
    TEST_ASSERT_EQUAL_UINT16(60000, rx.lux);
}

void test_encrypted_frame_fits_in_sf12(void) {
    // Quadro v2 (docs/decisoes/012): cabeçalho(6) + ciphertext(4) + tag(16).
    // O nonce é derivado, não transmitido — a v1 custava 42 bytes.
    TEST_ASSERT_EQUAL_UINT32(26u, FRAME_WIRE_LEN);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(FRAME_MAX_WIRE_LEN_DR0, FRAME_WIRE_LEN);
}

// ---------------------------------------------------------------------------
// 3. Parâmetros de rádio — conformidade regulatória e metodológica
// ---------------------------------------------------------------------------

void test_frequency_is_within_anatel_band(void) {
    // Faixa de radiação restrita autorizada pela ANATEL: 915–928 MHz.
    TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(915.0f, RADIO_FREQ_MHZ);
    TEST_ASSERT_LESS_OR_EQUAL_FLOAT(928.0f, RADIO_FREQ_MHZ);
}

void test_tx_power_is_bench_safe(void) {
    // Guarda deliberada. Com as duas placas na mesma mesa, potência alta satura
    // o receptor e o RSSI medido vira lixo — e RSSI é variável de entrada dos
    // modelos de detecção. Se este teste falhar, foi porque alguém subiu a
    // potência: só é legítimo nos testes de alcance, e o dataset de bancada
    // coletado depois disso não pode ser misturado com o anterior.
    TEST_ASSERT_LESS_OR_EQUAL_INT8(5, RADIO_TX_DBM);
    TEST_ASSERT_GREATER_OR_EQUAL_INT8(-9, RADIO_TX_DBM);  // mínimo do SX1262
}

void test_tcxo_voltage_is_set(void) {
    // A V3 alimenta o TCXO pelo DIO3. Com 0.0 V o oscilador não parte e o
    // radio.begin() devolve timeout — é a falha de Marco 2 mais comum.
    TEST_ASSERT_GREATER_THAN_FLOAT(0.0f, RADIO_TCXO_V);
}

void test_sync_word_is_private(void) {
    // 0x34 é a sync word reservada a redes LoRaWAN públicas. Usá-la num enlace
    // P2P faz o rádio conversar com quadros que não são nossos.
    TEST_ASSERT_NOT_EQUAL_UINT8(0x34, RADIO_SYNC_WORD);
}

void test_modulation_params_are_valid(void) {
    TEST_ASSERT_GREATER_OR_EQUAL_UINT8(7, RADIO_SF);
    TEST_ASSERT_LESS_OR_EQUAL_UINT8(12, RADIO_SF);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT8(5, RADIO_CR);   // 4/5
    TEST_ASSERT_LESS_OR_EQUAL_UINT8(8, RADIO_CR);      // 4/8
    TEST_ASSERT_GREATER_OR_EQUAL_UINT16(6, RADIO_PREAMBLE);
}

// ---------------------------------------------------------------------------
// 4. Pinagem — guarda contra erro de digitação em board_config.h
// ---------------------------------------------------------------------------

void test_lora_pins_are_distinct(void) {
    // Um pino repetido aqui vira horas de depuração de rádio no Marco 2.
    const int8_t pins[] = {PIN_LORA_NSS,  PIN_LORA_SCK,  PIN_LORA_MOSI,
                           PIN_LORA_MISO, PIN_LORA_RST,  PIN_LORA_BUSY,
                           PIN_LORA_DIO1};
    const size_t n = sizeof(pins) / sizeof(pins[0]);

    for (size_t i = 0; i < n; i++) {
        TEST_ASSERT_GREATER_OR_EQUAL_INT8(0, pins[i]);
        TEST_ASSERT_LESS_OR_EQUAL_INT8(48, pins[i]);  // GPIO máximo do ESP32-S3
        for (size_t j = i + 1; j < n; j++) {
            TEST_ASSERT_NOT_EQUAL_INT8(pins[i], pins[j]);
        }
    }
}

void test_lora_and_oled_buses_do_not_collide(void) {
    const int8_t lora[] = {PIN_LORA_NSS, PIN_LORA_SCK, PIN_LORA_MOSI,
                           PIN_LORA_MISO, PIN_LORA_RST, PIN_LORA_BUSY,
                           PIN_LORA_DIO1};
    const int8_t oled[] = {PIN_OLED_SDA, PIN_OLED_SCL, PIN_OLED_RST};

    for (size_t i = 0; i < sizeof(lora) / sizeof(lora[0]); i++) {
        for (size_t j = 0; j < sizeof(oled) / sizeof(oled[0]); j++) {
            TEST_ASSERT_NOT_EQUAL_INT8(lora[i], oled[j]);
        }
    }
}

// ---------------------------------------------------------------------------
// 5. GPIO físico — o único grupo que realmente exercita a placa
// ---------------------------------------------------------------------------

void test_led_pin_drives_both_levels(void) {
    // GPIO35 no ESP32-S3 só está livre porque o FN8 usa flash quad, não octal;
    // em módulos com PSRAM octal os GPIOs 33–37 são do barramento de memória.
    pinMode(PIN_LED_WHITE, OUTPUT);

    digitalWrite(PIN_LED_WHITE, HIGH);
    delay(5);
    TEST_ASSERT_EQUAL_INT(HIGH, digitalRead(PIN_LED_WHITE));

    digitalWrite(PIN_LED_WHITE, LOW);
    delay(5);
    TEST_ASSERT_EQUAL_INT(LOW, digitalRead(PIN_LED_WHITE));
}

void test_vext_pin_drives_both_levels(void) {
    // Vext é ativo em LOW. Deixamos desligado (HIGH) ao final: sem periférico
    // ainda em uso, não há motivo para manter o trilho energizado.
    pinMode(PIN_VEXT_CTRL, OUTPUT);

    digitalWrite(PIN_VEXT_CTRL, LOW);  // liga
    delay(5);
    TEST_ASSERT_EQUAL_INT(LOW, digitalRead(PIN_VEXT_CTRL));

    digitalWrite(PIN_VEXT_CTRL, HIGH);  // desliga
    delay(5);
    TEST_ASSERT_EQUAL_INT(HIGH, digitalRead(PIN_VEXT_CTRL));
}

void test_prg_button_reads_released(void) {
    // O PRG é ativo em LOW com pull-up. Se este teste falhar, o mais provável é
    // que o botão esteja fisicamente pressionado durante a execução.
    pinMode(PIN_BUTTON_PRG, INPUT_PULLUP);
    delay(5);
    TEST_ASSERT_EQUAL_INT_MESSAGE(HIGH, digitalRead(PIN_BUTTON_PRG),
                                  "PRG lido como pressionado - solte o botao");
}

// ---------------------------------------------------------------------------

void setUp(void) {}
void tearDown(void) {}

void setup() {
    // A placa reseta ao fim do upload e roda a suíte inteira em poucos
    // milissegundos — antes de o runner do PlatformIO conseguir abrir a porta.
    // Sem esta espera o resultado se perde e o runner fica parado em "Testing..."
    // até estourar o timeout. 2 s não bastam na prática; 5 s dão folga.
    delay(5000);

    UNITY_BEGIN();

    RUN_TEST(test_chip_is_esp32s3);
    RUN_TEST(test_flash_is_8mb);
    RUN_TEST(test_efuse_mac_is_programmed);

    RUN_TEST(test_payload_is_exactly_10_bytes);
    RUN_TEST(test_payload_field_offsets_are_stable);
    RUN_TEST(test_payload_survives_byte_roundtrip);
    RUN_TEST(test_encrypted_frame_fits_in_sf12);

    RUN_TEST(test_frequency_is_within_anatel_band);
    RUN_TEST(test_tx_power_is_bench_safe);
    RUN_TEST(test_tcxo_voltage_is_set);
    RUN_TEST(test_sync_word_is_private);
    RUN_TEST(test_modulation_params_are_valid);

    RUN_TEST(test_lora_pins_are_distinct);
    RUN_TEST(test_lora_and_oled_buses_do_not_collide);

    RUN_TEST(test_led_pin_drives_both_levels);
    RUN_TEST(test_vext_pin_drives_both_levels);
    RUN_TEST(test_prg_button_reads_released);

    UNITY_END();
}

void loop() {}

// TODO(marco 2): test_radio_begin_succeeds — assertar radio.begin() == RADIOLIB_ERR_NONE
//                e que a frequência efetivamente programada bate com RADIO_FREQ_MHZ.
// TODO(marco 3): test_gateway_json_schema — validar que a linha emitida contém os
//                12 campos da seção 3.2.2, sem renomear nenhum.
