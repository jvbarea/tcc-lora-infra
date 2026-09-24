# Relatório de acompanhamento — reunião de 4 meses

**TCC:** Detecção de anomalias em redes LoRaWAN, com criptografia leve (Ascon-128a)
**Frente:** infraestrutura (firmware do nó e do gateway, coleta, ETL, backend)
**Período coberto pela implementação:** 22/08 a 20/09/2026
**Repositório:** `tcc-lora-infra`

> **Antes de 22/08** — referencial teórico, definição das variáveis (seção
> 3.2.2), escolha do dataset Tour Perret: *a preencher pelo grupo.* Este
> relatório cobre o que existe em código, medição e decisão registrada.

---

## 1. Em uma página

**O que o trabalho faz.** Constrói uma bancada LoRa com dois nós (Heltec V3,
ESP32-S3 + SX1262) que produz, por quadro recebido, os metadados que alimentam
os modelos de detecção — RSSI, SNR, FCnt, inter-arrival, data rate — no mesmo
schema do dataset público de referência. Sobre esse enlace, a frente de
criptografia avalia o Ascon-128a contra o AES-128, e a frente de ML treina
ARIMA/RNN/LSTM.

**Onde estamos.** Enlace ponta a ponta validado com dataset de referência
(989 quadros, 82 min, perda zero, cadência de 5000,00 ± 1,00 ms). Protocolo de
quadro com autenticação e anti-replay implementado e testado. Backend de
ingestão pronto e validado com o dataset real. Bancada de medição de energia
pronta. **Ainda não no ar:** a criptografia no enlace (biblioteca pronta, falta
integrar), sensores reais, o lado Wi-Fi do gateway.

**As três decisões em que precisamos do orientador** (detalhe na §9):

1. **Escopo de ataques.** O trabalho cobre ataques *específicos do protocolo
   LoRaWAN* (replay de join, forja de MIC, ADR), ou detecção sobre as *features
   de recepção*? A bancada P2P atende ao segundo; o primeiro exigiria mais.
2. **A justificativa do P2P.** Reescrevemos o argumento: não é falta de
   hardware, é que o LoRaWAN obriga AES-128 e deixa o Ascon sem lugar. Queremos
   validar essa linha antes de redigir.
3. **Se a energia da cifra for desprezível** frente ao rádio — hipótese
   provável —, a justificativa do Ascon migra de "economiza energia" para
   "pegada de memória e independência de acelerador". É aceitável?

---

## 2. O problema, em duas frases

Redes LoRaWAN têm nós restritos, enlace de rádio aberto e um protocolo cujas
propriedades de segurança dependem de um contador (FCnt) e de chaves fixas.
Queremos (a) detectar comportamento anômalo a partir dos metadados de recepção
e (b) avaliar se um AEAD leve (Ascon-128a) é alternativa viável ao AES-128 num
nó desse tipo.

**O eixo que liga as duas partes é o `fcnt`.** Ele é ao mesmo tempo fonte do
nonce criptográfico (repetição = quebra), defesa contra replay (regressão =
ataque) e variável de detecção (descontinuidade = anomalia). A mesma falha é
vulnerabilidade, assinatura de ataque e evento detectável.

---

## 3. Linha do tempo

| Data | Entrega |
|---|---|
| 22/08 | Toolchain, plano de marcos, decisões iniciais (frequência, potência, payload) |
| 23/08 | **Marcos 1–3** fechados nas duas placas; coleta de referência de 82 min; ETL |
| 05/09 | Análise LoRaWAN × P2P; arquitetura do backend (ADR-008) |
| 12/09 | Repositório público reestruturado (contrato compartilhado); README; 9 ADRs |
| 18–19/09 | Metodologia e firmware de **energia**; **protocolo v2** (AEAD + anti-replay) com 14 testes; **backend** com 12 testes e replay do dataset; dossiê |
| 20/09 | Este relatório |

---

## 4. O que está construído

### 4.1 Marcos

