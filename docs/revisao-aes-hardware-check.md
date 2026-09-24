# Revisão — `AES_HardwareCheck`

**Assunto:** verificação da afirmação da Seção 5.2.4 de que "no ESP32 clássico o
GCM não é totalmente acelerado por hardware: só o bloco AES; o GHASH roda em
software".

**Revisado por:** frente de infraestrutura
**Data:** 25/08/2026

**Ambiente de verificação.** As macros foram conferidas contra o SDK realmente
instalado no projeto de infraestrutura, não contra documentação:

| Componente | Versão |
|---|---|
| `platform espressif32` | 7.0.1 |
| `framework-arduinoespressif32` | 3.20017.241212 (Arduino core 2.0.17, ESP-IDF 4.4.x) |
| Placas | Heltec WiFi LoRa 32 V3 — **ESP32-S3**FN8 |

---

## Resumo

A ideia central do sketch é boa: atacar a questão por dois caminhos
independentes, e usar o custo **marginal** entre 16/32/64 B para cancelar o
overhead fixo de cada API. Essa é a decisão metodológica certa, e é o que dá
força ao item [2].

O problema está concentrado no item [1] e numa premissa de hardware.

| # | Achado | Severidade |
|---|---|---|
| 1 | O sketch roda em ESP32-S3, mas a afirmação é sobre ESP32 clássico | **Bloqueante** |
| 2 | Item [1] inerte: as macros dão resposta idêntica nos dois chips | **Bloqueante** |
| 3 | `MBEDTLS_GCM_ALT` não significa o que a nota afirma | **Alta** |
| 4 | Assimetria de medição penaliza o Ascon nos números absolutos | Média |
| 5 | O ponto de 32 B é medido mas não usado para verificar linearidade | Baixa |
| 6 | Diversos menores | Baixa |

Vale dizer de saída: **a tese do texto provavelmente está correta.** O
`soc_caps.h` do ESP32 clássico lista apenas AES-128/192/256, sem GCM e sem DMA,
enquanto o do ESP32-S2 define `SOC_AES_SUPPORT_GCM`. O problema não é a
afirmação — é que este sketch, neste chip, não a comprova.

---

## 1. Premissa: o chip medido não é o chip da afirmação — *bloqueante*

A afirmação é sobre **o ESP32 clássico**. As placas do projeto são **ESP32-S3**.
São aceleradores AES diferentes: o clássico não tem sequer DMA para AES, o S3
tem (`SOC_AES_SUPPORT_DMA (1)` no `soc_caps.h` do S3, ausente no do clássico).

Rodar o sketch na Heltec V3 não verifica nem refuta uma afirmação sobre o ESP32
clássico — mede outro silício. Qualquer número que saia dali é sobre o S3.

**Duas saídas, ambas válidas:** rodar num ESP32 clássico de verdade, ou passar o
texto a falar do S3. O que não funciona é medir um e afirmar sobre o outro.

---

## 2. O item [1] está inerte — *bloqueante*

As três macros que deveriam distinguir os chips não distinguem nada nesta versão
do IDF.

### `SOC_AES_SUPPORT_GCM` não existe para esp32 nem para esp32s3

Busca no SDK inteiro pelos arquivos que contêm a macro:

```
tools/sdk/esp32/include/hal/include/hal/aes_hal.h
tools/sdk/esp32c3/include/hal/include/hal/aes_hal.h
tools/sdk/esp32s2/include/hal/include/hal/aes_hal.h
tools/sdk/esp32s2/include/soc/esp32s2/include/soc/soc_caps.h   <-- unico que DEFINE
tools/sdk/esp32s3/include/hal/include/hal/aes_hal.h
```

Os `aes_hal.h` apenas **consomem** a macro com `#if`. O único arquivo que a
**define** é o `soc_caps.h` do **esp32s2**. Nem o esp32 nem o esp32s3 a definem
nesta versão do IDF.

O `soc_caps.h` do ESP32 clássico, na íntegra da seção AES:

