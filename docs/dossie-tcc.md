# Dossiê do TCC — estado, argumentos e lacunas

Documento de trabalho para redação e defesa. Reúne o que está implementado, o
que foi medido, os argumentos que sustentam as escolhas e — principalmente — as
**lacunas que a banca vai encontrar** se não forem fechadas antes.

Atualizado em 2026-09-19.

---

## 1. Sumário

| Frente | Estado |
|---|---|
| **Infraestrutura** (este repositório) | Enlace ponta a ponta validado, dataset de referência coletado, bancada de energia pronta; **protocolo v2 (AEAD + anti-replay) implementado e testado na biblioteca — ainda não integrado ao nó/gateway**; **backend de ingestão (FastAPI + SQLite) pronto, 12 testes, validado com o baseline via replay** |
| **Criptografia** (Ascon-128a) | Sketch de caracterização revisado; **nada integrado ao firmware** |
| **Machine learning** | **Não iniciada**. Tem dataset de referência disponível |

**O que existe de concreto:** um enlace LoRa P2P a 916,8 MHz, transmitindo um
payload binário de 10 bytes a cada 5 s, com o receptor emitindo uma linha JSON
por quadro contendo os 12 campos do schema da seção 3.2.2. Marcos 1 a 3
fechados, com evidência medida.

**Estado do enlace:** o código do nó e do gateway já usa o quadro v2 —
cabeçalho autenticado, app cifrada, anti-replay, `fcnt` persistido em NVS —
e compila. **As placas ainda têm o firmware v1 (em claro) gravado**: o teste
ponta a ponta no ar é o próximo passo (`docs/runbook-integracao.md`). Também
não existem sensores reais nem modelo de detecção.

**Modelo de referência fixado: LoRaWAN 1.0.4** ([ADR-011](decisoes/011-lorawan-1-0-4-como-referencia.md)).

---

## 2. Estado da implementação

### 2.1 Marcos

| # | Marco | Critério | Status |
|---|---|---|---|
| 1 | Toolchain + upload | Blink no GPIO35 nas duas placas | ✅ |
| 2 | Rádio inicializa | `radio OK: 916.8 MHz SF7...` | ✅ |
| 3 | Enlace ponta a ponta | Gateway imprime JSON com RSSI e SNR | ✅ |
| 4 | Sensores reais | `temp_c` e `lux` deixam de ser senoides | ⬜ |
| 5 | Wi-Fi + HTTP + API | Backend recebe e persiste | 🟡 servidor e gateway prontos e compilando; falta validar na bancada com Wi-Fi |
| 6 | Medição de energia | Tabela por estado, energia por TX e por cifra | 🟡 firmware pronto, não medido |

### 2.2 O que está no ar hoje

```
node (placa B)                             gateway (placa A)
  node_payload_t, 10 bytes                   RX por interrupção (DIO1)
  EM CLARO, sem autenticação      ──────>    valida apenas tamanho e versão
  a cada 5000,00 ms                          emite 1 linha JSON por quadro
  916,8 MHz · SF7 · BW125 · CR4/5
  TX 5 dBm · sync word 0x12
```

O payload é uma `struct` empacotada de 10 bytes: `version`, `dev_id`, `fcnt`,
`temp_c_x100`, `lux`. Os offsets estão travados por teste, porque o layout é
interface com as frentes de criptografia e de ML.

`temp_c` e `lux` são **senoides determinísticas** de período 1 min — placeholders
até o Marco 4. Servem como verificação de integridade: curva limpa no receptor
significa que a serialização atravessou intacta.

### 2.3 Infraestrutura de apoio já construída

- **Suíte de bring-up** (17 asserções, Unity) que roda nas duas placas: valida
  chip, GPIO, e trava o layout do payload e os parâmetros regulatórios. O teste
  `test_tx_power_is_bench_safe` **falha de propósito** se alguém subir a potência
  acima de 5 dBm.
