#include "uplink.h"

#include <WiFi.h>
#include <HTTPClient.h>
#include <esp_system.h>   // esp_random
#include <sys/time.h>
#include <time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "protocol.h"
// Nome da camada de cifra reportado no heartbeat. Vem do env (platformio.ini:
// LINK_AEAD): o uplink nao conhece a criptografia e serve aos dois caminhos.
#ifndef LINK_AEAD
#error "defina -D LINK_AEAD=<nome> no env do platformio.ini"
#endif
#define LINK_STR2(x) #x
#define LINK_STR(x)  LINK_STR2(x)
#include "serialize.h"
#include "timefmt.h"
#include "../log/serial_log.h"

// Credenciais e endereco do backend ficam fora do git. Sem o arquivo real, o
// build segue com o .example (placeholders) e avisa: a serial funciona, o
// uplink nao conecta.
#if __has_include("wifi_secrets.h")
#include "wifi_secrets.h"
#else
#warning "wifi_secrets.h ausente: usando wifi_secrets.h.example - o uplink NAO vai conectar"
#include "wifi_secrets.h.example"
#endif

// ---------------------------------------------------------------------------
// Parametros
// ---------------------------------------------------------------------------

static constexpr size_t   QUEUE_LEN         = 32;     // fila entre nucleos
static constexpr size_t   BACKLOG_CAPACITY  = 512;    // ~43 min de queda a 5 s
static constexpr size_t   BATCH_MAX         = 20;     // registros por POST
static constexpr size_t   BODY_CAPACITY     = 8192;   // 20 objetos x ~300 B
static constexpr uint32_t BACKFILL_AFTER_MS = 3 * TX_PERIOD_MS;
static constexpr uint32_t HTTP_TIMEOUT_MS   = 5000;
static constexpr uint32_t BACKOFF_MIN_MS    = 1000;
static constexpr uint32_t BACKOFF_MAX_MS    = 30000;
static constexpr uint32_t IDLE_POLL_MS      = 250;
// Epoch de 2020-09-13: qualquer hora abaixo disso e "NTP ainda nao sincronizou".
static constexpr time_t   NTP_SANE_EPOCH    = 1600000000;

// ---------------------------------------------------------------------------
// Estado
// ---------------------------------------------------------------------------

// O que atravessa a fila entre os nucleos: o registro e, ao lado, as medidas
// de tempo (zeradas quando o caminho nao mede).
typedef struct {
    rx_record_t rec;
    rx_timing_t timing;
} queue_item_t;

typedef struct {
    rx_record_t rec;
    rx_timing_t timing;
    uint32_t    received_ms;  // millis() quando o loop entregou (== rec.rx_ts_ms)
} backlog_entry_t;

static QueueHandle_t   s_queue = NULL;
static backlog_entry_t s_backlog[BACKLOG_CAPACITY];
static size_t          s_head = 0, s_count = 0;      // so a tarefa de uplink toca
static char            s_body[BODY_CAPACITY];
static char            s_gateway_id[16];
static uint32_t        s_boot_token = 0;
static bool            s_ntp_started = false;
static volatile uplink_stats_t s_stats = {};

// Heartbeat HTTP. Os contadores sao escritos pelo loop (nucleo 1) e lidos pela
// tarefa (nucleo 0): palavras de 32 bits alinhadas, diagnostico — coerencia
// aproximada basta, como em s_stats.
static volatile uint32_t s_link_rx = 0, s_link_replay = 0, s_link_auth = 0, s_link_crc = 0;
static volatile bool     s_hb_pending = false;
static char              s_hb_url[160];
static bool              s_hb_enabled = false;

// ---------------------------------------------------------------------------
// Wi-Fi e NTP
// ---------------------------------------------------------------------------

// Motivo da desconexao em linguagem de bancada. Os codigos sao os do ESP-IDF
// (wifi_err_reason_t). Sem isso o log so diz "desconectado" e o operador fica
// adivinhando entre banda, senha e seguranca do hotspot.
static const char *wifi_reason_hint(uint8_t reason) {
    switch (reason) {
        case 201:  // NO_AP_FOUND
            return "rede nao encontrada: hotspot em 5 GHz, desligado, ou SSID diferente";
        case 15:   // 4WAY_HANDSHAKE_TIMEOUT
        case 202:  // AUTH_FAIL
        case 204:  // HANDSHAKE_TIMEOUT
            return "autenticacao falhou: senha errada, ou hotspot em WPA3 (usar WPA2)";
        case 200:  // BEACON_TIMEOUT
            return "sinal perdido (distancia ou hotspot desligado)";
        case 2:    // AUTH_EXPIRE
        case 4:    // ASSOC_EXPIRE
        case 203:  // ASSOC_FAIL
            return "hotspot recusou a associacao (limite de aparelhos ou lista de permitidos)";
        default:
            return "ver codigo em wifi_err_reason_t";
    }
}