```c
/*-------------------------- AES CAPS ---------------------------------------*/
#define SOC_AES_SUPPORT_AES_128 (1)
#define SOC_AES_SUPPORT_AES_192 (1)
#define SOC_AES_SUPPORT_AES_256 (1)
#define SOC_FLASH_ENCRYPTED_XTS_AES_BLOCK_MAX   (32)
```

Ou seja: `#ifdef SOC_AES_SUPPORT_GCM` sai **"não definido"** nos dois chips, e o
sketch imprime `acelerador AES SEM suporte a GCM` inclusive no S3.

Isso não é um fato sobre o hardware — é uma macro que não existe nesta versão do
IDF (ela passa a ser definida para mais chips no IDF 5.x). O guard do
`__has_include` protege contra o *header* faltar, mas não contra a *macro* não
existir. É exatamente o falso negativo que o comentário do sketch dizia querer
evitar.

### `CONFIG_MBEDTLS_HARDWARE_GCM` também não existe

Nos `sdkconfig` dos dois chips há apenas:

```
CONFIG_MBEDTLS_GCM_C=y        # so habilita GCM no mbedTLS
CONFIG_MBEDTLS_HARDWARE_AES=y
```

Não existe `CONFIG_MBEDTLS_HARDWARE_GCM`. Mais uma que sai "não definido"
sempre, em qualquer chip.

### Consequência

O item [1] produz saída **idêntica** no ESP32 e no ESP32-S3. Não consegue
separar os dois casos, portanto não pode verificar a afirmação.

E o modo como falha é o pior possível: no S3 ele imprime *"acelerador AES SEM
suporte a GCM"* e *"CONFIG_MBEDTLS_HARDWARE_GCM: não definido"*, o que **parece
confirmar a tese do texto** — mas pelo motivo errado. Uma confirmação ilusória é
pior do que uma falha ruidosa, porque não convida a investigar.

**Sugestão:** distinguir três estados em vez de dois — `DEFINIDO`,
`DEFINIDO COMO 0` e `MACRO AUSENTE (inconclusivo)`. Uma macro ausente não é
evidência de ausência de capacidade.

---

## 3. `MBEDTLS_GCM_ALT` não significa "GCM em hardware" — *alta*

Trecho do `esp_config.h`, idêntico para esp32 e esp32s3:

```c
/* The following units have ESP32 hardware support,
   uncommenting each _ALT macro will use the
   hardware-accelerated implementation. */
#ifdef CONFIG_MBEDTLS_HARDWARE_AES
#define MBEDTLS_AES_ALT
#else
#undef MBEDTLS_AES_ALT
#endif

#ifdef CONFIG_MBEDTLS_HARDWARE_AES
#define MBEDTLS_GCM_ALT
#endif
```

`MBEDTLS_GCM_ALT` é definida **apenas porque o AES por hardware está ligado**.
Ela não carrega nenhuma informação sobre o GHASH.

O port do ESP (`esp_gcm.c`), em chip sem GHASH acelerado, faz AES por hardware
**e GHASH em software** — que é precisamente a tese do texto.

As notas do sketch invertem essa leitura:

- definida → *"GCM do mbedTLS substituído pelo port do ESP"*
- não definida → *"GCM usa a implementação em software do mbedTLS"*

O contraste sugere ao leitor que `ALT` = hardware. Na prática, **`GCM_ALT`
definida é compatível com a afirmação do texto**, não contrária a ela. Como
está, essa linha pode levar alguém a concluir o oposto do que os dados dizem.

---

## 4. Assimetria de medição penaliza o Ascon — *média*

`ascon128a_aead_encrypt()` recebe a chave a cada chamada e faz a inicialização
completa **dentro da região medida**. Já `mbedtls_aes_setkey_enc()` e
`mbedtls_gcm_setkey()` são chamados **uma vez, fora do loop**.

Para o isolamento do GHASH isso **cancela** — é custo fixo, e a diferença
marginal o remove. A conclusão principal do item [2] sobrevive intacta.

