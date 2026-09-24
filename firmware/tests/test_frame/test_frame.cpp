// Testes do quadro v2, do AEAD e da janela anti-replay. Rodam NA placa.
//
// Nenhum destes testes usa o rádio: exercitam a codificação em memória, com o
// backend AEAD real (AES-GCM do mbedTLS por padrão). É o que dá para validar com
// UMA placa, e é onde mora a segurança — o rádio só carrega bytes.
//
// O que cada grupo prova:
//   1. Tamanho e layout: 26 bytes, cabeçalho em claro, app NÃO em claro.
//   2. Autenticação: adulterar ciphertext, adulterar o CABEÇALHO (AD) e trocar
//      a chave falham. O segundo é o que distingue AEAD de "só cifrar".
//   3. Nonce: determinístico para o mesmo (dev_id, fcnt); distinto caso contrário.
//   4. Replay: aceita crescente, rejeita igual/menor, tolera buraco, e — o
//      importante — quadro forjado NÃO avança a janela.

#include <Arduino.h>
#include <unity.h>
#include <string.h>

#include "board_config.h"
#include "protocol.h"
#include "frame.h"
#include "replay.h"

static node_payload_t sample(uint32_t fcnt) {
    node_payload_t p = {};
    p.version     = PAYLOAD_VERSION;
    p.dev_id      = NODE_DEV_ID;
    p.fcnt        = fcnt;
    p.temp_c_x100 = -1234;
    p.lux         = 60000;
    return p;
}

static const uint8_t OTHER_KEY[16] = {
    0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
    0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff,
};

// ---------------------------------------------------------------------------
// 1. Tamanho e layout
// ---------------------------------------------------------------------------

void test_wire_is_26_bytes_and_fits_dr0(void) {
    TEST_ASSERT_EQUAL_UINT32(26u, FRAME_WIRE_LEN);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(FRAME_MAX_WIRE_LEN_DR0, FRAME_WIRE_LEN);
    // v1 (nonce transmitido) custava 42 bytes: 16 + 10 + 16.
    TEST_ASSERT_LESS_THAN_UINT32(42u, FRAME_WIRE_LEN);
}

void test_encode_decode_roundtrip(void) {
    const node_payload_t tx = sample(42);
    uint8_t wire[FRAME_WIRE_LEN];
    TEST_ASSERT_EQUAL_INT(0, frame_encode(tx, NETWORK_KEY, wire));

    node_payload_t rx = {};
    TEST_ASSERT_EQUAL_INT(FRAME_OK, frame_decode(wire, sizeof(wire), NETWORK_KEY, rx));
    TEST_ASSERT_EQUAL_UINT8(tx.version, rx.version);
    TEST_ASSERT_EQUAL_UINT8(tx.dev_id, rx.dev_id);
    TEST_ASSERT_EQUAL_UINT32(tx.fcnt, rx.fcnt);
    TEST_ASSERT_EQUAL_INT16(tx.temp_c_x100, rx.temp_c_x100);
    TEST_ASSERT_EQUAL_UINT16(tx.lux, rx.lux);
}

void test_header_is_in_the_clear(void) {
    // Espelha o FHDR do LoRaWAN: o receptor lê version/dev_id/fcnt sem chave.
    const node_payload_t tx = sample(0x11223344);
    uint8_t wire[FRAME_WIRE_LEN];
    frame_encode(tx, NETWORK_KEY, wire);

    uint8_t raw[sizeof(node_payload_t)];
    memcpy(raw, &tx, sizeof(raw));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(raw, wire, FRAME_HEADER_LEN);

    uint8_t v, d; uint32_t f;
    TEST_ASSERT_TRUE(frame_peek_header(wire, sizeof(wire), v, d, f));
    TEST_ASSERT_EQUAL_UINT8(PAYLOAD_VERSION, v);
    TEST_ASSERT_EQUAL_UINT8(NODE_DEV_ID, d);
    TEST_ASSERT_EQUAL_UINT32(0x11223344u, f);
}

void test_app_data_is_not_in_the_clear(void) {
    const node_payload_t tx = sample(7);
    uint8_t wire[FRAME_WIRE_LEN];
    frame_encode(tx, NETWORK_KEY, wire);

    uint8_t raw[sizeof(node_payload_t)];
    memcpy(raw, &tx, sizeof(raw));
    // Probabilidade de coincidência acidental com uma cifra real: 2^-32.
    TEST_ASSERT_FALSE(memcmp(raw + FRAME_HEADER_LEN, wire + FRAME_HEADER_LEN,
                             FRAME_APP_LEN) == 0);
}

