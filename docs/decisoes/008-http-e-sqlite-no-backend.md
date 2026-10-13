# ADR-008 — HTTP + FastAPI + SQLite no backend

- **Status:** aceito (2026-09-19; proposto em 2026-09-05)
- **Data:** 2026-09-05

## Contexto

O Marco 5 leva os quadros recebidos pelo gateway a um backend persistente, de
onde a frente de machine learning (ARIMA/RNN/LSTM) consome as séries temporais.

Volume esperado: um quadro a cada 5 s, ou cerca de **17 mil linhas por dia**.

## Alternativas consideradas

**Transporte**

- **MQTT com broker.** Conexão persistente, menor overhead por mensagem, melhor
  em taxa alta ou com muitos nós. Exige instalar, configurar e defender mais uma
  peça de infraestrutura. A 0,2 Hz o ganho é irrelevante.
- **HTTP POST com JSON.** Escolhido.

**Persistência**

- **PostgreSQL, eventualmente com TimescaleDB.** Adequado a volumes muito
  maiores. Nesta escala é operação sem retorno.
- **SQLite.** Escolhido.

## Decisão

**HTTP POST → FastAPI → SQLite.**

FastAPI porque a frente de ML é Python: mesma linguagem, sem atrito de
serialização, e o schema Pydantic entrega a validação dos 12 campos de graça.
SQLite porque 17 mil linhas por dia está ordens de grandeza abaixo do seu limite,
é arquivo único — backup é copiar — e `pandas.read_sql` lê direto no notebook.

Migrar para Postgres depois é direto. Começar por ele seria complexidade
antecipada.

## Schema previsto

Os 12 campos do contrato, mais metadados de ingestão:

| campo extra | por que existe |
|---|---|
| `rx_ts_utc` | `rx_ts_ms` é `millis()` desde o boot: sessões diferentes se sobrepõem e não há como cruzar com nada externo. **`rx_ts_ms` é mantido**, porque é monotônico e imune a ajuste de NTP, e é ele que sustenta o `inter_arrival_ms` — calcular intervalo com UTC criaria saltos falsos quando o relógio se ajustasse. |
| `session_id` | Identifica reinício do nó. Sem ele o banco mistura séries cujo `fcnt` reiniciou (ver ADR-007). |
| `source` | `live`, `backfill` ou `serial`. **Sem isso não se distingue perda de RF de perda de backend** — e essa confusão ensina o modelo a tratar queda de Wi-Fi como anomalia de rede. |
| `gateway_id` | MAC do gateway; prepara para mais de um receptor. |
| `ingested_at` | Quando chegou na API, para medir atraso de ingestão. |

Índice único sobre `(gateway_id, session_id, dev_id, fcnt)` torna o reenvio
idempotente: um retry não infla a série.

## Consequências

Todas as negativas abaixo precisam de tratamento explícito.

- **HTTP em claro é ponto fraco num TCC sobre segurança.** É pergunta provável
  de banca. Duas saídas: TLS, que o ESP32 faz ao custo de ~40 KB de RAM e da
  gestão de um certificado, ou HTTP em rede local com token no cabeçalho. A
  segunda é defensável **se estiver escrita como decisão consciente de escopo**.
  Não ter resposta não é opção.
- **A recepção LoRa não pode esperar a rede.** Se o POST bloquear o laço por
  segundos, quadros que chegarem nesse intervalo se perdem — e apareceriam no
  dataset como buraco de `fcnt`, indistinguível de perda de rádio. Exige uma
  fila FreeRTOS entre a recepção e o uplink, em núcleos distintos do ESP32-S3.
- **Queda de backend precisa ser bufferizada e marcada**, nunca silenciada.

**Invariante que não se abre mão:** o gateway continua emitindo a linha JSON na
serial, sempre, mesmo com o backend no ar. É o fallback quando a API cai, e é o
que garante que a coleta nunca dependa de infraestrutura de rede.

---

## Adendo 2026-09-19 — Supabase avaliado e posição do backend na energia

**Supabase** (Postgres gerenciado + API REST) foi considerado como alternativa
ao par FastAPI + SQLite. Vantagens reais: dashboard e acesso remoto prontos, e
dispensa escrever o servidor. Descartado como backend **primário** por três
motivos, todos práticos:

1. **Exige internet no local da coleta.** Testes de alcance e coleta em campo
   passariam a depender de 4G/hotspot.
