/*
 * AES_HardwareCheck (revisado) -- o GCM e acelerado por hardware NESTE chip?
 *
 * Revisao do sketch original. Mudancas em relacao a ele:
 *
 *   [A] O item [1] passa a distinguir TRES estados por macro: DEFINIDA(1),
 *       DEFINIDA(0) e AUSENTE. No original havia so dois, e macro ausente era
 *       tratada como negativa -- um falso negativo. Concretamente:
 *       SOC_AES_SUPPORT_GCM NAO EXISTE no soc_caps.h do esp32 nem do esp32s3 no
 *       ESP-IDF 4.4 (so no do esp32s2). Com dois estados, o sketch imprimia
 *       "acelerador SEM suporte a GCM" nos dois chips e parecia confirmar a tese
 *       pelo motivo errado.
 *
 *   [B] MBEDTLS_GCM_ALT deixou de ser apresentada como indicio de hardware. No
 *       esp_config.h ela e definida apenas por CONFIG_MBEDTLS_HARDWARE_AES:
 *           #ifdef CONFIG_MBEDTLS_HARDWARE_AES
 *           #define MBEDTLS_GCM_ALT
 *           #endif
 *       Ela nao diz nada sobre o GHASH. O port do ESP em chip sem GHASH
 *       acelerado faz AES por hardware E GHASH em software -- ou seja, GCM_ALT
 *       definida e COMPATIVEL com a tese do texto, nao contraria a ela.
 *
 *   [C] O chip alvo e reportado com destaque e comparado com o chip sobre o qual
 *       a afirmacao e feita. Medir S3 e afirmar sobre ESP32 classico nao vale.
 *
 *   [D] setkey passou para DENTRO da regiao medida no AES-CTR e no AES-GCM. O
 *       Ascon recebe a chave a cada chamada e paga a inicializacao completa; o
 *       AES pagava setkey uma unica vez, fora do loop. Como o isolamento do
 *       GHASH usa custo MARGINAL, isso cancelava e nao afetava a conclusao -- mas
 *       distorcia os numeros ABSOLUTOS exibidos lado a lado, que alimentam o
 *       comparativo da Secao 5.2.4.
 *
 *   [E] O ponto de 32 B, que ja era medido e so impresso, agora testa
 *       LINEARIDADE: (f32-f16) deve bater com (f64-f32)/2. O AES do ESP tem
 *       limiar de DMA; se 16 B e 64 B cairem em caminhos diferentes, a
 *       inclinacao (f64-f16)/3 mede a troca de caminho, nao custo por bloco, e o
 *       valor do GHASH sai contaminado.
 *
 *   [F] Limiares da conclusao ajustados. O original chamava de "milhares" tudo
 *       acima de 500 ciclos. Agora ha uma faixa intermediaria explicitamente
 *       marcada como inconclusiva.
 *
 * Metodologia de tempo mantida da Secao 3.4.3: minimo de ciclos (piso livre de
 * interrupcao). Nao se desabilitam interrupcoes porque o driver de AES por
 * hardware adquire um mutex, proibido dentro de secao critica.
 */

/* Necessario como .cpp no PlatformIO. Como .ino no Arduino IDE o preprocessador
 * insere este include sozinho -- por isso o sketch original nao precisava dele. */
#include <Arduino.h>

#include <ASCON.h>
#include "mbedtls/aes.h"
#include "mbedtls/gcm.h"
#include <string.h>
#include <math.h>

#if defined(__has_include)
#  if __has_include("soc/soc_caps.h")
#    include "soc/soc_caps.h"
#    define HAVE_SOC_CAPS 1
#  endif
#endif

#define MAX_PLAINTEXT 64
#define ITERATIONS    2000
#define WARMUP        16

/* Chip sobre o qual a afirmacao da Secao 5.2.4 e feita. Se o build nao for para
 * ele, o sketch avisa em vez de deixar o leitor supor. */
#define CLAIM_TARGET "esp32"

static uint8_t key[ASCON128_KEY_SIZE];
static uint8_t nonce[ASCON128_NONCE_SIZE];
static uint8_t initializationVector[12];
static uint8_t plaintext[MAX_PLAINTEXT];
static uint8_t ciphertext[MAX_PLAINTEXT + ASCON128_TAG_SIZE];
static uint8_t aesCiphertext[MAX_PLAINTEXT];
static uint8_t aesTag[16];

static uint32_t cpuMhzAtStart = 0;

