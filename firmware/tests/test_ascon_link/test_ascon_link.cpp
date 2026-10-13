// Testes do quadro v3 com a biblioteca AsconSecure. Rodam NA placa, sem rádio.
//
// Uma placa só faz os dois papéis, emissor e receptor: a biblioteca guarda cada
// papel num namespace próprio da NVS justamente para isso. É a primeira
// execução da AsconSecure no hardware do enlace, isolada do rádio (ADR-013).
//
// EFEITOS NA PLACA em que rodar:
//   - se ela ainda não tem chave, o provisionamento gera uma. Na placa do nó,
//     já provisionada, usa a chave que existe e ela NÃO muda;
//   - consome cerca de quinze contadores do emissor e grava o último aceito no
//     namespace do receptor. O enlace real não é afetado: o nó só continua de
//     um contador mais alto.
//
// A chave do emissor é lida pelo cabeçalho INTERNO da biblioteca
// (ascon_interno::senderKey), que o README dela manda não incluir em sketch. O
// teste é a exceção: é o único jeito de registrar o próprio emissor como nó sem
// copiar o bloco da serial.
//
// O que cada grupo prova:
//   1. Layout: 26 bytes, cabeçalho e contador em claro, dados não em claro.
//   2. Ida e volta, e contador crescendo de um em um.
//   3. Autenticação: adulterar dados, tag, CABEÇALHO (dado associado) ou
//      contador (que é o nonce) falha; dev_id desconhecido é recusado. Em
//      nenhuma falha a saída é tocada.
//   4. Replay: o mesmo quadro duas vezes e um quadro mais antigo são recusados;
//      e um quadro forjado com contador alto NÃO trava o quadro legítimo.

#include <Arduino.h>
#include <unity.h>
#include <string.h>

#include <AsconSecure.h>
#include "AsconSecureInterno.h"  // só para ler a chave do próprio emissor

#include "board_config.h"
#include "protocol.h"
#include "ascon_link.h"

static constexpr size_t CIPHER_AT = FRAME_ASCON_HEADER_LEN + ASCON_SECURE_COUNTER_BYTES;

static ascon_app_t sample(void) {
    ascon_app_t a;
    a.temp_c_x100 = -1234;
    a.lux         = 60000;
    return a;
}

// Cifra um quadro novo e confere que deu certo.
static uint32_t seal(uint8_t wire[FRAME_ASCON_WIRE_LEN]) {
    uint32_t fcnt = 0;
    TEST_ASSERT_EQUAL_INT(ASCON_SECURE_OK,
                          ascon_frame_seal(NODE_DEV_ID, sample(), wire, fcnt));
    return fcnt;
}

// Tenta abrir e confere o código; em falha, a saída tem de ficar intocada.
static void expect_open(const uint8_t wire[FRAME_ASCON_WIRE_LEN], AsconSecureStatus want) {
    ascon_app_t out;
    out.temp_c_x100 = 111;
    out.lux         = 222;
    TEST_ASSERT_EQUAL_INT(want, ascon_frame_open(wire, out));
    if (want == ASCON_SECURE_OK) {
        TEST_ASSERT_EQUAL_INT16(-1234, out.temp_c_x100);
        TEST_ASSERT_EQUAL_UINT16(60000, out.lux);
    } else {
        TEST_ASSERT_EQUAL_INT16(111, out.temp_c_x100);
        TEST_ASSERT_EQUAL_UINT16(222, out.lux);
    }
}

// ---------------------------------------------------------------------------
// 0. A placa tem chave, e o próprio emissor é registrado como nó do receptor
// ---------------------------------------------------------------------------

void test_board_is_provisioned_and_registers_itself(void) {
    // Antes de qualquer ADC, Wi-Fi ou Bluetooth, como a biblioteca exige.
    TEST_ASSERT_EQUAL_INT(ASCON_SECURE_OK, asconSecureProvision());
    TEST_ASSERT_EQUAL_INT(ASCON_SECURE_OK, asconSecureReceiverBegin());
    TEST_ASSERT_EQUAL_INT(ASCON_SECURE_OK,
                          asconSecureAddPeer(NODE_DEV_ID, ascon_interno::senderKey,
                                             ascon_interno::senderPrefix));
}

// ---------------------------------------------------------------------------
// 1. Tamanho e layout
// ---------------------------------------------------------------------------

void test_wire_is_26_bytes_and_fits_dr0(void) {
    TEST_ASSERT_EQUAL_UINT32(26u, FRAME_ASCON_WIRE_LEN);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(FRAME_MAX_WIRE_LEN_DR0, FRAME_ASCON_WIRE_LEN);
}

void test_header_and_counter_are_in_the_clear(void) {
    uint8_t wire[FRAME_ASCON_WIRE_LEN];
    const uint32_t fcnt = seal(wire);
    TEST_ASSERT_EQUAL_UINT8(FRAME_ASCON_VERSION, wire[0]);
    TEST_ASSERT_EQUAL_UINT8(NODE_DEV_ID, wire[1]);
    TEST_ASSERT_EQUAL_UINT32(fcnt, ascon_frame_fcnt(wire));
}

void test_app_data_is_not_in_the_clear(void) {
    uint8_t wire[FRAME_ASCON_WIRE_LEN];
    seal(wire);
    const ascon_app_t a = sample();
    TEST_ASSERT_NOT_EQUAL(0, memcmp(wire + CIPHER_AT, &a, sizeof(a)));
}