2. **HTTPS obrigatório → TLS no ESP32** (~40 KB de RAM, gestão de certificado e
   dependência dura de hora certa para validá-lo). Complexidade e modo de falha
   novos no dispositivo que deveria ser o mais simples do sistema.
3. **O free tier pausa o projeto após ~1 semana sem uso**, derrubando a coleta
   em silêncio. Risco inaceitável numa coleta de semanas.

**Decisão: local-first.** O gateway fala HTTP simples com token numa LAN
confiável e **nunca toca a internet**. SQLite é a fonte da verdade (arquivo,
reproduzível). Se dashboard/acesso remoto forem desejados, um script no PC
sincroniza o SQLite para Supabase/Postgres **em lote** — sem tocar no firmware.

**Energia.** A escolha do backend **não afeta o nó**, que fala apenas LoRa. O
gateway é alimentado por USB/tomada, como os gateways LoRaWAN são por desenho.
O que o backend afeta no gateway é *bloqueio* (latência do POST segurando a
recepção), resolvido pela fila entre núcleos — e mais crítico com backend
remoto, o que reforça o local-first.

**Validação sem hardware.** Um script relendo `data/baseline.csv` e postando
os 990 quadros na API valida schema, idempotência, `session_id` e o índice
único antes de existir Wi-Fi no gateway.

---

## Adendo 2026-09-23 — implementação do lado gateway

Código em `firmware/gateway/src/net/uplink.cpp`; lógica pura em
`firmware/libs/gateway_core/` com 14 testes on-board.

**Dois núcleos, uma fila.** O rádio fica no `loop()` (núcleo 1); o uplink é
uma tarefa fixada no núcleo 0, o mesmo do Wi-Fi/lwIP. Entre eles, uma fila
FreeRTOS de 32 registros POD. O `loop()` deposita com espera **zero** e volta
para o rádio: se a fila estiver cheia, o quadro fica só na serial e o fato é
contado. A recepção nunca espera a rede — era o risco central deste ADR.

**Backlog de 512 registros** (~43 min de queda a 5 s) na tarefa de uplink. POST
em lotes de até 20. Falha → backoff exponencial de 1 s a 30 s. Backlog cheio →
descarta o **mais antigo** do caminho HTTP (ele já está na serial) e conta.

**`source` por idade.** Registro entregue ≥ 3 períodos (15 s) após a recepção é
`backfill`; antes disso, `live`. Regra pura, testada.

**`rx_ts_utc` reconstruído na entrega.** `millis()` é monotônico; o gateway
guarda o instante de recepção e, na hora do POST, calcula
`utc_agora − (millis_agora − millis_recepção)`. Funciona inclusive para quadros
recebidos **antes** de o NTP sincronizar — eles esperam no backlog e saem com
UTC correto.

**`session_id` = token de boot + número da sessão do dev.** O token vem de
`esp_random()` no boot: unicidade entre reinícios do gateway sem NVS nem NTP.

**Serial sob mutex.** A linha JSON (núcleo 1) e os diagnósticos do uplink
(núcleo 0, mais callbacks de evento do Wi-Fi) passam por `serial_log.cpp`.
Sem isso, um `# wifi desconectado` poderia cortar uma linha de dado ao meio.
Também por isso `CORE_DEBUG_LEVEL=0`: os logs internos do core sairiam sem `#`.

**Efeito colateral corrigido na origem.** O rastreio por `dev_id`
(`dev_tracker.h`) emite `inter_arrival_ms: null` quando o `fcnt` regride — o
intervalo que atravessava o reset do nó (ADR-007) deixa de existir no log.

**Custo.** Flash 309 → 771 KB e RAM 6 → 23 % — quase tudo pilha de rede; da
nossa parte ~24 KB (backlog + buffer de corpo). Folga larga nos 8 MB / 320 KB.

**Ainda não validado com Wi-Fi real.** Compila, e a lógica pura está testada;
o teste de bancada (Wi-Fi + `POST` + `GET /sessions`) é o próximo passo.

---

## Adendo 2026-09-24 — dashboard, `/stats` e `/heartbeat`

**Dashboard servido pelo próprio backend** (`GET /`, `app/static/index.html`).
Somente leitura: consulta a API por `fetch` a cada 5 s e nunca entra no caminho
de escrita — o SQLite em WAL não deixa a leitura bloquear o gateway. Sem CDN
(o laboratório pode não ter internet); fontes do Google com fallback.

