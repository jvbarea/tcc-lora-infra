// Testes da logica pura do gateway (gateway_core). Rodam NA placa, sem radio,
// sem Wi-Fi. Cobrem o que pode dar errado em silencio:
//   - a linha JSON da serial, byte a byte (e o schema do dataset);
//   - o objeto HTTP como superconjunto da linha;
//   - sessao nova quando o fcnt regride, com inter_arrival NULO (ADR-007);
//   - independencia entre dev_ids;
//   - ISO-8601 em UTC;
//   - a regra live/backfill.

#include <Arduino.h>
#include <unity.h>
#include <string.h>

#include "protocol.h"
#include "rx_record.h"
#include "dev_tracker.h"
#include "serialize.h"
#include "timefmt.h"

static rx_record_t sample(void) {
    rx_record_t r = {};
    r.dev_id = 1; r.fcnt = 42; r.rssi = -23.0f; r.snr = 12.75f;
    r.rx_ts_ms = 30214; r.inter_arrival_ms = 5001;
    r.temp_c_x100 = 2936; r.lux = 719; r.session_n = 1;
    return r;
}

// ---------------------------------------------------------------------------
// Serializacao
// ---------------------------------------------------------------------------

void test_serial_line_matches_contract_byte_for_byte(void) {
    // E exatamente o exemplo do README e o formato do gateway v1: o schema nao
    // pode mudar sem que este teste mude junto, de proposito.
    char buf[256];
    const int w = serialize_serial_line(sample(), buf, sizeof(buf));
    TEST_ASSERT_GREATER_THAN_INT(0, w);
    TEST_ASSERT_EQUAL_STRING(
        "{\"dev_id\":1,\"fcnt\":42,\"rssi\":-23.0,\"snr\":12.75,"
        "\"freq_mhz\":916.8,\"sf\":7,\"bw_khz\":125.0,\"cr\":5,"
        "\"rx_ts_ms\":30214,\"inter_arrival_ms\":5001,\"temp_c\":29.36,\"lux\":719}",
        buf);
}

void test_serial_line_renders_null_inter_arrival(void) {
    rx_record_t r = sample();
    r.inter_arrival_ms = -1;
    char buf[256];
    serialize_serial_line(r, buf, sizeof(buf));
    TEST_ASSERT_NOT_NULL(strstr(buf, "\"inter_arrival_ms\":null,"));
    TEST_ASSERT_NULL(strstr(buf, "\"inter_arrival_ms\":0"));
}

void test_serial_line_has_exactly_the_12_contract_keys(void) {
    char buf[256];
    serialize_serial_line(sample(), buf, sizeof(buf));
    const char *keys[] = {"dev_id", "fcnt", "rssi", "snr", "freq_mhz", "sf", "bw_khz",
                          "cr", "rx_ts_ms", "inter_arrival_ms", "temp_c", "lux"};
    // Conta TODAS as aspas: valores nao tem aspas, logo cada chave contribui com
    // duas. (A versao anterior exigia outra aspa depois da atual e por isso
    // nunca contava a ultima da linha: dava 23 em vez de 24. Corrigido em
    // 17/11/2026, na primeira execucao da suite no hardware.)
    int count = 0;
    for (const char *p = buf; (p = strchr(p, '"')) != NULL; p++) count++;
    TEST_ASSERT_EQUAL_INT(24, count);  // 12 chaves x 2 aspas
    for (size_t i = 0; i < 12; i++) {
        char needle[32];
        snprintf(needle, sizeof(needle), "\"%s\":", keys[i]);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(buf, needle), keys[i]);
    }
}

void test_http_object_is_superset_of_serial_line(void) {
    char line[256], obj[512];
    serialize_serial_line(sample(), line, sizeof(line));
    const int w = serialize_http_object(sample(), "B446D609AF70", "b0000BEEF-s1",
                                        "live", "2026-08-23T20:03:43.214+00:00",
                                        obj, sizeof(obj));
    TEST_ASSERT_GREATER_THAN_INT(0, w);
    // Prefixo identico ate o ultimo '}' da linha.
    TEST_ASSERT_EQUAL_MEMORY(line, obj, strlen(line) - 1);
    TEST_ASSERT_NOT_NULL(strstr(obj, "\"gateway_id\":\"B446D609AF70\""));
    TEST_ASSERT_NOT_NULL(strstr(obj, "\"session_id\":\"b0000BEEF-s1\""));
    TEST_ASSERT_NOT_NULL(strstr(obj, "\"source\":\"live\""));
    TEST_ASSERT_NOT_NULL(strstr(obj, "\"rx_ts_utc\":\"2026-08-23T20:03:43.214+00:00\"}"));
    TEST_ASSERT_EQUAL_CHAR('}', obj[w - 1]);
}

