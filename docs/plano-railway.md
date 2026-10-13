# Plano: coleta automatizada com backend no Railway

- **Estado:** planejado em 2026-10-01 e **adiado**. A coleta continua local, com
  a API no notebook. Este documento guarda o plano para quando for retomado.
- **Objetivo:** coletar por dias sem ninguém olhando e sem o gateway preso ao PC;
  dar ao orientador e à frente de ML acesso remoto ao dashboard e aos dados;
  trocar o HTTP em claro por TLS.

## Por que hoje a coleta depende do notebook

O gateway já entrega os quadros pelo Wi-Fi: em 24/09, os 857 quadros chegaram à
API como `live`. O cabo USB servia para alimentar a placa e capturar o log
serial. O que prende a coleta ao notebook:

- a API roda nele, e o IP dele muda a cada sessão no hotspot, enquanto o
  `BACKEND_URL` é fixado na compilação do gateway;
- sem alguém capturando a serial, uma queda da API ou da internet maior que
  ~43 min (o backlog de 512 quadros em RAM no gateway) perde quadros de vez.

## Custo

Preços conferidos em 2026-10-01 (fontes no fim):

| Plano | Mensalidade | Consumo incluído | Observação |
|---|---|---|---|
| Trial | 0 | US$ 5 únicos, 30 dias | o que acontece depois não está documentado |
| Free | 0 | US$ 1 por mês | se o crédito zera, os serviços param: inviável para coleta sem supervisão |
| **Hobby** | **US$ 5** | **US$ 5 por mês** | consumo acima de US$ 5 é cobrado à parte |

Tarifas de consumo: memória US$ 10 por GB-mês; CPU US$ 20 por vCPU-mês; volume
US$ 0,15 por GB-mês; tráfego de saída US$ 0,05 por GB.

Consumo medido em 2026-10-01 com uma cópia temporária da API
(`tools/medir_api.py`, no Windows), simulando o gateway e uma semana de dados
(120.960 quadros). Duas rodadas no mesmo dia: a memória se repete, a CPU
varia até 2,5 vezes entre rodadas no Windows, e a tabela mostra a faixa.

| Medida | Valor |
|---|---|
| Memória parada | 54 MB |
| Memória com tráfego e uma semana de dados | 60 a 63 MB |
| Memória depois de usar o dashboard | 90 a 98 MB (pico de 158 MB) |
| CPU por requisição do gateway (quadro ou heartbeat) | 9 a 23 ms |
| Banco | ~22 MB por semana |
| CPU por atualização do dashboard, com uma semana de dados | 2 a 3 s |
| `/stats` da semana inteira | 1,3 a 2,2 s |

Estimativa mensal: memória US$ 0,55 a 0,95; CPU do gateway US$ 0,04 a 0,11;
banco e tráfego, centavos. **Consumo total ~US$ 1; preço US$ 5 no Hobby** (cerca de
R$ 30, conforme câmbio e IOF do cartão). No semestre (outubro a dezembro):
US$ 15, ou ~US$ 10 usando o Trial no primeiro mês.

O único item que passa dos US$ 5 é o dashboard com o código atual: aberto o
tempo todo, soma US$ 5,50 a 7 por mês com uma semana de dados, mais conforme a
sessão cresce, e por aba aberta (ver pré-requisito 3).

## Banco: SQLite em volume (recomendado)

| | SQLite em volume | Postgres do Railway |
|---|---|---|
| O que é | o mesmo arquivo de hoje, num disco persistente ligado à API | serviço de banco separado no projeto |
| Mudança no código | nenhuma: `LORA_DB=/data/lora.db` | reescrever `db.py` (dialeto) e adaptar os testes |
| Rodar no notebook sem internet | igual a hoje | exige Postgres local |
| Custo a mais | nenhum | um serviço a mais, dentro dos US$ 5 |
| Acesso da frente de ML | CSV por link com senha; o pandas lê direto | conexão direta; acesso de fora do Railway pago como tráfego |
| Backup | manual e automático do volume, em todos os planos | idem |

Recomendação: SQLite em volume. O mesmo código roda no notebook e na nuvem; o
ADR-008 já registra que Postgres é complexidade antecipada para 17 mil linhas
por dia; o esquema é o mesmo, então a migração continua possível depois.

Limites dos volumes no Railway: uma única instância por serviço (basta para
nós); alguns segundos fora do ar a cada novo deploy (a fila do gateway cobre);
5 GB no Hobby (anos de coleta a 22 MB por semana); imagens que rodam como
usuário não root podem precisar de `RAILWAY_RUN_UID=0` para escrever no volume.

## Pré-requisitos (valem também para a coleta local)

Fazer antes de qualquer coleta longa, na nuvem ou no notebook.

1. **Gravar o gateway com heartbeat HTTP.** Compila desde 24/09 e nunca foi
   gravado: o banco tem 0 heartbeats, e o painel Segurança do dashboard fica
   vazio.
