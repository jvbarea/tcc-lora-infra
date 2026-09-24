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