// Objeto com as medidas de tempo: os campos novos vem DEPOIS de todos os
// existentes, e os opcionais so aparecem quando ha medida.
void test_http_object_timed_appends_delivery_and_omits_unmeasured(void) {
    char base[512], obj[512];
    const int wb = serialize_http_object(sample(), "B446D609AF70", "b0000BEEF-s1", "live",
                                         "2026-08-23T20:03:43.214+00:00", base, sizeof(base));
    const int w = serialize_http_object_timed(sample(), "B446D609AF70", "b0000BEEF-s1", "live",
                                              "2026-08-23T20:03:43.214+00:00", 37, NULL, 240,
                                              obj, sizeof(obj));
    TEST_ASSERT_GREATER_THAN_INT(0, w);
    // Tudo o que ja existia, byte a byte, ate o '}' final.
    TEST_ASSERT_EQUAL_MEMORY(base, obj, (size_t)wb - 1);
    TEST_ASSERT_EQUAL_STRING(",\"delivery_ms\":37}", obj + wb - 1);
    TEST_ASSERT_NULL(strstr(obj, "aead_cycles"));
    TEST_ASSERT_NULL(strstr(obj, "sec_call_us"));

    // Medidas zeradas equivalem a nao medido.
    const rx_timing_t zero = {0, 0};
    char obj2[512];
    serialize_http_object_timed(sample(), "B446D609AF70", "b0000BEEF-s1", "live",
                                "2026-08-23T20:03:43.214+00:00", 37, &zero, 240,
                                obj2, sizeof(obj2));
    TEST_ASSERT_EQUAL_STRING(obj, obj2);
}

void test_http_object_timed_carries_measurements(void) {
    char base[512], obj[512];
    const int wb = serialize_http_object(sample(), "B446D609AF70", "b0000BEEF-s1", "live",
                                         "2026-08-23T20:03:43.214+00:00", base, sizeof(base));
    const rx_timing_t t = {53280, 4080};  // 53280 ciclos a 240 MHz = 222,0 us
    const int w = serialize_http_object_timed(sample(), "B446D609AF70", "b0000BEEF-s1", "live",
                                              "2026-08-23T20:03:43.214+00:00", 12, &t, 240,
                                              obj, sizeof(obj));
    TEST_ASSERT_GREATER_THAN_INT(0, w);
    TEST_ASSERT_EQUAL_STRING(
        ",\"delivery_ms\":12,\"aead_cycles\":53280,\"aead_us\":222.0,\"sec_call_us\":4080}",
        obj + wb - 1);
    TEST_ASSERT_EQUAL_INT((int)strlen(obj), w);

    // Buffer curto: -1, nunca um objeto cortado.
    char tiny[300];
    TEST_ASSERT_EQUAL_INT(-1, serialize_http_object_timed(sample(), "B446D609AF70", "b0000BEEF-s1",
                                                          "live", "2026-08-23T20:03:43.214+00:00",
                                                          12, &t, 240, tiny, (size_t)wb + 20));
}

void test_serialize_reports_overflow(void) {
    char tiny[40];
    TEST_ASSERT_EQUAL_INT(-1, serialize_serial_line(sample(), tiny, sizeof(tiny)));
}

void test_session_id_format(void) {
    char s[32];
    TEST_ASSERT_GREATER_THAN_INT(0, format_session_id(0xDEADBEEFu, 3, s, sizeof(s)));
    TEST_ASSERT_EQUAL_STRING("bDEADBEEF-s3", s);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(64u, strlen(s));  // limite do backend
}

// ---------------------------------------------------------------------------
// Rastreio por dev_id
// ---------------------------------------------------------------------------

void test_first_frame_opens_session_with_null_interval(void) {
    dev_tracker_t t; dev_tracker_init(t);
    dev_observation_t o = dev_tracker_observe(t, 1, 0, 1000);
    TEST_ASSERT_TRUE(o.new_session);
    TEST_ASSERT_EQUAL_INT32(-1, o.inter_arrival_ms);
    TEST_ASSERT_EQUAL_UINT16(1, o.session_n);
}

void test_interval_is_measured_within_session(void) {
    dev_tracker_t t; dev_tracker_init(t);
    dev_tracker_observe(t, 1, 0, 1000);
    dev_observation_t o = dev_tracker_observe(t, 1, 1, 6001);
    TEST_ASSERT_FALSE(o.new_session);
    TEST_ASSERT_EQUAL_INT32(5001, o.inter_arrival_ms);
    TEST_ASSERT_EQUAL_UINT16(1, o.session_n);
}

void test_gap_is_not_a_new_session(void) {
    // Perda de pacote nao e reinicio: o fcnt so avancou mais que 1.
    dev_tracker_t t; dev_tracker_init(t);
    dev_tracker_observe(t, 1, 10, 1000);
    dev_observation_t o = dev_tracker_observe(t, 1, 13, 16000);
    TEST_ASSERT_FALSE(o.new_session);
    TEST_ASSERT_EQUAL_INT32(15000, o.inter_arrival_ms);
}