// ---------------------------------------------------------------------------
// 2. Autenticação
// ---------------------------------------------------------------------------

void test_tampered_ciphertext_fails_auth(void) {
    uint8_t wire[FRAME_WIRE_LEN];
    frame_encode(sample(1), NETWORK_KEY, wire);
    wire[FRAME_HEADER_LEN] ^= 0x01;  // um bit do ciphertext

    node_payload_t rx;
    TEST_ASSERT_EQUAL_INT(FRAME_AUTH_FAIL, frame_decode(wire, sizeof(wire), NETWORK_KEY, rx));
}

void test_tampered_header_fails_auth(void) {
    // A prova de que o cabeçalho é AUTENTICADO apesar de ir em claro. Sem isso,
    // um atacante alteraria o fcnt de um quadro gravado e furaria o anti-replay.
    uint8_t wire[FRAME_WIRE_LEN];
    frame_encode(sample(1), NETWORK_KEY, wire);
    wire[2] ^= 0x01;  // bit menos significativo do fcnt

    node_payload_t rx;
    TEST_ASSERT_EQUAL_INT(FRAME_AUTH_FAIL, frame_decode(wire, sizeof(wire), NETWORK_KEY, rx));
}

void test_tampered_tag_fails_auth(void) {
    uint8_t wire[FRAME_WIRE_LEN];
    frame_encode(sample(1), NETWORK_KEY, wire);
    wire[FRAME_WIRE_LEN - 1] ^= 0x80;

    node_payload_t rx;
    TEST_ASSERT_EQUAL_INT(FRAME_AUTH_FAIL, frame_decode(wire, sizeof(wire), NETWORK_KEY, rx));
}

void test_wrong_key_fails_auth(void) {
    uint8_t wire[FRAME_WIRE_LEN];
    frame_encode(sample(1), NETWORK_KEY, wire);

    node_payload_t rx;
    TEST_ASSERT_EQUAL_INT(FRAME_AUTH_FAIL, frame_decode(wire, sizeof(wire), OTHER_KEY, rx));
}

void test_bad_length_and_version_are_rejected_before_crypto(void) {
    uint8_t wire[FRAME_WIRE_LEN];
    frame_encode(sample(1), NETWORK_KEY, wire);
    node_payload_t rx;

    TEST_ASSERT_EQUAL_INT(FRAME_BAD_LEN, frame_decode(wire, sizeof(wire) - 1, NETWORK_KEY, rx));
    TEST_ASSERT_EQUAL_INT(FRAME_BAD_LEN, frame_decode(wire, 10, NETWORK_KEY, rx));

    wire[0] = PAYLOAD_VERSION + 1;
    TEST_ASSERT_EQUAL_INT(FRAME_BAD_VERSION, frame_decode(wire, sizeof(wire), NETWORK_KEY, rx));
}

// ---------------------------------------------------------------------------
// 3. Nonce
// ---------------------------------------------------------------------------

void test_nonce_is_deterministic_and_unique_per_fcnt(void) {
    uint8_t a[16], b[16], c[16], d[16];
    frame_nonce(1, 100, a);
    frame_nonce(1, 100, b);
    frame_nonce(1, 101, c);
    frame_nonce(2, 100, d);

    TEST_ASSERT_EQUAL_UINT8_ARRAY(a, b, 16);   // mesmo (dev, fcnt)
    TEST_ASSERT_FALSE(memcmp(a, c, 16) == 0);  // fcnt diferente
    TEST_ASSERT_FALSE(memcmp(a, d, 16) == 0);  // dev_id diferente
    TEST_ASSERT_EQUAL_UINT8(FRAME_DIR_UPLINK, a[5]);
    TEST_ASSERT_EQUAL_UINT8(PAYLOAD_VERSION, a[6]);
}

void test_same_payload_different_fcnt_yields_different_ciphertext(void) {
    // Mesmos dados de aplicação, fcnt diferente: o ciphertext tem que mudar.
    // Se não mudasse, o nonce não estaria entrando na cifra.
    uint8_t w1[FRAME_WIRE_LEN], w2[FRAME_WIRE_LEN];
    frame_encode(sample(10), NETWORK_KEY, w1);
    frame_encode(sample(11), NETWORK_KEY, w2);
    TEST_ASSERT_FALSE(memcmp(w1 + FRAME_HEADER_LEN, w2 + FRAME_HEADER_LEN,
                             FRAME_APP_LEN) == 0);
}

