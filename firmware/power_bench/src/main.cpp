// Bancada de medição de energia — percorre estados de consumo conhecidos.
//
// NÃO é firmware de operação. Roda numa placa só, sem receptor do outro lado:
// o que se mede é o consumo do próprio transmissor.
//
// AVISO: a antena IPEX precisa estar conectada. Os estados de TX transmitem de
// verdade, e transmitir sem antena degrada o PA do SX1262.
//
// ---------------------------------------------------------------------------
// Como medir
// ---------------------------------------------------------------------------
// Alimentar pelo conector de bateria (JST) com a fonte de bancada em 3,7 V, com
// o USB DESCONECTADO. Medir no JST e não no USB porque o caminho USB inclui o
// CP2102 e o circuito de carga, que não existem no cenário de implantação.
//
// Como não há serial durante a medição, cada estado se anuncia por N+1 pulsos
// curtos no pino marcador, que serve também de gatilho no osciloscópio. Conte
// os pulsos para saber em que estado a placa está.
//
// A atribuição é POR DIFERENÇA: não dá para isolar subsistemas fisicamente, mas
// a diferença entre dois estados que só divergem num ponto isola aquele ponto.
// Exemplos: (standby − sleep) = custo do rádio ocioso; (tx_sf7 − standby) =
// custo de transmitir; (ascon − baseline) = custo da cifragem.
//
// Detalhe metodológico que é fácil errar: os estados de rádio usam `delay()`
// (CPU no caminho ocioso do FreeRTOS) e os de criptografia são laços fechados
// com a CPU a 100%. Por isso existem DUAS linhas de base diferentes, e a do
// grupo de criptografia é o estado BASELINE_LOOP — um laço com exatamente a
// mesma estrutura e a mesma preparação de entrada, sem a chamada da cifra.
// Subtrair um estado de CPU ocupada de uma base de CPU ociosa daria um número
// que mistura consumo de cifra com consumo de CPU acordada.
//
// TODO(cripto): habilitar o estado ASCON quando a biblioteca do colega chegar.
//               Compilar com -D HAVE_ASCON.

#include <Arduino.h>
#include <string.h>

#include "board_config.h"
#include "protocol.h"
#include "radio_init.h"

#include "mbedtls/aes.h"
#include "mbedtls/gcm.h"

#ifdef HAVE_ASCON
#include <ASCON.h>
#endif

// ---------------------------------------------------------------------------
// Configuração da bancada
// ---------------------------------------------------------------------------

// Quanto tempo cada estado de rádio é mantido. Precisa ser bem maior que o
// tempo de acomodação do amperímetro da fonte de bancada (tipicamente < 1 s).
static constexpr uint32_t STATE_MS = 10000;

// Repetições nos estados de criptografia. Uma cifragem dura microssegundos e é
// impossível de capturar isoladamente; repetindo N vezes a operação passa a
// durar segundos e a leitura lenta da fonte de bancada basta.
//
// N é FIXO e conhecido (e não "rode por 10 s e conte"), porque sem serial não
// haveria como reportar a contagem. A energia por operação sai de:
//     (I_estado − I_baseline) × V × t_estado / CRYPTO_ITERATIONS
static constexpr uint32_t CRYPTO_ITERATIONS = 100000;

// Pino marcador de estado. Livre no header da V3.
// CONFERIR na serigrafia da placa antes de ligar o osciloscópio.
static constexpr int8_t PIN_STATE_MARKER = 2;

static constexpr uint16_t MARKER_PULSE_US = 200;
static constexpr uint16_t MARKER_GAP_US   = 800;

// ---------------------------------------------------------------------------

enum BenchState : uint8_t {
    ST_RADIO_SLEEP = 0,   // 1 pulso  — CPU ociosa, rádio dormindo
    ST_RADIO_STANDBY,     // 2 pulsos — CPU ociosa, rádio em standby
    ST_RADIO_RX,          // 3 pulsos — recepção contínua
    ST_TX_SF7,            // 4 pulsos — TX contínuo, SF7
    ST_TX_SF12,           // 5 pulsos — TX contínuo, SF12
    ST_ASCON,             // 6 pulsos — laço de Ascon-128a
    ST_AES_GCM,           // 7 pulsos — laço de AES-GCM
    ST_AES_CTR,           // 8 pulsos — laço de AES-CTR
    ST_BASELINE_LOOP,     // 9 pulsos — laço vazio: base do grupo de cripto
    ST_COUNT
};

static const char *STATE_NAMES[ST_COUNT] = {
    "radio_sleep", "radio_standby", "radio_rx", "tx_sf7", "tx_sf12",
    "ascon", "aes_gcm", "aes_ctr", "baseline_loop",
};

static SX1262 radio = new Module(PIN_LORA_NSS, PIN_LORA_DIO1,
                                 PIN_LORA_RST, PIN_LORA_BUSY, lora_spi());

static bool radio_ready = false;

// Buffers de criptografia. Estáticos para que a alocação não entre na medição.
static uint8_t key[16];
static uint8_t iv[12];
static uint8_t plaintext[16];
static uint8_t aes_out[16];
static uint8_t aes_tag[16];