// ---------------------------------------------------------------------------
// 2. Ida e volta
// ---------------------------------------------------------------------------

void test_seal_open_roundtrip(void) {
    uint8_t wire[FRAME_ASCON_WIRE_LEN];
    seal(wire);
    expect_open(wire, ASCON_SECURE_OK);
}

void test_counter_increments_by_one(void) {
    uint8_t a[FRAME_ASCON_WIRE_LEN], b[FRAME_ASCON_WIRE_LEN];
    const uint32_t fa = seal(a);
    const uint32_t fb = seal(b);
    TEST_ASSERT_EQUAL_UINT32(fa + 1, fb);
}

// ---------------------------------------------------------------------------
// 3. Autenticação
// ---------------------------------------------------------------------------

void test_tampered_ciphertext_fails_auth(void) {
    uint8_t wire[FRAME_ASCON_WIRE_LEN];
    seal(wire);
    wire[CIPHER_AT] ^= 0x01;
    expect_open(wire, ASCON_SECURE_ERR_AUTH);
}

void test_tampered_tag_fails_auth(void) {
    uint8_t wire[FRAME_ASCON_WIRE_LEN];
    seal(wire);
    wire[FRAME_ASCON_WIRE_LEN - 1] ^= 0x80;
    expect_open(wire, ASCON_SECURE_ERR_AUTH);
}

// O cabeçalho vai em claro, mas é dado associado: é isto que distingue
// "autenticado" de "só cifrado".
void test_tampered_header_fails_auth(void) {
    uint8_t wire[FRAME_ASCON_WIRE_LEN];
    seal(wire);
    wire[0] ^= 0x01;  // versão
    expect_open(wire, ASCON_SECURE_ERR_AUTH);
}

// O contador é o nonce: mudar um bit muda o nonce e a tag falha.
void test_tampered_counter_fails_auth(void) {
    uint8_t wire[FRAME_ASCON_WIRE_LEN];
    seal(wire);
    wire[FRAME_ASCON_HEADER_LEN + 3] ^= 0x01;
    expect_open(wire, ASCON_SECURE_ERR_AUTH);
}

void test_unknown_dev_id_is_rejected(void) {
    uint8_t wire[FRAME_ASCON_WIRE_LEN];
    seal(wire);
    wire[1] = (uint8_t)(NODE_DEV_ID + 1);  // nenhum nó registrado com esse id
    expect_open(wire, ASCON_SECURE_ERR_PEER);
}

// ---------------------------------------------------------------------------
// 4. Replay
// ---------------------------------------------------------------------------

void test_same_frame_twice_is_replay(void) {
    uint8_t wire[FRAME_ASCON_WIRE_LEN];
    seal(wire);
    expect_open(wire, ASCON_SECURE_OK);
    expect_open(wire, ASCON_SECURE_ERR_REPLAY);
}

void test_older_frame_after_newer_is_replay(void) {
    uint8_t older[FRAME_ASCON_WIRE_LEN], newer[FRAME_ASCON_WIRE_LEN];
    seal(older);
    seal(newer);
    expect_open(newer, ASCON_SECURE_OK);
    expect_open(older, ASCON_SECURE_ERR_REPLAY);
}

// A tag é conferida ANTES do replay. Na ordem inversa, um quadro forjado com
// contador enorme envenenaria o estado e travaria o nó verdadeiro.
void test_forged_high_counter_does_not_block_legit_frame(void) {
    uint8_t legit[FRAME_ASCON_WIRE_LEN], forged[FRAME_ASCON_WIRE_LEN];
    const uint32_t fcnt = seal(legit);

    memcpy(forged, legit, sizeof(forged));
    const uint32_t high = fcnt + 1000000u;
    forged[FRAME_ASCON_HEADER_LEN + 0] = (uint8_t)(high >> 24);
    forged[FRAME_ASCON_HEADER_LEN + 1] = (uint8_t)(high >> 16);
    forged[FRAME_ASCON_HEADER_LEN + 2] = (uint8_t)(high >> 8);
    forged[FRAME_ASCON_HEADER_LEN + 3] = (uint8_t)(high);

    expect_open(forged, ASCON_SECURE_ERR_AUTH);
    expect_open(legit, ASCON_SECURE_OK);
}

// ---------------------------------------------------------------------------

void setUp(void) {}
void tearDown(void) {}

void setup() {
    delay(5000);  // ver test_board.cpp: o runner precisa alcançar a porta
    UNITY_BEGIN();

    RUN_TEST(test_board_is_provisioned_and_registers_itself);

    RUN_TEST(test_wire_is_26_bytes_and_fits_dr0);
    RUN_TEST(test_header_and_counter_are_in_the_clear);
    RUN_TEST(test_app_data_is_not_in_the_clear);

    RUN_TEST(test_seal_open_roundtrip);
    RUN_TEST(test_counter_increments_by_one);

    RUN_TEST(test_tampered_ciphertext_fails_auth);
    RUN_TEST(test_tampered_tag_fails_auth);
    RUN_TEST(test_tampered_header_fails_auth);
    RUN_TEST(test_tampered_counter_fails_auth);
    RUN_TEST(test_unknown_dev_id_is_rejected);

    RUN_TEST(test_same_frame_twice_is_replay);
    RUN_TEST(test_older_frame_after_newer_is_replay);
    RUN_TEST(test_forged_high_counter_does_not_block_legit_frame);

    UNITY_END();
}

void loop() {}