// ---------------------------------------------------------------------------
// 4. Replay
// ---------------------------------------------------------------------------

void test_replay_window_basic_policy(void) {
    replay_state_t s;
    replay_reset(s);

    TEST_ASSERT_TRUE(replay_check(s, 0));   // primeiro quadro: aceita
    replay_commit(s, 0);
    TEST_ASSERT_TRUE(replay_check(s, 1));   // crescente
    replay_commit(s, 1);
    TEST_ASSERT_FALSE(replay_check(s, 1));  // repetido: REPLAY
    TEST_ASSERT_FALSE(replay_check(s, 0));  // regressão: REPLAY
    TEST_ASSERT_TRUE(replay_check(s, 5));   // buraco (perda): aceita
    replay_commit(s, 5);
    TEST_ASSERT_FALSE(replay_check(s, 3));  // dentro do buraco: REPLAY
}

void test_replayed_frame_is_rejected_end_to_end(void) {
    // Grava um quadro legítimo e o reenvia: o gateway tem que barrar.
    replay_state_t s;
    replay_reset(s);
    uint8_t wire[FRAME_WIRE_LEN];
    frame_encode(sample(7), NETWORK_KEY, wire);

    uint8_t v, d; uint32_t f;
    frame_peek_header(wire, sizeof(wire), v, d, f);
    node_payload_t rx;

    TEST_ASSERT_TRUE(replay_check(s, f));
    TEST_ASSERT_EQUAL_INT(FRAME_OK, frame_decode(wire, sizeof(wire), NETWORK_KEY, rx));
    replay_commit(s, f);

    // O mesmo quadro, bit a bit, de novo.
    TEST_ASSERT_FALSE(replay_check(s, f));
}

void test_forged_high_fcnt_does_not_advance_window(void) {
    // Ataque: forjar um quadro com fcnt enorme para "travar" o receptor. A tag
    // não confere, então NÃO pode haver commit — e o nó legítimo segue aceito.
    replay_state_t s;
    replay_reset(s);
    replay_commit(s, 10);

    uint8_t forged[FRAME_WIRE_LEN] = {};
    forged[0] = PAYLOAD_VERSION;
    forged[1] = NODE_DEV_ID;
    const uint32_t huge = 0xFFFFFFF0u;
    memcpy(forged + 2, &huge, 4);

    node_payload_t rx;
    TEST_ASSERT_TRUE(replay_check(s, huge));  // passa a pré-checagem, barata
    TEST_ASSERT_EQUAL_INT(FRAME_AUTH_FAIL, frame_decode(forged, sizeof(forged), NETWORK_KEY, rx));
    // Sem commit. O próximo quadro legítimo (11) tem que continuar entrando:
    TEST_ASSERT_TRUE(replay_check(s, 11));
}

// ---------------------------------------------------------------------------

void setUp(void) {}
void tearDown(void) {}

void setup() {
    delay(5000);  // ver test_board.cpp: o runner precisa alcançar a porta
    UNITY_BEGIN();
    TEST_MESSAGE("backend AEAD: " AEAD_BACKEND_NAME);

    RUN_TEST(test_wire_is_26_bytes_and_fits_dr0);
    RUN_TEST(test_encode_decode_roundtrip);
    RUN_TEST(test_header_is_in_the_clear);
    RUN_TEST(test_app_data_is_not_in_the_clear);

    RUN_TEST(test_tampered_ciphertext_fails_auth);
    RUN_TEST(test_tampered_header_fails_auth);
    RUN_TEST(test_tampered_tag_fails_auth);
    RUN_TEST(test_wrong_key_fails_auth);
    RUN_TEST(test_bad_length_and_version_are_rejected_before_crypto);

    RUN_TEST(test_nonce_is_deterministic_and_unique_per_fcnt);
    RUN_TEST(test_same_payload_different_fcnt_yields_different_ciphertext);

    RUN_TEST(test_replay_window_basic_policy);
    RUN_TEST(test_replayed_frame_is_rejected_end_to_end);
    RUN_TEST(test_forged_high_fcnt_does_not_advance_window);

    UNITY_END();
}

void loop() {}