- **ETL** (`tools/analyze_log.py`), sem dependências externas: PER, buracos de
  `fcnt`, estatística de intervalo, deriva de RSSI por mínimos quadrados,
  separação de sessões.
- **Bancada de energia** (`firmware/power_bench/`): nove estados de consumo
  conhecidos, medíveis com fonte, osciloscópio e multímetro.
- **Dez ADRs** registrando cada decisão com alternativas e consequências.

---

## 3. Resultados já medidos

Coleta de referência: 82,3 min estáticos, 989 quadros, SF7/BW125/CR4-5, 5 dBm,
período de 5 s. Dados em `data/baseline.csv`.

| Métrica | Valor |
|---|---|
| Perda de pacotes | **0,000 %** (989/989, sem buraco de `fcnt`) |
| `inter_arrival_ms` | média **5000,00 ms**, desvio **1,00 ms** |
| Deriva de RSSI | **+0,013 dB/min** (nula) |
| RSSI | média −24,7 dBm; quedas isoladas até −39 dBm |
| SNR | faixa de **2,25 dB** em 82 min |
| Tempo no ar | 41,2 ms teórico; 48 ms medidos no `transmit()` |

### Três leituras que valem seção no texto

**O SNR está saturado e é inútil como feature em bancada.** O RSSI variou 16 dB
e o SNR se moveu 2,25 dB, sem correlação. O estimador do SX1262 satura perto de
+13 dB. No dataset de bancada o SNR é coluna quase constante — só passa a variar
nos testes de alcance. Isso precisa estar no texto: treinar com o SNR de bancada
é treinar com uma constante.

**PER zero é o caso trivial.** Valida a infraestrutura, mas quase toda a
variância das features está ausente. Serve como *referência de piso* — o que o
sistema faz quando nada está errado. O dataset que interessa vem do alcance.

**A única variabilidade real são quedas profundas isoladas de RSSI.** Desvio de
1,1 dB mas mínimo de −39 contra média de −24,7. São eventos raros e curtos — e
hoje são o dado mais interessante que existe para detecção.

---

## 4. A questão LoRaWAN vs P2P

Você está certo: **o argumento de preço não sustenta.** Um concentrador de 8
canais custa entre R$ 800 e R$ 1500, e a resposta óbvia da banca é "então
compre, ou peça ao laboratório". Enquanto a justificativa for orçamentária, ela
lê como limitação disfarçada de escolha.

**Recomendação: remover a menção a custo por completo do texto.** Ela enfraquece
tudo o que vem depois.

Há quatro argumentos que sustentam de fato, em ordem de força.

### 4.1 A pergunta de pesquisa só existe fora do LoRaWAN

Este é o argumento mais forte, e ele é **positivo**, não defensivo.

O LoRaWAN 1.0.x e 1.1 **obrigam** AES-128 na camada MAC: CMAC para o MIC
(integridade) e CTR para a cifragem do payload. Não é opcional; é parte da
especificação.

Consequência direta: **implementando LoRaWAN, o Ascon não tem onde entrar.** Ou
você o empilha *sobre* uma camada que já cifra e autentica — o que é uma
contribuição diferente e mais fraca, com custo duplicado — ou viola a
especificação para remover o AES, e aí não é mais LoRaWAN.

O enlace P2P é o que **cria o espaço de projeto** onde "qual AEAD para um nó LoRa
restrito" é pergunta em aberto. Sem ele, a pergunta está respondida pela norma.

> **Como dizer na defesa:** *"A implementação é P2P porque a pergunta de pesquisa
> exige uma camada de enlace sem criptografia mandatória. Em LoRaWAN o AES-128 é
> normativo — avaliar um AEAD alternativo ali seria avaliar redundância, não
> alternativa."*

### 4.2 O network server transforma as próprias features sob estudo

Argumento metodológico, e é forte porque é verificável.