2. **Tirar a gravação do contador do caminho cronometrado do nó.**
   `fcnt_store.next()` grava a NVS entre o instante agendado e a transmissão, e
   isso atrasa ~4 ms o quadro com `fcnt` múltiplo de 32. Em 24/09, os 13
   intervalos de 5004 ms caem em `fcnt % 32 == 0` e os 12 de 4996 ms em
   `fcnt % 32 == 1`; em 23/08, sem persistência, só há 4999 e 5001 ms. No
   dataset, é um artefato a cada 160 s no `inter_arrival_ms`, de quase 3 desvios
   padrão. Correção: reservar o próximo bloco depois da transmissão, mantendo o
   invariante "todo fcnt entregue é menor que o teto gravado".
   **Resolvido no caminho Ascon** (ADR-013): o nó cifra o quadro seguinte logo
   depois de cada TX. O caminho AES, mantido só para comparação, continua
   como estava.
3. **Consultas do dashboard.** `/stats` lê a sessão inteira e filtra a janela em
   Python; `/sessions` reclassifica todos os quadros a cada chamada. Filtrar a
   janela no SQL (índice em `gateway_id, session_id, dev_id, rx_ts_ms`) e
   guardar o resumo por sessão em vez de recalculá-lo a cada atualização.
   **Resolvido em 2026-10-08** (adendo do ADR-008): os agregados são calculados
   no SQLite, com o índice. O resumo por sessão ainda é recalculado a cada
   chamada de `/sessions`, agora no banco; guardar o resumo fica para quando
   houver sessões de dias.
4. **Exportação de CSV a partir do banco**, por sessão. Hoje o CSV sai do log
   serial, que sem PC não existe.
5. **Registro na flash do gateway**, no lugar do log serial como registro de
   verdade. Anel em LittleFS na partição de 1,5 MB que o `default_8MB.csv` já
   reserva; com ~24 bytes por quadro, ~3 dias; sem a partição `app1` (segunda
   partição de atualização OTA, que não usamos), mais de uma semana. Os quadros
   que não chegaram à API são reenviados dela como `backfill`.
6. **Nó na tomada** em coletas longas: muitos powerbanks desligam sozinhos
   quando a corrente é baixa, e essas coletas não medem autonomia.

## Trabalho específico do Railway

**Backend**

- Deploy da pasta `backend` com
  `uvicorn app.main:app --host 0.0.0.0 --port $PORT`; `/health` como
  verificação de saúde, sem expor o caminho do banco na resposta.
- Volume montado em `/data` e `LORA_DB=/data/lora.db`.
- Senha nas leituras: dashboard, `GET /frames`, `/sessions`, `/stats`,
  `/heartbeat`, `/docs` e `/openapi.json` (autenticação HTTP Basic sobre TLS,
  nativa no navegador). O gateway continua escrevendo com `X-Api-Token`.
- Token forte nas variáveis do Railway e no `wifi_secrets.h`.

**Gateway**

- HTTPS com `WiFiClientSecure` e o certificado raiz da cadeia do domínio
  publicado, conferido no momento da implementação. Nunca `setInsecure()`.
- Heartbeat esperando o NTP: sem hora certa o certificado não valida.
- Reaproveitar a conexão (keep-alive) para não negociar TLS a cada quadro.
- `BACKEND_URL` com o domínio `https://<app>.up.railway.app/frames` e Wi-Fi
  fixo com internet (roteador de casa); o hotspot do celular não serve para
  dias seguidos, e rede de faculdade com portal de login ou eduroam complica.

**Documentação**

- Adendo ao ADR-008 revendo o local-first. Os três motivos do adendo de 19/09
  não se aplicam ao Railway: a coleta já exige internet para o NTP; o TLS é
  viável (RAM do gateway em 24%); o Railway não hiberna o serviço.
- Texto do TCC: na Parte 4, trocar o parágrafo 3 pela variante "nuvem" já
  escrita em `docs/revisao-tcc/parte4-cap4-especificacao.md`; na Parte 6, tirar
  a nuvem do trabalho futuro.

**Usuário**

- Criar a conta (Trial), conectar o repositório, definir a pasta `backend`,
  criar o volume em `/data` e as variáveis (`LORA_DB`, `LORA_API_TOKEN`, senha
  de leitura) e gerar o domínio.
- Gravar o gateway novo e deixá-lo na tomada, no Wi-Fi de casa.

## Ordem de execução

1. Pré-requisitos 1 e 2: pequenos, e já permitem uma coleta longa local sem o
   artefato do contador.
2. Pré-requisitos 3 e 4.
3. Backend no Railway, validado antes de mexer no gateway: navegador e
   `py tools/replay_csv.py data/integracao-2026-09-24.csv --api https://<app>.up.railway.app --token <token>`.
4. TLS no gateway e troca do `BACKEND_URL`.
5. Pré-requisito 5 (flash) e coleta longa.

## Fontes consultadas em 2026-10-01

- Preços: https://railway.com/pricing
- Planos e cobrança: https://docs.railway.com/reference/pricing/plans
- Volumes: https://docs.railway.com/reference/volumes
- PostgreSQL: https://docs.railway.com/guides/postgresql