#ifdef HAVE_ASCON
static uint8_t ascon_nonce[ASCON128_NONCE_SIZE];
static uint8_t ascon_out[16 + ASCON128_TAG_SIZE];
#endif

// ---------------------------------------------------------------------------
// Saída de diagnóstico — só existe na variante de depuração
// ---------------------------------------------------------------------------

#ifdef POWER_BENCH_SERIAL
#define BENCH_LOG(...) Serial.printf(__VA_ARGS__)
#else
#define BENCH_LOG(...) ((void)0)
#endif

// ---------------------------------------------------------------------------
// Marcador
// ---------------------------------------------------------------------------

// Anuncia o estado com (índice + 1) pulsos. Os pulsos são curtos o bastante
// para não contaminar a média do estado que vem em seguida: 9 pulsos de 200 us
// somam 1,8 ms contra 10 s de estado, ou 0,018%.
static void mark_state(uint8_t index) {
    for (uint8_t i = 0; i <= index; i++) {
        digitalWrite(PIN_STATE_MARKER, HIGH);
        delayMicroseconds(MARKER_PULSE_US);
        digitalWrite(PIN_STATE_MARKER, LOW);
        delayMicroseconds(MARKER_GAP_US);
    }
}

// ---------------------------------------------------------------------------
// Preparação de entrada — idêntica em todos os estados de criptografia
// ---------------------------------------------------------------------------
//
// Entra tanto nos estados de cifra quanto no BASELINE_LOOP. É isso que faz a
// subtração isolar a cifra em si, e não a cifra mais o custo de montar a
// entrada.
static inline void vary_inputs(uint32_t i) {
    key[0]       = (uint8_t)i;
    iv[0]        = (uint8_t)(i >> 8);
    plaintext[0] = (uint8_t)(i >> 16);
}

// ---------------------------------------------------------------------------
// Estados de criptografia
// ---------------------------------------------------------------------------
//
// setkey fica DENTRO do laço em todos eles. O Ascon recebe a chave a cada
// chamada e paga a inicialização completa; deixar o setkey do AES fora do laço
// compararia coisas diferentes. Mesmo raciocínio da revisão em
// docs/revisao-aes-hardware-check.md.

static void run_baseline_loop(void) {
    for (uint32_t i = 0; i < CRYPTO_ITERATIONS; i++) {
        vary_inputs(i);
        // Nada além da preparação de entrada: esta é a linha de base.
        __asm__ __volatile__("" ::: "memory");
    }
}

static void run_aes_gcm_loop(void) {
    for (uint32_t i = 0; i < CRYPTO_ITERATIONS; i++) {
        vary_inputs(i);
        mbedtls_gcm_context ctx;
        mbedtls_gcm_init(&ctx);
        mbedtls_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key, 128);
        mbedtls_gcm_crypt_and_tag(&ctx, MBEDTLS_GCM_ENCRYPT, sizeof(plaintext),
                                  iv, sizeof(iv), NULL, 0,
                                  plaintext, aes_out, sizeof(aes_tag), aes_tag);
        mbedtls_gcm_free(&ctx);
    }
}

static void run_aes_ctr_loop(void) {
    for (uint32_t i = 0; i < CRYPTO_ITERATIONS; i++) {
        vary_inputs(i);
        uint8_t counter[16];
        uint8_t stream[16];
        size_t  offset = 0;
        memcpy(counter, iv, sizeof(iv));
        memset(counter + sizeof(iv), 0, sizeof(counter) - sizeof(iv));
        memset(stream, 0, sizeof(stream));

        mbedtls_aes_context ctx;
        mbedtls_aes_init(&ctx);
        mbedtls_aes_setkey_enc(&ctx, key, 128);
        mbedtls_aes_crypt_ctr(&ctx, sizeof(plaintext), &offset, counter, stream,
                              plaintext, aes_out);
        mbedtls_aes_free(&ctx);
    }
}

static void run_ascon_loop(void) {
#ifdef HAVE_ASCON
    size_t out_len = 0;
    for (uint32_t i = 0; i < CRYPTO_ITERATIONS; i++) {
        vary_inputs(i);
        ascon128a_aead_encrypt(ascon_out, &out_len, plaintext, sizeof(plaintext),
                               NULL, 0, ascon_nonce, key);
    }
#else
    // Sem a biblioteca, este estado não existe. Marcar o tempo de qualquer
    // forma manteria o número de pulsos coerente, mas mediria a coisa errada —
    // pior que não medir. Sai imediatamente.
    BENCH_LOG("# ascon INDISPONIVEL (compilar com -D HAVE_ASCON)\n");
#endif
}

// ---------------------------------------------------------------------------
// Estados de rádio
// ---------------------------------------------------------------------------