As variáveis de entrada dos modelos (seção 3.2.2) incluem **data rate**. Em
LoRaWAN com **ADR** (Adaptive Data Rate) habilitado, o *spreading factor* é
escolhido dinamicamente por um algoritmo do network server, em resposta ao
histórico de SNR.

Isso cria um laço de realimentação entre a rede e a feature: você não estaria
estudando a variação natural do data rate, estaria estudando o comportamento do
ADR. E o network server ainda faz **deduplicação** (colapsa recepções de
múltiplos gateways) e bufferização, ambas transformações não controladas entre o
evento de PHY e o registro logado.

No P2P, cada parâmetro do enlace é explícito em `protocol.h` e cada quadro
recebido é emitido cru, sem intermediário.

> **Como dizer na defesa:** *"O network server é uma caixa-preta que modifica as
> variáveis que o trabalho pretende observar. Com ADR ligado, o data rate deixa
> de ser propriedade do fenômeno e passa a ser saída de um algoritmo de
> controle."*

### 4.3 As features de detecção são independentes de arquitetura

O objeto de estudo é a **camada de detecção**, não a camada MAC. RSSI, SNR,
FCnt, inter-arrival e data rate são metadados de **recepção**, computados a
partir dos mesmos eventos de PHY em qualquer receptor LoRa. O network server do
LoRaWAN os deriva exatamente das mesmas grandezas.

Um receptor P2P é, portanto, **instrumento válido** para produzir a entrada do
problema de detecção. O LoRaWAN acrescentaria uma camada MAC que os modelos
nunca observam.

### 4.4 Verdade de campo para anomalias rotuladas

Detecção exige anomalias **rotuladas**. É preciso causar perda, deslocar
intervalo, derrubar RSSI e repetir FCnt sabendo exatamente quando e o quê.

Este argumento é **de apoio, não principal** — e é importante entender o porquê:
com gateway próprio e ChirpStack auto-hospedado, você também controlaria as duas
pontas. Ele derruba a alternativa "usar gateway público do TTN", não a
alternativa "comprar um gateway". Usá-lo como argumento principal deixa flanco
aberto.

### 4.5 O que conceder explicitamente

A concessão fortalece, não enfraquece. O texto precisa dizer, em *Limitações*:

> A implementação P2P **não reproduz** superfícies de ataque específicas do
> LoRaWAN: replay de *join-accept*, forja de MIC, manipulação de ADR e a
> semântica de rejeição por FCnt no network server. Ataques dessa natureza estão
> fora do escopo experimental deste trabalho.

Banca respeita limitação declarada; o que ela ataca é limitação escondida.

---

## 5. Análise AES vs Ascon — quais métricas

Você perguntou quais serão as métricas. Proposta de quadro completo, separado em
três grupos. **Nenhuma sozinha decide** — a conclusão vem do conjunto.

### 5.1 Desempenho

| Métrica | Unidade | Como obter | Estado |
|---|---|---|---|
| Custo computacional | ciclos/operação | Sketch da frente de cripto (já existe, revisado) | 🟡 a rodar |
| Latência | µs/operação a 240 MHz | ciclos ÷ frequência | 🟡 derivada |
| Vazão | bytes/ms | custo marginal por bloco | 🟡 |
| **Energia** | **µJ/operação** | `firmware/power_bench/`, estados 6–9 | 🟡 firmware pronto |

### 5.2 Footprint — onde o Ascon deve ganhar

Esta é, na minha leitura, a categoria em que o argumento do Ascon é mais sólido,
e é a **menos explorada** até agora.

| Métrica | Unidade | Como obter |
|---|---|---|
| Código (ROM) | bytes de flash | linkar com e sem a primitiva, diferença no `.map` |
| Estado (RAM) | bytes | tamanho da estrutura de contexto |
| Pilha | bytes | *stack painting* — preencher com padrão e medir o que foi tocado |
| Overhead no ar | bytes/quadro | nonce + tag transmitidos |