void test_fcnt_regression_opens_new_session_with_null_interval(void) {
    // O caso real de 23/08: fcnt 308 -> 0 apos reset do no. Antes, o gateway
    // emitia 8313 ms aqui; agora emite null, como o ADR-007 manda.
    dev_tracker_t t; dev_tracker_init(t);
    dev_tracker_observe(t, 1, 308, 2863);
    dev_observation_t o = dev_tracker_observe(t, 1, 0, 11176);
    TEST_ASSERT_TRUE(o.new_session);
    TEST_ASSERT_EQUAL_INT32(-1, o.inter_arrival_ms);
    TEST_ASSERT_EQUAL_UINT16(2, o.session_n);
    // E a sessao 2 segue medindo normalmente.
    o = dev_tracker_observe(t, 1, 1, 16177);
    TEST_ASSERT_FALSE(o.new_session);
    TEST_ASSERT_EQUAL_INT32(5001, o.inter_arrival_ms);
}

void test_devices_are_tracked_independently(void) {
    dev_tracker_t t; dev_tracker_init(t);
    dev_tracker_observe(t, 1, 100, 1000);
    dev_tracker_observe(t, 2, 5, 1500);
    dev_observation_t o1 = dev_tracker_observe(t, 1, 101, 6000);
    dev_observation_t o2 = dev_tracker_observe(t, 2, 6, 6500);
    TEST_ASSERT_EQUAL_INT32(5000, o1.inter_arrival_ms);
    TEST_ASSERT_EQUAL_INT32(5000, o2.inter_arrival_ms);
    TEST_ASSERT_FALSE(o1.new_session);
    TEST_ASSERT_FALSE(o2.new_session);
}

void test_interval_survives_millis_wraparound(void) {
    dev_tracker_t t; dev_tracker_init(t);
    dev_tracker_observe(t, 1, 0, 0xFFFFFF00u);           // 256 ms antes do wrap
    dev_observation_t o = dev_tracker_observe(t, 1, 1, 0x00000100u);  // 256 ms depois
    TEST_ASSERT_EQUAL_INT32(512, o.inter_arrival_ms);
}

// ---------------------------------------------------------------------------
// Tempo e regra de origem
// ---------------------------------------------------------------------------

void test_iso8601_known_values(void) {
    char s[40];
    TEST_ASSERT_TRUE(timefmt_iso8601_utc(0, s, sizeof(s)));
    TEST_ASSERT_EQUAL_STRING("1970-01-01T00:00:00.000+00:00", s);
    TEST_ASSERT_TRUE(timefmt_iso8601_utc(1000000000000LL, s, sizeof(s)));
    TEST_ASSERT_EQUAL_STRING("2001-09-09T01:46:40.000+00:00", s);
    // 1756000000 s = 1000000000 s + 8750 dias exatos, logo mesma hora do dia
    // que o caso anterior (01:46:40). O valor esperado estava errado em 40 min
    // (02:26:40) ate 17/11/2026; o formatador sempre esteve certo.
    TEST_ASSERT_TRUE(timefmt_iso8601_utc(1756000000123LL, s, sizeof(s)));
    TEST_ASSERT_EQUAL_STRING("2025-08-24T01:46:40.123+00:00", s);
    TEST_ASSERT_FALSE(timefmt_iso8601_utc(0, s, 10));  // nao cabe
}

void test_source_rule(void) {
    TEST_ASSERT_EQUAL_STRING("live", source_for_age(0, 15000));
    TEST_ASSERT_EQUAL_STRING("live", source_for_age(14999, 15000));
    TEST_ASSERT_EQUAL_STRING("backfill", source_for_age(15000, 15000));
    TEST_ASSERT_EQUAL_STRING("backfill", source_for_age(600000, 15000));
}

// ---------------------------------------------------------------------------

void setUp(void) {}
void tearDown(void) {}

void setup() {
    delay(5000);
    UNITY_BEGIN();

    RUN_TEST(test_serial_line_matches_contract_byte_for_byte);
    RUN_TEST(test_serial_line_renders_null_inter_arrival);
    RUN_TEST(test_serial_line_has_exactly_the_12_contract_keys);
    RUN_TEST(test_http_object_is_superset_of_serial_line);
    RUN_TEST(test_http_object_timed_appends_delivery_and_omits_unmeasured);
    RUN_TEST(test_http_object_timed_carries_measurements);
    RUN_TEST(test_serialize_reports_overflow);
    RUN_TEST(test_session_id_format);

    RUN_TEST(test_first_frame_opens_session_with_null_interval);
    RUN_TEST(test_interval_is_measured_within_session);
    RUN_TEST(test_gap_is_not_a_new_session);
    RUN_TEST(test_fcnt_regression_opens_new_session_with_null_interval);
    RUN_TEST(test_devices_are_tracked_independently);
    RUN_TEST(test_interval_survives_millis_wraparound);

    RUN_TEST(test_iso8601_known_values);
    RUN_TEST(test_source_rule);

    UNITY_END();
}

void loop() {}