| # | Marco | Critério | Status |
|---|---|---|---|
| 1 | Toolchain + upload | Blink nas duas placas | ✅ |
| 2 | Rádio inicializa | `radio OK: 916.8 MHz SF7…` | ✅ |
| 3 | Enlace ponta a ponta | Gateway emite JSON com RSSI/SNR | ✅ |
| 4 | Sensores reais | `temp_c`/`lux` deixam de ser senoides | ⬜ |
| 5 | Wi-Fi + HTTP + API | Backend recebe e persiste | 🟡 servidor pronto e validado; falta o gateway |
| 6 | Medição de energia | Tabela por estado, energia por TX e por cifra | 🟡 firmware e protocolo prontos; falta medir |
| 7 | Segurança do enlace | Quadro autenticado + anti-replay no ar | 🟡 biblioteca e testes prontos; falta integrar |

### 4.2 Componentes

**Firmware** (PlatformIO, C++ com RadioLib):
- `node` — TX periódico, agendado em tempo absoluto.
- `gateway` — RX por interrupção, uma linha JSON por quadro (12 campos, schema
  fixo). Linhas de dado começam com `{`, diagnóstico com `#`.
- `power_bench` — percorre 9 estados de consumo conhecidos para medição.
- `lora_contract` — biblioteca compartilhada: pinagem, parâmetros de rádio,
  layout do quadro, AEAD, anti-replay. **Cópia única**: divergência entre as
  pontas seria "o gateway parou de receber", sem mensagem — por isso o contrato
  é um só e é testado.

**Testes que rodam na placa** (Unity): 17 de bring-up (chip, GPIO, layout do
payload, parâmetros regulatórios) + 14 do protocolo (autenticação, adulteração
de cabeçalho, replay, forja).

**Backend** (Python, FastAPI + SQLite): `POST /frames` idempotente, `GET
/frames`, `GET /sessions`; 12 testes; script que relê o dataset e o posta —
validado com os 990 quadros reais.

**ETL** (`tools/analyze_log.py`, só biblioteca padrão): PER, buracos de `fcnt`,
estatística de intervalo, deriva de RSSI, separação de sessões.

**Documentação**: README, 12 registros de decisão (ADR), metodologia de
energia, dossiê de argumentos e lacunas.

---

## 5. O que foi medido

Coleta de referência: 82,3 min estáticos, duas placas na mesma bancada,
916,8 MHz / SF7 / BW125 / CR4-5 / 5 dBm, período de 5 s.

| Métrica | Resultado |
|---|---|
| Perda de pacotes | **0,000 %** (989/989) |
| `inter_arrival_ms` | **5000,00 ms**, desvio **1,00 ms** |
| Deriva de RSSI | **+0,013 dB/min** — nula |
| RSSI | média −24,7 dBm; quedas isoladas até −39 dBm |
| SNR | faixa de apenas **2,25 dB** em 82 min |
| Tempo no ar | 41,2 ms teórico; 48 ms medidos |

**Três leituras para o texto:**

- **O SNR está saturado em bancada.** O RSSI variou 16 dB e o SNR, 2,25 — sem
  correlação. O estimador do SX1262 satura perto de +13 dB. Como feature, em
  bancada, o SNR é uma constante. Só ganha informação nos testes de alcance.
- **PER zero é o caso trivial.** Valida a infraestrutura, mas é dataset sem
  anomalias. Serve como referência de piso. O dataset de detecção virá do
  alcance e da injeção controlada.
- **A cadência de 5000,00 ± 1 ms não veio de graça.** O firmware ingênuo
  (`delay()` no fim do laço) produzia cadências diferentes nas duas placas por
  causa da contagem de piscadas do LED. Como o inter-arrival é feature, isso
  entraria no dataset como comportamento da rede. Corrigido com agendamento em
  tempo absoluto (ADR-006), e a medição comprova.

---

## 6. Decisões e por quê

Todas registradas em `docs/decisoes/` no formato contexto → alternativas →
decisão → consequências, **com as consequências negativas**.