**Por que o Ascon deve ganhar aqui:** o estado do Ascon-128a é de 320 bits
(40 bytes). O AES-128 exige um *key schedule* expandido de 176 bytes, e o GCM
ainda precisa das tabelas de multiplicação em GF(2^128) — centenas de bytes
adicionais, conforme a implementação. A diferença é de uma ordem de grandeza e
**não depende de medição sofisticada**: é leitura de `sizeof` e do mapa de
linkagem.

> Confirmar os números exatos na implementação usada, não citar de memória.

### 5.3 Segurança

Aqui o trabalho precisa de rigor, porque é o grupo mais fácil de escrever mal.

| Métrica | AES-128-GCM | Ascon-128a |
|---|---|---|
| Nível de segurança declarado | 128 bits | 128 bits |
| Padronização | FIPS 197 + NIST SP 800-38D | **Vencedor do NIST Lightweight Crypto (2023)**, padronizado em SP 800-232 |
| Resistência a reuso de nonce | **Nenhuma, e catastrófica** — reuso permite recuperar a chave de autenticação e forjar mensagens futuras | **Nenhuma** — reuso quebra confidencialidade, mas sem recuperação da chave de autenticação |
| Dependência de acelerador | AES por hardware no ESP32-S3 | software puro |
| Maturidade de criptanálise | décadas | desde 2014 (Ascon), com revisão da competição NIST |

> Verificar a numeração e a data exatas do SP 800-232 antes de citar.

**Dois pontos que precisam estar no texto:**

**O reuso de nonce é o risco compartilhado e é o que conecta com a infra.** Nem
GCM nem Ascon toleram reuso. Se o nonce for derivado do `fcnt` (proposta em
aberto no ADR-004), então **repetição de `fcnt` é falha criptográfica**, não só
anomalia de rede. Isso amarra as três frentes — ver seção 7.

**A plataforma é hostil ao Ascon, e isso fortalece o resultado.** O ESP32-S3 tem
acelerador AES por hardware; o Ascon roda em software puro. Ou seja, a
comparação acontece em terreno **desfavorável** ao Ascon. Se ainda assim ele for
competitivo, o resultado é mais forte do que seria numa plataforma neutra.

E a leitura oposta também é honesta e precisa aparecer: em MCUs verdadeiramente
restritos — Cortex-M0, MSP430, AVR de 8 bits — **não há acelerador AES**, e é
exatamente aí que o Ascon foi projetado para vencer. O ESP32-S3 não é o pior
caso; é o caso difícil.

### 5.4 Risco que a medição pode revelar

É provável que a energia da criptografia fique **duas a três ordens de grandeza
abaixo** da de uma transmissão LoRa. Se confirmado, "o Ascon economiza energia"
deixa de sustentar a escolha *para esta aplicação*.

Isso **não invalida** o Ascon — desloca a justificativa para footprint (§5.2) e
independência de hardware. Mas precisa ser descoberto com número na mão, antes
da arguição. A medição existe para **testar** a hipótese.

---

## 6. Segurança da camada de infraestrutura

Você perguntou se alguém pode interceptar e reenviar a mensagem. **Pode, e
hoje o sistema não tem nenhuma defesa.** Verificado no código: o gateway não faz
uma única checagem de frescor ou autenticidade.

### 6.1 Modelo de ameaça — estado atual

| Ataque | Viável hoje? | Por quê |
|---|---|---|
| **Escuta passiva** | **Trivial** | Payload em claro. Qualquer SX1262 em 916,8 MHz / SF7 / sync 0x12 lê tudo |
| **Replay** | **Trivial** | Gravar e retransmitir. O gateway valida apenas tamanho e versão — zero validação de `fcnt` |
| **Forja / injeção** | **Trivial** | Sem autenticação. Qualquer quadro bem-formado é aceito |
| **Modificação** | **Trivial** | O CRC do LoRa protege contra ruído, **não** contra adversário — é recalculável |
| **Jamming** | Sempre possível | Camada física; fora do escopo de criptografia |
| **Análise de tráfego** | **Trivial, e permanece após cifrar** | Ver §6.4 |