static void on_wifi_event(WiFiEvent_t ev, WiFiEventInfo_t info) {
    switch (ev) {
        case ARDUINO_EVENT_WIFI_STA_GOT_IP:
            serial_log_diag("wifi conectado ip=%s rssi=%d", WiFi.localIP().toString().c_str(), WiFi.RSSI());
            break;
        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED: {
            const uint8_t reason = info.wifi_sta_disconnected.reason;
            serial_log_diag("wifi desconectado motivo=%u -> %s", (unsigned)reason, wifi_reason_hint(reason));
            break;
        }
        default: break;
    }
}

static const char *auth_name(wifi_auth_mode_t a) {
    switch (a) {
        case WIFI_AUTH_OPEN:          return "aberta";
        case WIFI_AUTH_WPA2_PSK:      return "WPA2";
        case WIFI_AUTH_WPA_WPA2_PSK:  return "WPA/WPA2";
        case WIFI_AUTH_WPA3_PSK:      return "WPA3";
        case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/WPA3";
        default:                      return "outra";
    }
}

// Varredura unica no boot. O radio Wi-Fi do ESP32-S3 so opera em 2,4 GHz: se o
// SSID configurado nao aparece aqui, o hotspot esta em 5 GHz ou com outro nome
// — diagnostico que nenhum codigo de erro dá tao diretamente.
static void wifi_scan_report(void) {
    const int n = WiFi.scanNetworks();
    if (n <= 0) {
        serial_log_diag("scan 2,4 GHz: nenhuma rede visivel");
        return;
    }
    bool found = false;
    for (int i = 0; i < n; i++) {
        if (WiFi.SSID(i) == WIFI_SSID) {
            found = true;
            serial_log_diag("scan: '%s' VISIVEL canal %d rssi %d seguranca %s",
                            WIFI_SSID, WiFi.channel(i), WiFi.RSSI(i), auth_name(WiFi.encryptionType(i)));
            if (WiFi.encryptionType(i) == WIFI_AUTH_WPA3_PSK) {
                serial_log_diag("scan: hotspot so em WPA3 — mude para WPA2 ou WPA2/WPA3");
            }
        }
    }
    if (!found) {
        serial_log_diag("scan: '%s' NAO visivel em 2,4 GHz (%d redes vistas) — hotspot em 5 GHz ou SSID diferente",
                        WIFI_SSID, n);
        for (int i = 0; i < n && i < 8; i++) {
            serial_log_diag("scan:   visto '%s' canal %d rssi %d", WiFi.SSID(i).c_str(), WiFi.channel(i), WiFi.RSSI(i));
        }
    }
    WiFi.scanDelete();
}

static void wifi_start(void) {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    // Gateway e alimentado por USB/tomada: sem modem sleep, menos latencia no POST.
    WiFi.setSleep(false);
    WiFi.onEvent(on_wifi_event);
    wifi_scan_report();
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    serial_log_diag("wifi conectando a '%s'", WIFI_SSID);
}

static void ntp_start_once(void) {
    if (s_ntp_started) return;
    setenv("TZ", "UTC0", 1);
    tzset();
    configTime(0, 0, NTP_SERVER_1, NTP_SERVER_2);
    s_ntp_started = true;
    serial_log_diag("ntp solicitado (%s, %s)", NTP_SERVER_1, NTP_SERVER_2);
}

static bool ntp_is_synced(void) {
    return time(NULL) > NTP_SANE_EPOCH;
}