/* ------------------------------------------------------------------ */
/* Entradas variaveis                                                  */
/* ------------------------------------------------------------------ */

static void fillVarying(uint8_t *buffer, size_t length, int iteration,
                        uint8_t perIterationStep, uint8_t perByteStep, uint8_t offset)
{
  for (size_t index = 0; index < length; index++) {
    buffer[index] = (uint8_t)(iteration * perIterationStep + index * perByteStep + offset);
  }
}

static void varyInputs(int iteration, size_t messageLength)
{
  fillVarying(key,                  ASCON128_KEY_SIZE,            iteration, 31, 7, 1);
  fillVarying(nonce,                ASCON128_NONCE_SIZE,          iteration, 17, 3, 0);
  fillVarying(initializationVector, sizeof(initializationVector), iteration, 19, 5, 0);
  fillVarying(plaintext,            messageLength,                iteration, 13, 5, 0);
}

static double cyclesToMicroseconds(double cycles)
{
  return cycles / (double) cpuMhzAtStart;
}

/* ------------------------------------------------------------------ */
/* [1] Capacidade declarada -- agora com tres estados                  */
/* ------------------------------------------------------------------ */

typedef enum {
  MACRO_TRUE,      /* definida e diferente de zero */
  MACRO_ZERO,      /* definida como zero */
  MACRO_ABSENT,    /* nao definida -- INCONCLUSIVO, nao negativo */
  MACRO_NO_HEADER  /* o header que a forneceria nao foi encontrado */
} MacroState;

static bool anyInconclusive = false;

static void reportMacro(const char *name, MacroState state, const char *note)
{
  const char *text;

  switch (state) {
    case MACRO_TRUE:      text = "DEFINIDA (1)"; break;
    case MACRO_ZERO:      text = "DEFINIDA (0)"; break;
    case MACRO_ABSENT:    text = "AUSENTE -> INCONCLUSIVO"; break;
    default:              text = "HEADER AUSENTE -> INCONCLUSIVO"; break;
  }

  if (state == MACRO_ABSENT || state == MACRO_NO_HEADER) {
    anyInconclusive = true;
  }

  Serial.printf("  %-32s %s", name, text);
  if (note != NULL) {
    Serial.printf("\n      %s", note);
  }
  Serial.println();
}

/* Macros com valor: dao para testar com #if. */
#if !defined(HAVE_SOC_CAPS)
#  define STATE_SOC_GCM MACRO_NO_HEADER
#elif !defined(SOC_AES_SUPPORT_GCM)
#  define STATE_SOC_GCM MACRO_ABSENT
#elif SOC_AES_SUPPORT_GCM
#  define STATE_SOC_GCM MACRO_TRUE
#else
#  define STATE_SOC_GCM MACRO_ZERO
#endif

#if !defined(HAVE_SOC_CAPS)
#  define STATE_SOC_DMA MACRO_NO_HEADER
#elif !defined(SOC_AES_SUPPORT_DMA)
#  define STATE_SOC_DMA MACRO_ABSENT
#elif SOC_AES_SUPPORT_DMA
#  define STATE_SOC_DMA MACRO_TRUE
#else
#  define STATE_SOC_DMA MACRO_ZERO
#endif

#if !defined(CONFIG_MBEDTLS_HARDWARE_AES)
#  define STATE_HW_AES MACRO_ABSENT
#elif CONFIG_MBEDTLS_HARDWARE_AES
#  define STATE_HW_AES MACRO_TRUE
#else
#  define STATE_HW_AES MACRO_ZERO
#endif

#if !defined(CONFIG_MBEDTLS_HARDWARE_GCM)
#  define STATE_HW_GCM MACRO_ABSENT
#elif CONFIG_MBEDTLS_HARDWARE_GCM
#  define STATE_HW_GCM MACRO_TRUE
#else
#  define STATE_HW_GCM MACRO_ZERO
#endif

/* MBEDTLS_*_ALT sao flags SEM valor: `#if MBEDTLS_AES_ALT` seria erro de
 * sintaxe. Para elas so existe definida / nao definida, e isso ja e a semantica
 * correta -- nao ha estado "definida como zero" a distinguir. */
#ifdef MBEDTLS_AES_ALT
#  define STATE_AES_ALT MACRO_TRUE
#else
#  define STATE_AES_ALT MACRO_ZERO
#endif

#ifdef MBEDTLS_GCM_ALT
#  define STATE_GCM_ALT MACRO_TRUE
#else
#  define STATE_GCM_ALT MACRO_ZERO
#endif