O CRC merece ênfase no texto porque é um erro comum: **CRC não é mecanismo de
segurança**. Ele detecta corrupção acidental. Um adversário que modifica o
payload simplesmente recalcula o CRC.

### 6.2 O que o AEAD resolve — e o que não resolve

Integrando Ascon-128a (ou AES-GCM), resolvem-se escuta, forja e modificação.

**Replay não é resolvido por AEAD.** Um ciphertext antigo e válido continua
válido: ele foi legitimamente autenticado. AEAD dá confidencialidade e
integridade, **não frescor**.

Essa distinção é conceitualmente importante e boa de defender — mostra
entendimento de que as propriedades de segurança não são um bloco único.

### 6.3 Como fechar replay — e por que isso depende do ADR-004

Defesa padrão: **contador monotônico validado pelo receptor**. O gateway rejeita
quadro com `fcnt` menor ou igual ao último aceito daquele `dev_id`. É
exatamente o que o LoRaWAN faz, o que reforça o modelo de referência.

Duas condições para funcionar:

**1. O `fcnt` precisa ser autenticado.** Se o atacante puder alterá-lo, ele
incrementa e o replay passa. Com AEAD isso é garantido — desde que o `fcnt`
esteja dentro do ciphertext **ou** nos *associated data*.

**2. O `fcnt` precisa ser legível antes de decifrar**, se quisermos rejeitar
replay sem gastar a operação de decifragem. Isso exige o **cabeçalho em claro
autenticado** proposto no ADR-004:

```
[ cabeçalho em claro ]  [ ciphertext ]  [ tag ]
  version, dev_id, fcnt    temp, lux      16 B
         │
         └── entra como ASSOCIATED DATA: autenticado, não cifrado
```

Que é precisamente a estrutura do cabeçalho MAC do LoRaWAN. Ou seja: a proposta
do ADR-004 não era só otimização de tamanho — **é o que viabiliza a proteção
contra replay**.

**Complicação a resolver:** reinício do nó zera o `fcnt`, e o gateway
interpretaria os quadros seguintes como replay. O LoRaWAN resolve com
*rejoin* OTAA e sessão nova. O equivalente aqui é o `session_id` + `fcnt` em
memória RTC, já previsto no plano de deep sleep.

### 6.4 O que continua vulnerável mesmo com tudo implementado

Precisa estar em *Limitações*:

- **Gestão de chaves.** Chave fixa no firmware é extraível da flash. O ESP32-S3
  tem *flash encryption* e *secure boot*, ambos não utilizados. Declarar.
- **Análise de tráfego.** Cifrar o payload não esconde RSSI, tamanho de quadro
  nem cadência. Um observador continua sabendo quando e com que força o nó
  transmite.
- **Acesso físico ao nó.** Fora do escopo.

> **Uma dualidade que vale seção própria:** as features que tornam a detecção
> possível — timing, RSSI, tamanho — são exatamente os canais laterais que a
> criptografia não fecha. O que é sinal para o detector é vazamento para o
> adversário. Essa tensão é material de discussão original no TCC.

### 6.5 Defesa em profundidade — a história completa

Vale apresentar assim:

| Camada | Mecanismo | Contra o quê |
|---|---|---|
| Criptográfica | Ascon-128a AEAD | escuta, forja, modificação |
| Protocolo | `fcnt` monotônico validado | replay |
| **Detecção** | **modelo de anomalia** | **o que passou pelas duas anteriores** |

O terceiro nível é a contribuição do trabalho: mesmo que o replay seja rejeitado
pelo protocolo, **a tentativa é um evento detectável**. Um `fcnt` repetido é
sinal forte. Criptografia rejeita; o detector *percebe*.

