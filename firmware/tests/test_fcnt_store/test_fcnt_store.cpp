// Persistência do fcnt (NVS). Roda NA placa: usa a NVS de verdade, num
// namespace de teste, e simula "reinício" criando uma instância nova.
//
// O que prova: após qualquer reinício, o primeiro fcnt entregue é MAIOR que
// todos os já entregues — a invariante do nonce sobrevive ao reboot.

#include <Arduino.h>
#include <unity.h>
#include "fcnt_store.h"

static const char *NS = "lora_test";

static void wipe(void) {
    FcntStore s;
    s.begin(NS);
    s.reset_for_tests();
    s.end();
}

void test_fresh_store_starts_at_zero(void) {
    wipe();
    FcntStore s;
    TEST_ASSERT_EQUAL_UINT32(0, s.begin(NS));
    TEST_ASSERT_EQUAL_UINT32(0, s.next());
    TEST_ASSERT_EQUAL_UINT32(1, s.next());
    TEST_ASSERT_EQUAL_UINT32(2, s.next());
    TEST_ASSERT_EQUAL_UINT32(FCNT_STORE_INTERVAL, s.ceiling());
    s.end();
}

void test_reboot_never_reuses_a_delivered_fcnt(void) {
    wipe();
    uint32_t last = 0;
    {
        FcntStore s;
        s.begin(NS);
        for (int i = 0; i < 5; i++) last = s.next();   // entrega 0..4
        s.end();
    }
    // "reinício": instância nova, mesma NVS
    FcntStore s2;
    const uint32_t first_after = s2.begin(NS);
    TEST_ASSERT_GREATER_THAN_UINT32(last, first_after);
    TEST_ASSERT_EQUAL_UINT32(FCNT_STORE_INTERVAL, first_after);  // recomeça no teto
    TEST_ASSERT_EQUAL_UINT32(FCNT_STORE_INTERVAL, s2.next());
    s2.end();
}

void test_ceiling_advances_when_crossed(void) {
    wipe();
    FcntStore s;
    s.begin(NS);
    for (uint32_t i = 0; i < FCNT_STORE_INTERVAL; i++) s.next();  // 0..31
    TEST_ASSERT_EQUAL_UINT32(FCNT_STORE_INTERVAL, s.peek());
    TEST_ASSERT_EQUAL_UINT32(FCNT_STORE_INTERVAL, s.next());      // cruza: grava 64
    TEST_ASSERT_EQUAL_UINT32(2 * FCNT_STORE_INTERVAL, s.ceiling());
    s.end();

    FcntStore s2;
    TEST_ASSERT_EQUAL_UINT32(2 * FCNT_STORE_INTERVAL, s2.begin(NS));
    s2.end();
}

void test_two_reboots_keep_monotonic(void) {
    wipe();
    uint32_t a, b, c;
    { FcntStore s; s.begin(NS); a = s.next(); s.end(); }
    { FcntStore s; b = s.begin(NS); s.next(); s.end(); }
    { FcntStore s; c = s.begin(NS); s.end(); }
    TEST_ASSERT_TRUE(a < b && b < c);
    TEST_ASSERT_EQUAL_UINT32(1 * FCNT_STORE_INTERVAL, b);
    TEST_ASSERT_EQUAL_UINT32(2 * FCNT_STORE_INTERVAL, c);
}

void setUp(void) {}
void tearDown(void) {}

void setup() {
    delay(5000);
    UNITY_BEGIN();
    RUN_TEST(test_fresh_store_starts_at_zero);
    RUN_TEST(test_reboot_never_reuses_a_delivered_fcnt);
    RUN_TEST(test_ceiling_advances_when_crossed);
    RUN_TEST(test_two_reboots_keep_monotonic);
    wipe();  // não deixar lixo no namespace de teste
    UNITY_END();
}

void loop() {}