static int64_t now_epoch_ms(void) {
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

// ---------------------------------------------------------------------------
// Backlog (anel) — exclusivo da tarefa de uplink
// ---------------------------------------------------------------------------

static void backlog_push(const queue_item_t &q) {
    if (s_count == BACKLOG_CAPACITY) {
        // Descarta o mais antigo do caminho HTTP. Ele ja esta na serial.
        s_head = (s_head + 1) % BACKLOG_CAPACITY;
        s_count--;
        s_stats.dropped_backlog++;
    }
    const size_t idx = (s_head + s_count) % BACKLOG_CAPACITY;
    s_backlog[idx].rec = q.rec;
    s_backlog[idx].timing = q.timing;
    s_backlog[idx].received_ms = q.rec.rx_ts_ms;
    s_count++;
}

static void drain_queue_into_backlog(void) {
    queue_item_t q;
    while (xQueueReceive(s_queue, &q, 0) == pdTRUE) {
        backlog_push(q);
    }
}

// Monta o corpo JSON com ate BATCH_MAX registros mais antigos. Devolve quantos
// entraram. O rx_ts_utc e reconstruido AGORA a partir do relogio sincronizado
// e da idade do registro (millis e monotonico): funciona mesmo para quadros
// recebidos antes de o NTP sincronizar.
static size_t build_batch(size_t &body_len) {
    size_t n = 0, w = 0;
    const int64_t  now_ms   = now_epoch_ms();
    const uint32_t now_mono = millis();

    s_body[w++] = '[';
    while (n < s_count && n < BATCH_MAX) {
        const backlog_entry_t &e = s_backlog[(s_head + n) % BACKLOG_CAPACITY];
        const uint32_t age_ms = now_mono - e.received_ms;

        char utc[40], session[32];
        if (!timefmt_iso8601_utc(now_ms - (int64_t)age_ms, utc, sizeof(utc))) break;
        if (format_session_id(s_boot_token, e.rec.session_n, session, sizeof(session)) < 0) break;

        if (n > 0) s_body[w++] = ',';
        // age_ms vai junto como delivery_ms: quanto o registro esperou no
        // gateway ate este POST, pelo relogio monotonico (sem depender de NTP).
        const int obj = serialize_http_object_timed(e.rec, s_gateway_id, session,
                                                    source_for_age(age_ms, BACKFILL_AFTER_MS),
                                                    utc, age_ms, &e.timing,
                                                    getCpuFrequencyMhz(),
                                                    s_body + w, BODY_CAPACITY - w - 2);
        if (obj < 0) { if (n > 0) w--; break; }  // nao coube: fecha o lote aqui
        w += (size_t)obj;
        n++;
    }
    s_body[w++] = ']';
    s_body[w] = '\0';
    body_len = w;
    return n;
}

static bool post_batch(void) {
    size_t body_len = 0;
    const size_t n = build_batch(body_len);
    if (n == 0) return false;

    WiFiClient client;
    HTTPClient http;
    http.setTimeout(HTTP_TIMEOUT_MS);
    if (!http.begin(client, BACKEND_URL)) {
        serial_log_diag("http begin falhou (%s)", BACKEND_URL);
        return false;
    }
    http.addHeader("Content-Type", "application/json");
    http.addHeader("X-Api-Token", BACKEND_TOKEN);
    const int code = http.POST((uint8_t *)s_body, body_len);
    http.end();

    if (code != 200) {
        serial_log_diag("post falhou http=%d (%u registros, backlog %u)", code, (unsigned)n, (unsigned)s_count);
        return false;
    }

    s_head = (s_head + n) % BACKLOG_CAPACITY;
    s_count -= n;
    s_stats.delivered += n;
    return true;
}

// Um POST por heartbeat, sem retry: se falhar, o proximo sai em 30 s com
// contadores mais novos. Nao compete com o backlog de quadros pelo backoff.
static void post_heartbeat(void) {
    s_hb_pending = false;
    if (!s_hb_enabled) return;

    char body[512];
    const int n = snprintf(body, sizeof(body),
        "{\"gateway_id\":\"%s\",\"uptime_s\":%lu,\"rx\":%lu,\"rejected_replay\":%lu,"
        "\"rejected_auth\":%lu,\"rejected_crc\":%lu,\"queued\":%lu,\"delivered\":%lu,"
        "\"backlog\":%lu,\"post_failures\":%lu,\"dropped_queue\":%lu,\"dropped_backlog\":%lu,"
        "\"wifi_up\":%s,\"ntp_synced\":%s,\"wifi_rssi\":%d,\"aead\":\"%s\"}",
        s_gateway_id, (unsigned long)(millis() / 1000),
        (unsigned long)s_link_rx, (unsigned long)s_link_replay,
        (unsigned long)s_link_auth, (unsigned long)s_link_crc,
        (unsigned long)s_stats.enqueued, (unsigned long)s_stats.delivered,
        (unsigned long)s_count, (unsigned long)s_stats.post_failures,
        (unsigned long)s_stats.dropped_queue, (unsigned long)s_stats.dropped_backlog,
        s_stats.wifi_up ? "true" : "false", s_stats.ntp_synced ? "true" : "false",
        (int)WiFi.RSSI(), LINK_STR(LINK_AEAD));
    if (n <= 0 || (size_t)n >= sizeof(body)) return;

    WiFiClient client;
    HTTPClient http;
    http.setTimeout(HTTP_TIMEOUT_MS);
    if (!http.begin(client, s_hb_url)) return;
    http.addHeader("Content-Type", "application/json");
    http.addHeader("X-Api-Token", BACKEND_TOKEN);
    const int code = http.POST((uint8_t *)body, (size_t)n);
    http.end();
    if (code != 200) serial_log_diag("heartbeat http=%d", code);
}

// ---------------------------------------------------------------------------
// Tarefa
// ---------------------------------------------------------------------------

static void uplink_task(void *) {
    wifi_start();
    uint32_t backoff = BACKOFF_MIN_MS;

    for (;;) {
        drain_queue_into_backlog();

        const bool wifi = (WiFi.status() == WL_CONNECTED);
        s_stats.wifi_up = wifi;
        if (wifi) ntp_start_once();
        const bool ntp = wifi && ntp_is_synced();
        if (ntp && !s_stats.ntp_synced) serial_log_diag("ntp sincronizado");
        s_stats.ntp_synced = ntp;
        s_stats.backlog = (uint32_t)s_count;

        // Heartbeat nao depende de NTP: o servidor carimba a chegada.
        if (wifi && s_hb_pending) post_heartbeat();

        if (s_count == 0 || !wifi || !ntp) {
            vTaskDelay(pdMS_TO_TICKS(IDLE_POLL_MS));
            continue;
        }

        if (post_batch()) {
            backoff = BACKOFF_MIN_MS;
        } else {
            s_stats.post_failures++;
            vTaskDelay(pdMS_TO_TICKS(backoff));
            backoff = (backoff * 2 > BACKOFF_MAX_MS) ? BACKOFF_MAX_MS : backoff * 2;
        }
    }
}

// ---------------------------------------------------------------------------
// API
// ---------------------------------------------------------------------------

void uplink_begin(const char *gateway_id) {
    strncpy(s_gateway_id, gateway_id, sizeof(s_gateway_id) - 1);
    s_gateway_id[sizeof(s_gateway_id) - 1] = '\0';
    s_boot_token = esp_random();
    s_queue = xQueueCreate(QUEUE_LEN, sizeof(queue_item_t));

    // URL do heartbeat derivada da de quadros: ".../frames" -> ".../heartbeat".
    // Um so endereco para configurar em wifi_secrets.h.
    const char *url = BACKEND_URL;
    const size_t len = strlen(url), suf = strlen("/frames");
    if (len > suf && strcmp(url + len - suf, "/frames") == 0 &&
        len - suf + strlen("/heartbeat") < sizeof(s_hb_url)) {
        memcpy(s_hb_url, url, len - suf);
        strcpy(s_hb_url + (len - suf), "/heartbeat");
        s_hb_enabled = true;
    } else {
        serial_log_diag("BACKEND_URL nao termina em /frames: heartbeat HTTP desligado");
    }

    // Nucleo 0: o mesmo do Wi-Fi/lwIP. O loop() do Arduino fica no nucleo 1.
    xTaskCreatePinnedToCore(uplink_task, "uplink", 8192, NULL, 1, NULL, 0);
    serial_log_diag("uplink iniciado gateway_id=%s boot=b%08lX backend=%s",
                    s_gateway_id, (unsigned long)s_boot_token, BACKEND_URL);
}

static bool enqueue_item(const queue_item_t &q) {
    if (s_queue == NULL) return false;
    // Espera zero: se a fila estiver cheia, o registro e descartado do caminho
    // HTTP e contado. O loop nunca bloqueia por causa da rede.
    if (xQueueSend(s_queue, &q, 0) != pdTRUE) {
        s_stats.dropped_queue++;
        return false;
    }
    s_stats.enqueued++;
    return true;
}

bool uplink_enqueue(const rx_record_t &r) {
    queue_item_t q = {};  // sem medidas de tempo
    q.rec = r;
    return enqueue_item(q);
}

bool uplink_enqueue_timed(const rx_record_t &r, const rx_timing_t &t) {
    queue_item_t q;
    q.rec = r;
    q.timing = t;
    return enqueue_item(q);
}

void uplink_note_link(uint32_t rx, uint32_t rejected_replay,
                      uint32_t rejected_auth, uint32_t rejected_crc) {
    s_link_rx = rx;
    s_link_replay = rejected_replay;
    s_link_auth = rejected_auth;
    s_link_crc = rejected_crc;
    s_hb_pending = true;
}

uplink_stats_t uplink_stats(void) {
    // Copia de campos volateis: leitura de diagnostico, coerencia aproximada basta.
    uplink_stats_t c;
    c.enqueued = s_stats.enqueued;   c.delivered = s_stats.delivered;
    c.dropped_queue = s_stats.dropped_queue; c.dropped_backlog = s_stats.dropped_backlog;
    c.post_failures = s_stats.post_failures; c.backlog = s_stats.backlog;
    c.wifi_up = s_stats.wifi_up;     c.ntp_synced = s_stats.ntp_synced;
    return c;
}