/* ------------------------------------------------------------------ */
/* [2] Medicao                                                         */
/* ------------------------------------------------------------------ */

static uint32_t floorAscon(size_t messageLength, int iterations)
{
  size_t ciphertextLength = 0;
  uint32_t minCycles = 0xFFFFFFFFu;

  for (int iteration = 0; iteration < iterations + WARMUP; iteration++) {
    varyInputs(iteration, messageLength);

    uint32_t startCycles = ESP.getCycleCount();
    ascon128a_aead_encrypt(ciphertext, &ciphertextLength, plaintext, messageLength,
                           NULL, 0, nonce, key);
    uint32_t endCycles = ESP.getCycleCount();

    uint32_t cycles = endCycles - startCycles;
    if (iteration >= WARMUP && cycles < minCycles) {
      minCycles = cycles;
    }
  }

  return minCycles;
}

/* AES-CTR: so a cifra AES (acelerador), sem autenticacao.
 * setkey DENTRO da medicao -- ver [D] no cabecalho. */
static uint32_t floorAesCtr(size_t messageLength, int iterations)
{
  uint32_t minCycles = 0xFFFFFFFFu;

  for (int iteration = 0; iteration < iterations + WARMUP; iteration++) {
    varyInputs(iteration, messageLength);

    /* Preparacao de buffers fora da regiao medida: nao faz parte da cifra. */
    uint8_t nonceCounter[16];
    uint8_t streamBlock[16];
    size_t  nonceOffset = 0;

    memcpy(nonceCounter, initializationVector, 12);
    memset(nonceCounter + 12, 0, 4);
    memset(streamBlock, 0, sizeof(streamBlock));

    mbedtls_aes_context aesContext;
    mbedtls_aes_init(&aesContext);

    uint32_t startCycles = ESP.getCycleCount();
    int rc1 = mbedtls_aes_setkey_enc(&aesContext, key, 128);
    int rc2 = mbedtls_aes_crypt_ctr(&aesContext, messageLength, &nonceOffset,
                                    nonceCounter, streamBlock, plaintext, aesCiphertext);
    uint32_t endCycles = ESP.getCycleCount();

    mbedtls_aes_free(&aesContext);

    if (rc1 != 0 || rc2 != 0) {
      Serial.printf("  ERRO AES-CTR: setkey=%d crypt=%d\n", rc1, rc2);
      return 0;
    }

    uint32_t cycles = endCycles - startCycles;
    if (iteration >= WARMUP && cycles < minCycles) {
      minCycles = cycles;
    }
  }

  return minCycles;
}

/* AES-GCM: a mesma cifra AES + o GHASH. */
static uint32_t floorAesGcm(size_t messageLength, int iterations)
{
  uint32_t minCycles = 0xFFFFFFFFu;

  for (int iteration = 0; iteration < iterations + WARMUP; iteration++) {
    varyInputs(iteration, messageLength);

    mbedtls_gcm_context gcmContext;
    mbedtls_gcm_init(&gcmContext);

    uint32_t startCycles = ESP.getCycleCount();
    int rc1 = mbedtls_gcm_setkey(&gcmContext, MBEDTLS_CIPHER_ID_AES, key, 128);
    int rc2 = mbedtls_gcm_crypt_and_tag(&gcmContext, MBEDTLS_GCM_ENCRYPT, messageLength,
                                        initializationVector, 12, NULL, 0,
                                        plaintext, aesCiphertext, 16, aesTag);
    uint32_t endCycles = ESP.getCycleCount();

    mbedtls_gcm_free(&gcmContext);

    if (rc1 != 0 || rc2 != 0) {
      Serial.printf("  ERRO AES-GCM: setkey=%d crypt=%d\n", rc1, rc2);
      return 0;
    }

    uint32_t cycles = endCycles - startCycles;
    if (iteration >= WARMUP && cycles < minCycles) {
      minCycles = cycles;
    }
  }

  return minCycles;
}

/* ------------------------------------------------------------------ */
/* Custo marginal e linearidade                                        */
/* ------------------------------------------------------------------ */

static double marginalPerBlock(uint32_t floor16, uint32_t floor64)
{
  return ((double) floor64 - (double) floor16) / 3.0;
}

/* (f32-f16) e (f64-f32)/2 estimam a MESMA grandeza: custo de um bloco. Se
 * divergirem muito, o custo nao e linear no tamanho -- tipicamente porque um
 * dos tamanhos cruzou o limiar de DMA do acelerador -- e a inclinacao
 * (f64-f16)/3 deixa de significar "custo por bloco". */