O problema é o `printPath`, que exibe os pisos absolutos dos três caminhos lado a
lado. Se esses números alimentarem o comparativo da Seção 5.2.4, o Ascon está
pagando um setup de chave que o AES não paga.

Detalhe relacionado: `varyInputs()` altera `key[]` a cada iteração, mas os
contextos AES já têm a chave carregada — o AES roda com chave velha o tempo todo.
Inofensivo para o tempo, mas significa que a variação de entrada não protege o
key schedule do AES como protege o do Ascon.

---

## 5. O ponto de 32 B poderia testar linearidade de graça — *baixa*

`floor32` é medido para os três caminhos (6 execuções de 2000 iterações) e só
aparece no print. Com o dado já em mãos, dá para verificar:

```
(floor32 - floor16)  ≈  (floor64 - floor32) / 2
```

Isso importa porque o AES do ESP tem **limiar de DMA**: buffers pequenos podem ir
pelo caminho da CPU e maiores pelo DMA. Se 16 B e 64 B caírem em caminhos
diferentes, a inclinação `(64−16)/3` não mede custo por bloco — mede a troca de
caminho, e o valor do GHASH sai contaminado.

Uma linha de verificação torna o resultado auditável.

---

## 6. Menores

- **`ESP.getCycleCount()` e núcleo.** Lê o CCOUNT do núcleo atual. Funciona aqui
  porque o `loopTask` do Arduino é fixado (`ARDUINO_RUNNING_CORE=1`), mas vale um
  comentário: movido para uma task não fixada, os deltas viram lixo silencioso.
- **Limiar da conclusão.** O texto diz "milhares de ciclos" para `> 500`. 600 não
  é milhares. Ou sobe o limiar, ou ajusta a redação.
- **Retornos não checados** em `mbedtls_aes_setkey_enc` e `mbedtls_gcm_setkey`.
- **Frequência da CPU.** `cyclesToMicroseconds` usa `getCpuFrequencyMhz()` no
  momento do print. Se houver escalonamento dinâmico de frequência, os ciclos
  medidos e a frequência do print podem não corresponder.

---

## Conclusão

O **item [2] é o que sustenta o trabalho** — a medição empírica por custo
marginal é sólida e responde à pergunta de verdade.

O **item [1] deveria ser removido ou reescrito.** Hoje ele não distingue os
chips, e entrega uma confirmação ilusória que pode acabar citada como evidência.

E o ponto que precisa ser decidido antes de qualquer medição: **em qual chip essa
afirmação vale.** Enquanto o sketch rodar em ESP32-S3 e o texto falar do ESP32
clássico, nenhum número produzido responde à pergunta.

## Modelo corrigido

Segue anexo **`AES_HardwareCheck_revisado.cpp`** com as correções aplicadas.

**Status de compilação:** compila limpo para **ESP32-S3**
(`heltec_wifi_lora_32_V3`, Arduino core 2.0.17), sem warnings — 274 KB de flash,
18,8 KB de RAM. **Não consegui compilar para o ESP32 clássico**: o download do
toolchain `xtensa-esp32` falhou na minha máquina. O código não tem nada
específico de chip além das macros, então o risco é baixo, mas fica registrado
que essa metade não foi verificada.

A verificação foi feita com um **stub** do Ascon, já que não tenho a biblioteca
`ASCON.h` aqui. As chamadas ao mbedTLS, essas sim, foram compiladas de verdade.

### Mudanças

| | O quê | Por quê |
|---|---|---|
| A | Macros com **três estados**: `DEFINIDA(1)`, `DEFINIDA(0)`, `AUSENTE` | Ausente vira "inconclusivo", não "negativo" |
| B | Nota do `MBEDTLS_GCM_ALT` reescrita | Deixa explícito que ela não indica GCM em hardware |
| C | Chip do build comparado com o chip da afirmação | Avisa em destaque quando não batem |
| D | `setkey` movido para **dentro** da região medida no AES | Iguala com o Ascon, que paga init por chamada |
| E | Ponto de 32 B passa a testar **linearidade** | Detecta o limiar de DMA contaminando a inclinação |
| F | Limiares da conclusão com faixa intermediária | 600 ciclos não é "milhares" |
| G | `#include <Arduino.h>` explícito | Necessário como `.cpp`; o `.ino` o insere sozinho |