**`GET /stats`** concentra os agregados que antes só o ETL calculava. A regra
que separa **salto por reinício** de **perda de RF** mora em `app/gaps.py` e é
a mesma do `tools/analyze_log.py`: o fcnt persistido salta para o próximo
múltiplo de 32 ao reiniciar, num intervalo curto; perda real mantém o relógio
do nó, com intervalo ≈ (faltam + 1) × período. Motivo: em 24/09 o `/sessions`
reportou `lost 33` que era um reinício, e o ETL publicou PER 3,71% e cadência
5011 ± 332 ms — ambos errados. A cadência passa a ser medida só entre quadros
consecutivos.

**`POST /heartbeat`**: os contadores da linha `# vivo` (replay, tag, CRC, fila,
backlog, falhas, Wi-Fi, NTP, AEAD) só existiam na serial. O gateway agora os
posta a cada 30 s, sem retry e sem depender de NTP (o servidor carimba a
chegada). A URL deriva de `BACKEND_URL` (`/frames` → `/heartbeat`).

**Swagger** (`/docs`) vem do FastAPI; os campos ganharam descrições.

---

## Adendo 2026-10-01: Railway avaliado e adiado

Para coletar por dias sem o notebook, foi avaliado hospedar a API no Railway
(plano Hobby, US$ 5 por mês, com consumo medido de ~US$ 1). Ao contrário do
Supabase avaliado em 19/09, o Railway não hiberna o serviço, e as outras duas
objeções daquele adendo perderam força: a coleta já depende de internet para o
NTP, e o TLS cabe no gateway (RAM em 24%). A decisão, por ora, é **continuar
local**. Plano completo, custo medido, escolha do banco (SQLite em volume) e
pré-requisitos em `docs/plano-railway.md`.

---

## Adendo 2026-10-08: medidas de tempo por quadro e agregados no SQL

**Quatro colunas opcionais em `frames`**: `delivery_ms`, `aead_cycles`,
`aead_us` e `sec_call_us` (o que cada uma mede está no ADR-013). `init()`
acrescenta as colunas a um banco antigo com `ALTER TABLE ... ADD COLUMN`:
nenhuma linha muda, e as coletas anteriores ficam com `NULL`. `GET /frames`
devolve também `ingest_delay_ms`, calculado na consulta, e `GET /stats` ganhou
o bloco `timing` (n, média, mínimo e máximo de cada medida).

**Reenvio completa medida de tempo que falta, e só isso.** `POST /frames`
continua sem alterar o que já está gravado, com uma exceção: se o quadro já
existe e ainda não tem `aead_cycles`, `aead_us` ou `sec_call_us`, o reenvio os
preenche. A resposta ganhou `filled`. Valor já gravado não é sobrescrito, e
`delivery_ms` fica de fora (é da entrega, e a que conta é a primeira). Motivo:
a sessão de 08/10 foi coletada antes de o gateway enviar as medidas, que
estavam só no log serial; reler o log com `tools/replay_csv.py` leva as medidas
para as mesmas linhas, sem duplicar e sem trocar `source` nem `rx_ts_utc`.
Só fazer isso com a coleta parada: um quadro do log que ainda não chegou pela
rede entraria como `serial`, e o envio do gateway seria ignorado depois.

**Agregados calculados no SQLite.** `/stats` e `/sessions` não carregam mais a
sessão em Python: cadência e buracos saem de uma função de janela (`LAG`), e a
janela de tempo é filtrada no SQL, com o índice novo em
`(gateway_id, session_id, dev_id, rx_ts_ms)`. Era o pré-requisito 3 do
`docs/plano-railway.md`. A janela passou a contar para trás a partir do último
quadro da sessão, não de agora.

**Os testes não tocam mais no banco de coleta.** `app.main` cria a aplicação ao
ser importado, e isso abre o `lora.db` da pasta atual. Rodar o `pytest` de
dentro de `backend/` em 08/10 aplicou a migração no banco real, com a coleta em
andamento. Não houve perda (só `ADD COLUMN`; conferido: as três sessões com as
mesmas contagens), mas não devia acontecer: `tests/conftest.py` agora aponta
`LORA_DB` para um arquivo temporário antes de qualquer importação. Cópia do
banco feita no mesmo dia em `backend/backups/`.