---

## 7. A convergência das três frentes

Vale destacar porque dá espinha dorsal ao texto.

O campo `fcnt` é, simultaneamente:

1. **Fonte do nonce criptográfico** (se adotada a derivação do ADR-004) — e
   repetição significa quebra catastrófica de confidencialidade;
2. **Mecanismo de defesa contra replay** — e regressão significa ataque;
3. **Variável de entrada dos modelos de detecção** (seção 3.2.2) — e
   descontinuidade significa anomalia.

**A mesma falha — repetição de `fcnt` — é vulnerabilidade criptográfica,
assinatura de ataque e evento detectável.** As três frentes do TCC convergem num
único campo de 4 bytes.

Isso transforma três capítulos paralelos num argumento único, e é provavelmente
a tese mais forte disponível no trabalho.

---

## 8. Lacunas e riscos para a defesa

Ordenados por gravidade.

| # | Lacuna | Risco | Mitigação |
|---|---|---|---|
| 1 | **v2 integrada no código, não validada no ar** | Compila; as placas ainda rodam v1 | Sessão de integração (runbook) |
| 2 | **Anti-replay só na biblioteca** | Existe e está testado, mas o gateway em campo ainda não o usa | Integrar (Marco 7) |
| 3 | **Justificativa P2P frágil** | Ataque previsível | §4, remover argumento de custo |
| 4 | **Nenhum modelo treinado** | Contribuição principal ausente | Frente de ML, com o dataset existente |
| 5 | **Dataset trivial** (PER 0%, SNR constante) | "Você detectou anomalias em dados sem anomalias" | Testes de alcance + injeção controlada |
| 6 | **Sem sensores reais** | Dados senoidais artificiais | Marco 4 |
| 7 | **Ato ANATEL não citado** | Afirmação regulatória sem fonte | Localizar e citar |
| 8 | **Energia não medida** | Argumento do Ascon sem número | Marco 6 |

### O risco nº 5 merece atenção

Um dataset com PER zero e SNR constante é, para detecção de anomalias, quase
vazio: não há o que detectar. Antes de treinar qualquer modelo é preciso
**produzir variância**:

- testes de alcance, onde RSSI e SNR passam a variar e a perda deixa de ser zero;
- injeção controlada de anomalias, com verdade de campo — exatamente o que o
  argumento §4.4 diz que o P2P permite.

Sem isso, a frente de ML não tem sobre o que trabalhar.

---

## 9. Próximos passos, em ordem de impacto

1. ~~ADR-004~~ ~~Marco 7 no código~~ **Feito.** Agora: gravar os dois firmwares
   e validar no ar — `docs/runbook-integracao.md`. O Ascon entra por
   `-D HAVE_ASCON` nos dois lados (`firmware/libs/ASCON/README.md`).
2. **Medir energia** (Marco 6). Firmware pronto; requer só a bancada.
3. **Testes de alcance.** Produzem o dataset com variância real.
4. **Injeção controlada de anomalias.** Define os rótulos da frente de ML.
5. **Integrar Ascon** no nó e no gateway.
6. **Validar `fcnt`** no gateway — proteção contra replay.
7. Validar o Marco 5 na bancada (Wi-Fi real + `GET /sessions`) e Marco 4 (sensores).

---

## Apêndice — inventário de documentos

| Documento | Conteúdo |
|---|---|
| `README.md` | Porta de entrada, hardware, como rodar, resultados |
| `docs/decisoes/` | 10 ADRs: contexto, alternativas, decisão, consequências |
| `docs/metodologia-energia.md` | Protocolo de bancada para o Marco 6 |
| `docs/revisao-aes-hardware-check.md` | Revisão do sketch da frente de cripto |
| `analise/baseline.ipynb` | Análise da coleta de referência |
| `data/baseline.csv` | 989 quadros, 82 min |