### Os trechos que mais importam

**[A] Três estados.** Note que as `MBEDTLS_*_ALT` precisam de tratamento
separado: são flags *sem valor*, então `#if MBEDTLS_AES_ALT` seria erro de
sintaxe — para elas só existe definida/não definida, e isso já é a semântica
certa.

```c
#if !defined(HAVE_SOC_CAPS)
#  define STATE_SOC_GCM MACRO_NO_HEADER
#elif !defined(SOC_AES_SUPPORT_GCM)
#  define STATE_SOC_GCM MACRO_ABSENT      /* INCONCLUSIVO, nao negativo */
#elif SOC_AES_SUPPORT_GCM
#  define STATE_SOC_GCM MACRO_TRUE
#else
#  define STATE_SOC_GCM MACRO_ZERO
#endif
```

**[D] Simetria do setup de chave.** O contexto passa a ser criado por iteração e
o `setkey` entra na medição, como no Ascon. Isso **não altera** o custo marginal
(setup é custo fixo e a diferença o cancela), mas torna os pisos absolutos
comparáveis entre os três caminhos.

```c
mbedtls_gcm_context gcmContext;
mbedtls_gcm_init(&gcmContext);

uint32_t startCycles = ESP.getCycleCount();
int rc1 = mbedtls_gcm_setkey(&gcmContext, MBEDTLS_CIPHER_ID_AES, key, 128);
int rc2 = mbedtls_gcm_crypt_and_tag(/* ... */);
uint32_t endCycles = ESP.getCycleCount();
```

**[E] Linearidade.** `(f32−f16)` e `(f64−f32)/2` estimam a mesma grandeza. Se
divergirem, a inclinação `(f64−f16)/3` não mede custo por bloco:

```c
double lower = (double) f32 - (double) f16;
double upper = ((double) f64 - (double) f32) / 2.0;
double rel   = fabs(lower - upper) / fmax(fabs(lower), fabs(upper));
bool   ok    = (rel <= 0.25);
```

Se qualquer caminho sair não linear, a conclusão passa a dizer que o resultado
não é confiável, em vez de emitir veredito sobre um número contaminado.

### Como o item [1] passa a se comportar

No ESP32-S3, com este SDK, a saída esperada é:

```
SOC_AES_SUPPORT_GCM              AUSENTE -> INCONCLUSIVO
CONFIG_MBEDTLS_HARDWARE_GCM      AUSENTE -> INCONCLUSIVO
MBEDTLS_GCM_ALT                  DEFINIDA (1)
    NAO indica GCM em hardware: e definida apenas por
    CONFIG_MBEDTLS_HARDWARE_AES...

=> Item [1] INCONCLUSIVO: ha macro ausente. Decida pelo item [2].
```

Que é a resposta honesta: com essas macros, nesta versão do IDF, não dá para
concluir nada — e o peso da verificação recai inteiro sobre a medição empírica.

---

## Como reproduzir as verificações

Do diretório do PlatformIO (`~/.platformio/packages/framework-arduinoespressif32/tools/sdk`):

```bash
# Onde SOC_AES_SUPPORT_GCM e definida ou usada
grep -rl 'SOC_AES_SUPPORT_GCM' .

# Capacidades AES declaradas por chip
grep -i AES esp32/include/soc/esp32/include/soc/soc_caps.h
grep -i AES esp32s3/include/soc/esp32s3/include/soc/soc_caps.h

# Configuracao do mbedTLS por chip
grep -iE 'AES|GCM' esp32/sdkconfig
grep -iE 'AES|GCM' esp32s3/sdkconfig

# Contexto real do MBEDTLS_GCM_ALT
grep -n -B6 'MBEDTLS_GCM_ALT' $(find esp32s3 -name esp_config.h | head -1)
```