**P2P, não LoRaWAN (ADR-001, revisado).** O argumento *não* é hardware. O
LoRaWAN 1.0.4 obriga AES-128 na camada MAC; implementá-lo deixaria o Ascon sem
lugar — só como redundância sobre uma camada que já cifra. O P2P é o espaço de
projeto onde a pergunta de pesquisa existe. Reforços: (i) o network server
transforma as próprias features sob estudo — com ADR ligado, o *data rate* vira
saída de um algoritmo de controle, não propriedade do fenômeno; (ii) as features
de detecção são metadados de recepção, idênticos nas duas arquiteturas; (iii)
anomalias rotuladas exigem controlar as duas pontas. **Limitação declarada:**
ataques específicos do LoRaWAN ficam fora do escopo experimental.

**LoRaWAN 1.0.4 como modelo de referência (ADR-011).** Versão dominante em
campo; corrige o `DevNonce` para contador monotônico (mesma semântica do nosso
`fcnt`); e é dela a estrutura de quadro que espelhamos. O 1.1 entra como
contraste de um parágrafo.

**Quadro v2 (ADR-012).** Cabeçalho `version|dev_id|fcnt` em claro como
*associated data* do AEAD; dados de aplicação cifrados; tag de 16 B; nonce
derivado de `(dev_id, fcnt)` e nunca transmitido. Espelha o PHYPayload do
LoRaWAN, permite rejeitar replay antes de decifrar e reduz o quadro de 42 para
**26 bytes**. O payload lógico de 10 bytes não muda — contratos com ETL e ML
preservados.

**AEAD agnóstico (ADR-012).** AES-128-GCM do mbedTLS hoje (é a linha de base e
é o que o LoRaWAN manda); Ascon-128a entra por flag de compilação sem tocar no
quadro. A infraestrutura fechou e testou o protocolo sem esperar a biblioteca.

**TX 5 dBm em bancada (ADR-003).** 21 dBm a 30 cm satura o receptor e o RSSI
vira lixo. Há um teste que falha de propósito se alguém subir a potência.

**Backend local-first (ADR-008).** FastAPI + SQLite no PC; o gateway fala HTTP
simples com token numa LAN e nunca toca a internet. Supabase foi avaliado e
descartado como primário (exige internet no local, TLS no ESP32, e o free tier
pausa após uma semana). Fica como sincronização opcional em lote.

---

## 7. Segurança — estado real

Verificado no código, não em intenção.

| Ataque | No ar hoje (v1) | Com a v2 integrada |
|---|---|---|
| Escuta passiva | trivial (payload em claro) | bloqueado |
| Replay | trivial (gateway não valida `fcnt`) | bloqueado (janela monotônica) |
| Forja / modificação | trivial (CRC não é segurança) | bloqueado (tag) |
| Gestão de chaves | — | **fora do escopo, declarado** |
| Análise de tráfego | — | **permanece** (timing, RSSI, tamanho não se escondem) |

Dois pontos que valem seção própria:

- **AEAD não resolve replay.** Um ciphertext antigo e válido continua válido.
  Frescor vem do contador — e o contador precisa estar autenticado, o que a v2
  faz via *associated data*.
- **Invariante nova:** `(chave, dev_id, fcnt)` nunca pode se repetir. Logo o
  `fcnt` tem de sobreviver a reinício do nó (NVS/RTC). Isso é pré-requisito
  para integrar a v2, e é o mesmo requisito que resolve o reinício sob a janela
  anti-replay. Uma medida, dois problemas.

---

## 8. Energia — metodologia e o risco que ela carrega

Instrumentos: fonte de bancada, osciloscópio, multímetro. Sem perfilador
dedicado. Dois princípios substituem o instrumento caro:

- **Atribuição por diferença** entre estados conhecidos (`tx − standby` isola
  a transmissão; `aes_gcm − baseline` isola a cifra). É a mesma técnica de
  custo marginal que a frente de criptografia usa para isolar o GHASH em ciclos
  — uma metodologia só atravessando duas frentes.
- **Repetição em vez de captura de burst**: 100 mil cifragens num laço tornam a
  leitura lenta da fonte suficiente.