// Espera ocupando a CPU do mesmo jeito em todos os estados de rádio. Usa
// delay(), que é o caminho ocioso do FreeRTOS — o mesmo que o firmware do nó
// exercita hoje. O que importa não é qual modo de ociosidade, e sim que seja o
// MESMO nos três estados, para que a diferença entre eles isole o rádio.
static void hold_idle(uint32_t ms) {
    const uint32_t deadline = millis() + ms;
    while ((int32_t)(millis() - deadline) < 0) {
        delay(10);
    }
}

// Transmite de volta para trás durante ms. Devolve quantos quadros saíram, para
// que a variante de depuração possa calibrar a conta de energia por quadro.
static uint32_t hold_tx(uint32_t ms, uint8_t sf) {
    radio.setSpreadingFactor(sf);

    node_payload_t p = {};
    p.version = PAYLOAD_VERSION;
    p.dev_id  = NODE_DEV_ID;

    uint8_t wire[FRAME_WIRE_LEN] = {};  // tamanho REAL do quadro v2 (26 B)
    uint32_t frames = 0;

    const uint32_t deadline = millis() + ms;
    while ((int32_t)(millis() - deadline) < 0) {
        p.fcnt = frames;
        memcpy(wire, &p, sizeof(p));
        if (radio.transmit(wire, sizeof(wire)) == RADIOLIB_ERR_NONE) {
            frames++;
        }
    }

    radio.setSpreadingFactor(RADIO_SF);  // devolve ao SF do contrato
    return frames;
}

// ---------------------------------------------------------------------------

static void run_state(BenchState st) {
    mark_state((uint8_t)st);

    const uint32_t t0 = millis();
    uint32_t frames = 0;

    switch (st) {
        case ST_RADIO_SLEEP:   radio.sleep();        hold_idle(STATE_MS); break;
        case ST_RADIO_STANDBY: radio.standby();      hold_idle(STATE_MS); break;
        case ST_RADIO_RX:      radio.startReceive(); hold_idle(STATE_MS); break;

        case ST_TX_SF7:  frames = hold_tx(STATE_MS, 7);  break;
        case ST_TX_SF12: frames = hold_tx(STATE_MS, 12); break;

        case ST_ASCON:         run_ascon_loop();    break;
        case ST_AES_GCM:       run_aes_gcm_loop();  break;
        case ST_AES_CTR:       run_aes_ctr_loop();  break;
        case ST_BASELINE_LOOP: run_baseline_loop(); break;

        default: break;
    }

    const uint32_t elapsed = millis() - t0;

    if (st == ST_TX_SF7 || st == ST_TX_SF12) {
        BENCH_LOG("# %-14s %5lu ms  %lu quadros  (%.1f ms/quadro)\n",
                  STATE_NAMES[st], (unsigned long)elapsed, (unsigned long)frames,
                  frames ? (float)elapsed / frames : 0.0f);
    } else if (st >= ST_ASCON && st <= ST_BASELINE_LOOP) {
        BENCH_LOG("# %-14s %5lu ms  %lu iteracoes  (%.2f us/op)\n",
                  STATE_NAMES[st], (unsigned long)elapsed,
                  (unsigned long)CRYPTO_ITERATIONS,
                  elapsed * 1000.0f / CRYPTO_ITERATIONS);
    } else {
        BENCH_LOG("# %-14s %5lu ms\n", STATE_NAMES[st], (unsigned long)elapsed);
    }
}

void setup() {
#ifdef POWER_BENCH_SERIAL
    Serial.begin(115200);
    const uint32_t deadline = millis() + 2000;
    while (!Serial && millis() < deadline) {
        delay(10);
    }
    Serial.println();
    Serial.println(F("# === bancada de energia (VARIANTE DE DEPURACAO) ==="));
    Serial.println(F("# a serial consome e o USB altera a alimentacao:"));
    Serial.println(F("# NAO usar esta variante para medir."));
#endif

    // Tudo que consome e não faz parte da medição fica desligado.
    pinMode(PIN_LED_WHITE, OUTPUT);
    digitalWrite(PIN_LED_WHITE, LOW);

    // Vext é ATIVO EM LOW: HIGH desliga o trilho dos periféricos (OLED).
    pinMode(PIN_VEXT_CTRL, OUTPUT);
    digitalWrite(PIN_VEXT_CTRL, HIGH);

    pinMode(PIN_STATE_MARKER, OUTPUT);
    digitalWrite(PIN_STATE_MARKER, LOW);

    const int16_t state = radio_setup(radio);
    radio_ready = (state == RADIOLIB_ERR_NONE);

#ifdef POWER_BENCH_SERIAL
    radio_report(state);
#endif

    if (!radio_ready) {
        // Sem rádio os estados 1 a 5 medem outra coisa. Sinaliza com um trem
        // contínuo de pulsos, distinguível de qualquer marcador de estado.
        while (true) {
            digitalWrite(PIN_STATE_MARKER, HIGH);
            delay(50);
            digitalWrite(PIN_STATE_MARKER, LOW);
            delay(50);
        }
    }
}

void loop() {
    for (uint8_t st = 0; st < ST_COUNT; st++) {
        run_state((BenchState)st);
    }
    BENCH_LOG("# --- ciclo completo ---\n");
}