static bool reportLinearity(const char *label, uint32_t f16, uint32_t f32, uint32_t f64)
{
  double lower = (double) f32 - (double) f16;
  double upper = ((double) f64 - (double) f32) / 2.0;
  double scale = fmax(fabs(lower), fabs(upper));
  double rel   = (scale > 0.0) ? fabs(lower - upper) / scale : 0.0;

  bool ok = (rel <= 0.25);

  Serial.printf("  %-26s 16->32: %8.1f | 32->64: %8.1f | divergencia %5.1f%%  %s\n",
                label, lower, upper, rel * 100.0,
                ok ? "linear" : "<== NAO LINEAR");

  return ok;
}

static void printPath(const char *label, uint32_t floor16, uint32_t floor32, uint32_t floor64)
{
  Serial.printf("  %-26s 16 B %8u | 32 B %8u | 64 B %8u | por bloco %8.1f ciclos\n",
                label, floor16, floor32, floor64,
                marginalPerBlock(floor16, floor64));
}

/* ------------------------------------------------------------------ */

void setup()
{
  Serial.begin(115200);
  delay(300);

  cpuMhzAtStart = getCpuFrequencyMhz();

  Serial.println();
  Serial.println("=== Verificacao: o GCM e acelerado por hardware neste ESP32? ===");
  Serial.printf("CPU: %u MHz | nucleo: %d\n", cpuMhzAtStart, (int) xPortGetCoreID());
  Serial.println("  (ESP.getCycleCount() le o CCOUNT do nucleo atual; esta medicao");
  Serial.println("   so e valida porque o loopTask do Arduino roda fixado num nucleo)");

  /* ---- Chip alvo ---- */
#ifdef CONFIG_IDF_TARGET
  const char *target = CONFIG_IDF_TARGET;
#else
  const char *target = "desconhecido";
#endif

  Serial.printf("\nChip deste build: %s\n", target);
  Serial.printf("Chip da afirmacao da Secao 5.2.4: %s\n", CLAIM_TARGET);

  if (strcmp(target, CLAIM_TARGET) != 0) {
    Serial.println();
    Serial.println("  *** ATENCAO ***");
    Serial.println("  Este build NAO e para o chip sobre o qual a afirmacao e feita.");
    Serial.println("  Os numeros abaixo descrevem OUTRO acelerador AES e nao");
    Serial.println("  verificam nem refutam a afirmacao do texto.");
  }

  /* ---- [1] Capacidade declarada ---- */
  Serial.println();
  Serial.println("[1] Capacidade declarada pelo SDK (macros de compilacao)");

#ifndef HAVE_SOC_CAPS
  Serial.println("  soc/soc_caps.h NAO encontrado");
#endif

  reportMacro("SOC_AES_SUPPORT_GCM", STATE_SOC_GCM,
              "ausente nao significa 'sem suporte': a macro so passa a existir "
              "para mais chips a partir do IDF 5.x");
  reportMacro("SOC_AES_SUPPORT_DMA", STATE_SOC_DMA, NULL);
  reportMacro("CONFIG_MBEDTLS_HARDWARE_AES", STATE_HW_AES, "bloco AES pelo hardware");
  reportMacro("CONFIG_MBEDTLS_HARDWARE_GCM", STATE_HW_GCM, NULL);
  reportMacro("MBEDTLS_AES_ALT", STATE_AES_ALT,
              "AES do mbedTLS substituido pelo port do ESP");
  reportMacro("MBEDTLS_GCM_ALT", STATE_GCM_ALT,
              "NAO indica GCM em hardware: e definida apenas por "
              "CONFIG_MBEDTLS_HARDWARE_AES. O port do ESP faz AES em hardware "
              "e GHASH em software em chip sem GHASH acelerado");

  Serial.println();
  if (anyInconclusive) {
    Serial.println("  => Item [1] INCONCLUSIVO: ha macro ausente. Ausencia de macro nao");
    Serial.println("     e evidencia de ausencia de capacidade. Decida pelo item [2].");
  } else {
    Serial.println("  => Item [1] conclusivo pelas macros acima.");
  }

  /* ---- [2] Medicao ---- */
  Serial.println();
  Serial.println("[2] Evidencia empirica (custo marginal por bloco de 16 B)");
  Serial.printf("  Medindo... piso de ciclos, %d medidas por ponto\n", ITERATIONS);

  uint32_t asconFloor16 = floorAscon(16, ITERATIONS);
  uint32_t asconFloor32 = floorAscon(32, ITERATIONS);
  uint32_t asconFloor64 = floorAscon(64, ITERATIONS);

  uint32_t ctrFloor16 = floorAesCtr(16, ITERATIONS);
  uint32_t ctrFloor32 = floorAesCtr(32, ITERATIONS);
  uint32_t ctrFloor64 = floorAesCtr(64, ITERATIONS);

  uint32_t gcmFloor16 = floorAesGcm(16, ITERATIONS);
  uint32_t gcmFloor32 = floorAesGcm(32, ITERATIONS);
  uint32_t gcmFloor64 = floorAesGcm(64, ITERATIONS);

  Serial.println();
  Serial.println("  Pisos (setkey INCLUIDO na medicao nos tres caminhos):");
  printPath("AES-CTR (so cifra AES)", ctrFloor16, ctrFloor32, ctrFloor64);
  printPath("AES-GCM (cifra + GHASH)", gcmFloor16, gcmFloor32, gcmFloor64);
  printPath("Ascon-128a (software)", asconFloor16, asconFloor32, asconFloor64);

  Serial.println();
  Serial.println("  Linearidade (o custo por bloco e constante no tamanho?):");
  bool linCtr = reportLinearity("AES-CTR", ctrFloor16, ctrFloor32, ctrFloor64);
  bool linGcm = reportLinearity("AES-GCM", gcmFloor16, gcmFloor32, gcmFloor64);
  reportLinearity("Ascon-128a", asconFloor16, asconFloor32, asconFloor64);

  double ctrPerBlock   = marginalPerBlock(ctrFloor16, ctrFloor64);
  double gcmPerBlock   = marginalPerBlock(gcmFloor16, gcmFloor64);
  double ghashPerBlock = gcmPerBlock - ctrPerBlock;

  Serial.println();
  Serial.printf("  Custo do GHASH por bloco (GCM - CTR): %.1f ciclos (~%.2f us)\n",
                ghashPerBlock, cyclesToMicroseconds(ghashPerBlock));

  if (ctrPerBlock > 0.0) {
    Serial.printf("  Proporcao GHASH / cifra AES: %.2fx\n", ghashPerBlock / ctrPerBlock);
  }

  /* ---- Conclusao ---- */
  Serial.println();
  Serial.println("--- Conclusao ---");

  if (!linCtr || !linGcm) {
    Serial.println("  O custo NAO e linear no tamanho em pelo menos um caminho.");
    Serial.println("  A inclinacao (64B-16B)/3 nao mede custo por bloco nesse caso --");
    Serial.println("  provavelmente um dos tamanhos cruzou o limiar de DMA do acelerador.");
    Serial.println("  => resultado NAO confiavel; medir com tamanhos maiores e iguais de caminho.");
  }
  else if (ghashPerBlock < 0.0) {
    Serial.println("  Valor negativo: o caminho CTR saiu mais caro que o GCM.");
    Serial.println("  => verifique a medicao antes de concluir qualquer coisa.");
  }
  else if (ghashPerBlock < 50.0) {
    Serial.println("  O GHASH custa poucas dezenas de ciclos por bloco -- compativel com");
    Serial.println("  autenticacao acelerada por HARDWARE.");
    Serial.println("  => neste chip, a afirmacao do texto NAO se sustenta.");
  }
  else if (ghashPerBlock < 400.0) {
    Serial.println("  Faixa intermediaria: nem 'poucas dezenas' (hardware) nem a ordem de");
    Serial.println("  grandeza de uma multiplicacao em GF(2^128) por tabelas em software.");
    Serial.println("  => INCONCLUSIVO. Reportar o numero bruto, nao um veredito.");
  }
  else {
    Serial.println("  O GHASH custa centenas a milhares de ciclos por bloco -- ordem de");
    Serial.println("  grandeza de uma multiplicacao em GF(2^128) por tabelas, em SOFTWARE.");
    Serial.println("  => confirma: o GCM NAO e totalmente acelerado por hardware aqui.");
  }

  if (strcmp(target, CLAIM_TARGET) != 0) {
    Serial.println();
    Serial.printf("  LEMBRETE: isto foi medido em %s, e a afirmacao e sobre %s.\n",
                  target, CLAIM_TARGET);
  }
}

void loop()
{
  delay(1000);
}