**O risco.** É provável que a energia da cifra fique **duas a três ordens de
grandeza abaixo** de uma transmissão LoRa. Se confirmado, "o Ascon economiza
energia" cai como argumento *para esta aplicação*. A justificativa migra para
**pegada de memória** (estado de 40 B contra key schedule + tabelas do GCM),
**tamanho de código** e **independência de acelerador AES** — vantagens reais e
mensuráveis. Preferimos descobrir com número na mão do que na banca. A medição
é para testar a hipótese, não para confirmá-la.

Observação relevante: o ESP32-S3 **tem acelerador AES em hardware**. A
comparação acontece em terreno desfavorável ao Ascon. Se ele for competitivo
aqui, o resultado é mais forte do que numa plataforma neutra.

---

## 9. Perguntas para o orientador

1. **Escopo de ataques** — features de recepção apenas, ou também ataques do
   protocolo LoRaWAN? Define se a bancada P2P é suficiente ou se precisamos de
   um simulador de network server.
2. **Justificativa do P2P** — a linha "o LoRaWAN obriga AES-128, logo o Ascon
   só tem lugar fora dele" é aceitável como argumento principal? Abandonamos
   qualquer menção a custo.
3. **Justificativa do Ascon** — se a energia se mostrar desprezível, migrar para
   footprint/independência de hardware é aceitável?
4. **Gateway LoRaWAN de 8 canais** — o laboratório tem um? Com ChirpStack
   próprio, obteríamos LoRaWAN real *e* controle experimental, sem o limite de
   uso justo do TTN. Mudaria o ADR-001 para melhor.
5. **Sensores do Marco 4** — quais? (I2C, analógico e 1-Wire são caminhos
   diferentes de firmware.)
6. **Referência normativa da ANATEL** para 915–928 MHz — precisamos do ato
   específico para citar.
7. **Frente de criptografia** — prazo para a biblioteca Ascon; a integração
   está a uma flag de compilação de distância.

---

## 10. Riscos e lacunas, por gravidade

| # | Lacuna | Mitigação |
|---|---|---|
| 1 | Criptografia não integrada ao enlace | Marco 7: NVS + integrar v2 (biblioteca pronta) |
| 2 | Dataset trivial para detecção (PER 0, SNR constante) | Testes de alcance + injeção controlada de anomalias |
| 3 | Nenhum modelo treinado | Frente de ML, sobre o dataset de alcance |
| 4 | Sem sensores reais | Marco 4 (depende da pergunta 5) |
| 5 | Energia não medida | Bancada pronta; uma sessão de medição |
| 6 | Gateway sem Wi-Fi/HTTP | Marco 5, lado gateway (servidor já existe) |
| 7 | Ato ANATEL sem citação | Pergunta 6 |

---

## 11. Próximos passos (ordem proposta)

1. Marco 5, lado gateway: Wi-Fi, NTP, fila entre núcleos, POST com buffer.
2. Marco 7: persistir `fcnt`, integrar v2 no nó e no gateway; teste ponta a ponta.
3. Marco 6: sessão de medição de energia; `docs/resultados-energia.md`.
4. Testes de alcance (SF7 → SF12, distâncias crescentes) — o primeiro dataset
   com variância real.
5. Injeção controlada de anomalias, com rótulos — entrada da frente de ML.
6. Marco 4: sensores.

---

## Apêndice — onde está cada coisa

| | |
|---|---|
| Código | `firmware/{node,gateway,power_bench,libs/lora_contract,tests}`, `backend/`, `tools/` |
| Dataset | `data/baseline.csv` (990 linhas, versionado) |
| Análise | `analise/baseline.ipynb`, `analise/baseline-metricas.txt` |
| Decisões | `docs/decisoes/` (12 ADRs, com índice) |
| Argumentos e lacunas | `docs/dossie-tcc.md` |
| Energia | `docs/metodologia-energia.md` |
| Revisão do sketch AES | `docs/revisao-aes-hardware-check.md` |
