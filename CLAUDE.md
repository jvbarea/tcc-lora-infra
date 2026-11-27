# Infraestrutura LoRa — TCC

Protótipo de rede de sensores LoRa para um TCC sobre detecção de anomalias em
redes LoRaWAN. Este repositório é a **frente de infraestrutura**: firmware do nó
sensor e do gateway. As frentes de criptografia (Ascon-128a) e de machine
learning (ARIMA/RNN/LSTM) são desenvolvidas separadamente, mas as decisões aqui
precisam ser compatíveis com elas.

## Hardware

4x **Heltec WiFi LoRa 32 V3** (ESP32-S3FN8 + SX1262, variante HF 863–928 MHz):
duas antigas (A e B) e duas novas (N1 e N2), que chegaram em 16/11/2026. Desde
16/11 o enlace roda nas novas: N1 é o `gateway`, N2 é o `node`.

As quatro são fisicamente idênticas. O MAC de fábrica é o único jeito confiável
de distinguir uma da outra: o firmware imprime ele no boot e o `read_mac` do
esptool lê sem gravar nada.

| Placa | efuse MAC | `SER` | Papel | Estado |
|---|---|---|---|---|
| N1 | `8C32698FEE68` | `0001` | **`gateway`** (desde 16/11) | ✅ viva. Bring-up 17/17 em 16/11; `gateway_ascon` no ar, Wi-Fi e NTP ok |
| N2 | `1C1EC48FEE68` | vazio | **`node`**, `dev_id` 1 (desde 16/11) | ✅ viva. Bring-up 17/17 e `test_ascon_link` 14/14 em 16/11; provisionada em 16/11 |
| A | `B446D609AF70` | `0001` | sem papel (foi `gateway` até 22/10) | ❓ não verificada depois do incidente de bancada de 22/10 |
| B | `4815D409AF70` | vazio | sem papel (foi `node` até 22/10) | ❓ não verificada depois do incidente de 22/10. Tem chave Ascon própria na NVS |

**O campo `SER` do CP2102 não identifica a placa.** N1 tem `SER=0001` como a A,
e N2 tem `SER=` vazio como a B; a N1 cai inclusive na mesma COM6 da A. Os
números de COM também trocam ao replugar. Só o MAC decide:
`py -m platformio pkg exec -p tool-esptoolpy -- esptool.py --port COMx read_mac`.

O esptool mostra o MAC em ordem de bytes invertida em relação ao firmware:
`68:ee:8f:69:32:8c` é a N1, `68:ee:8f:c4:1e:1c` é a N2, `70:af:09:d6:46:b4` é a
A e `70:af:09:d4:15:48` é a B. Não são placas diferentes.

A chave Ascon em `gateway/src/node_keys.h` é a da N2 desde 16/11/2026. O bloco
anterior (placa B) está em backup fora do repositório, em
`%USERPROFILE%\node_keys.B-antiga.h`; se a B voltar a ser o nó, é esse bloco
que volta para o `node_keys.h`. Pendente: diagnosticar A e B (passo 1 de
`docs/t01-placas-novas.md`).

Pinagem (do manual do fabricante — está em `firmware/libs/lora_contract/src/board_config.h`, use de lá,
não redescubra):

| Função | GPIO |
|---|---|
| LoRa NSS / SCK / MOSI / MISO | 8 / 9 / 10 / 11 |
| LoRa RST / BUSY / DIO1 | 12 / 13 / 14 |
| OLED SDA / SCL / RST | 17 / 18 / 21 |
| Vext Ctrl (**ativo em LOW**) | 36 |
| LED branco onboard | 35 |
| Botão PRG | 0 |
| VBAT ADC / ADC Ctrl | 1 / 37 |

## Decisões já tomadas — não reabrir sem discutir

- **LoRa P2P, não LoRaWAN — e NÃO por falta de hardware.** O LoRaWAN 1.0.4
  obriga AES-128 na camada MAC; implementá-lo deixaria o Ascon sem lugar (só
  redundância). O P2P é o espaço de projeto onde a pergunta de pesquisa existe.
  Reforços: o network server (ADR, dedup) transforma as próprias features sob
  estudo; as features de detecção são metadados de recepção, independentes de
  arquitetura; anomalias rotuladas exigem controlar as duas pontas. **Nunca usar
  custo como justificativa.** Limitação a declarar: ataques específicos do
  LoRaWAN (join replay, forja de MIC, ADR) ficam fora do escopo. Ver ADR-001 e
  `docs/dossie-tcc.md` §4.
- **916.8 MHz** — canal 8 da sub-banda 2 do plano AU915, dentro da faixa de
  radiação restrita autorizada pela ANATEL (915–928 MHz).
- **TX 5 dBm em bancada.** A placa faz 21 dBm, mas com as duas na mesma mesa isso
  satura o receptor e o RSSI vira lixo. Como RSSI é variável de entrada do
  modelo, medir errado agora contamina o dataset. Só suba nos testes de alcance.
- **Payload lógico binário fixo de 10 bytes** (`node_payload_t`) — offsets
  travados por teste. **Não troque por JSON.**
- **Quadro v2 no ar = 26 bytes** (ADR-012): cabeçalho `version|dev_id|fcnt` em
  claro como *associated data* do AEAD, app cifrada, tag de 16. Nonce derivado
  de `(dev_id, fcnt)`, nunca transmitido. **Invariante:** `(chave, dev_id, fcnt)`
  nunca se repete → o `fcnt` do nó tem de sobreviver a reinício (NVS/RTC).
- **LoRaWAN 1.0.4 é o modelo de referência** (ADR-011). Terminologia: LoRaWAN é
  a camada MAC versionada; LoRa é a modulação, sem versão.
- **Ordem no gateway:** `replay_check` → `frame_decode` → `replay_commit`. A
  janela só avança depois que a tag confere (senão forja com `fcnt` alto trava
  o nó legítimo).
- **`fcnt` é consumido ANTES do TX e nunca volta** (o nonce já foi usado na
  cifragem). Persistido em NVS a cada 32 (`fcnt_store.h`); no boot recomeça no
  teto gravado → reinício do nó vira buraco de até 32 no `fcnt`, nunca replay.
- **Salto de `fcnt` por reinício NÃO é perda.** Reinício do nó pula para o próximo
  múltiplo de 32 (`fcnt_store`). Perda de RF: intervalo ≈ (faltam+1) × período.
  Salto: intervalo menor e `fcnt` novo múltiplo de 32. Em 2026-09-24 o
  `/sessions` reportou `lost 33` que era um salto (126→160 em 14,7 s), não perda.
  O ETL e o `/sessions` ainda não fazem essa distinção.
- **Janela anti-replay do gateway vive em RAM** — reinício do gateway abre uma
  janela até o primeiro quadro válido. Limitação declarada; NVS no gateway é
  trabalho futuro.
- **Ascon pela biblioteca AsconSecure do Felipe; AES-GCM intocado, só para
  comparação** (ADR-013). Envs separados: `node_ascon`/`gateway_ascon` são o
  padrão (sem `-e`), `node`/`gateway` são o AES. Quadro v3 = 26 B: cabeçalho
  `versão|dev_id` autenticado como dado associado + pacote da biblioteca
  (`contador 4|dados 4|tag 16`); o contador dela é o `fcnt`. Chave por nó,
  gerada na placa pelo `firmware/provision`; o bloco impresso vai em
  `gateway/src/node_keys.h`, **fora do git**. Anti-replay da biblioteca, na
  NVS do gateway. O nó cifra o quadro seguinte logo após cada TX, para a NVS
  e a cifra não entrarem no `inter_arrival_ms`. **Não editar** `libs/ASCON`
  nem `libs/AsconSecure`: mudanças vêm do Felipe. **Não baixar outra
  biblioteca Ascon.** Nó e gateway têm de estar no MESMO caminho.
- **RadioLib + ThingPulse SSD1306.** Não usar a biblioteca `Heltec_ESP32`, que
  conflita com essa abordagem.

## Schema do log do gateway — crítico

O gateway emite uma linha JSON por quadro recebido com: `dev_id`, `fcnt`,
`rssi`, `snr`, `freq_mhz`, `sf`, `bw_khz`, `cr`, `rx_ts_ms`,
`inter_arrival_ms`, `temp_c`, `lux`.

Esses campos não são arbitrários. A seção 3.2.2 do TCC define como variáveis
candidatas dos modelos de detecção: **RSSI, SNR, FCnt, inter-arrival time e data
rate** — todos metadados de *recepção*, não dados de aplicação. Manter esse
schema é o que permite comparar os dados coletados em campo com o dataset
público Tour Perret sem retrabalho de ETL.

**Ao mexer no gateway, nunca remova nem renomeie esses campos.**

As medidas de tempo por quadro (`delivery_ms`, `aead_cycles`, `aead_us`,
`sec_call_us`, adendo de 08/10 do ADR-013) vão **só no objeto HTTP**, depois
desses 12, e são opcionais. A linha serial continua com os 12.

### Convenção do log

Linhas de dado começam com `{`. Todo o resto — heartbeat, erro, quadro
descartado, CRC inválido — começa com `#`. A regra de ETL é uma só: parseie as
linhas que começam com `{`, ignore as demais. É por isso que o filtro `time` do
monitor serial não pode ser usado: ele prefixaria timestamp em tudo e quebraria
essa distinção.

`inter_arrival_ms` vem como `null` no primeiro quadro de cada sessão, porque não
existe intervalo anterior. Emitir `0` inventaria um dado — e um intervalo zero é
exatamente o que um detector marcaria como anomalia. O ETL descarta a primeira
amostra de cada sessão.

## Estrutura

Dois projetos PlatformIO **independentes**, com um contrato compartilhado:

```
firmware/
  libs/lora_contract/         # CONTRATO — cópia única, nunca duplicar
    src/board_config.h        #   pinagem e TCXO (propriedade da placa)
    src/protocol.h            #   freq/SF/BW/CR, sync word, node_payload_t
    src/radio_init.h          #   init do SX1262, idêntico nas duas pontas
    src/aead.h                #   AEAD do caminho AES: AES-128-GCM (o bloco HAVE_ASCON é esboço obsoleto, ADR-013)
    src/frame.h               #   quadro v2: cabeçalho em claro (AD) + nonce derivado
    src/replay.h              #   janela anti-replay (check antes, commit após auth)
    src/fcnt_store.h          #   fcnt persistido em NVS com salto no boot (invariante do nonce)
  libs/gateway_core/          # lógica PURA do gateway, testável sem rádio/Wi-Fi
    src/rx_record.h           #   POD que atravessa a fila entre núcleos
    src/dev_tracker.h         #   inter_arrival + sessão por dev_id (null na regressão)
    src/serialize.h           #   a ÚNICA definição do JSON (serial = 12 campos; HTTP = superconjunto)
    src/timefmt.h             #   epoch ms -> ISO-8601 UTC
  libs/ASCON/                 # núcleo Ascon da frente de cripto: cópia SEM modificação (ver ORIGEM.md)
  libs/AsconSecure/           # camada do Felipe: chave por nó, contador e anti-replay na NVS (idem)
  libs/ascon_link/            # quadro v3 (26 B): nosso cabeçalho como dado associado + pacote AsconSecure
  provision/                  # exemplo Provisionamento da AsconSecure: gera a chave do nó (UMA vez)
  node/     src/main_ascon.cpp  (env node_ascon, PADRÃO)   # TX periódico, Ascon
            src/main.cpp        (env node)                 # idem, AES-GCM: comparação, intocado
  gateway/  src/main_ascon.cpp  (env gateway_ascon, PADRÃO) # núcleo 1: RX + JSON na serial, Ascon
            src/main.cpp        (env gateway)               # idem, AES-GCM: comparação, intocado
            src/node_keys.h.example           # copiar para node_keys.h (gitignored): bloco do provision
            src/log/diag_print.h              # Print -> serial_log_diag: log de bibliotecas sai com '#'
            src/net/uplink.*                  # núcleo 0: Wi-Fi, NTP, fila, POST em lote, backlog
            src/net/wifi_secrets.h.example    # copiar para wifi_secrets.h (gitignored)
            src/log/serial_log.*              # serial sob mutex ('{' nunca é cortado por '#')
  power_bench/                # estados de consumo conhecidos, p/ medir energia
  tests/test_board/           # bring-up (Unity) — a MESMA suíte nas duas placas
  tests/test_frame/           # quadro v2 + AEAD + anti-replay (14 asserções, sem rádio)
  tests/test_gateway/         # gateway_core: JSON byte a byte, sessões, ISO-8601 (16 casos)
  tests/test_fcnt_store/      # fcnt sobrevive a reinício sem reuso (4 asserções, usa a NVS)
  tests/test_ascon_link/      # quadro v3 + AsconSecure numa placa só, sem rádio (14 testes, usa a NVS)
backend/                      # FastAPI + SQLite: /frames /sessions /stats /heartbeat; dashboard em /; Swagger em /docs
  app/gaps.py                 #   regra única: salto por reinício × perda de RF (usada também pelo ETL)
  app/static/index.html       #   dashboard (somente leitura, sem CDN)
tools/analyze_log.py          # ETL do log do gateway: métricas + export CSV
tools/analyze_range.py        # teste de alcance: entrega, RSSI e SNR por ponto (uma religada = um bloco de 32)
analise/                      # notebooks
docs/                         # arquitetura, protocolo, ADRs
data/                         # datasets processados — VERSIONADOS
logs/                         # logs brutos de coleta — fora do git
```

Cada projeto acha o contrato por `lib_extra_dirs = ../libs`, e a suíte de testes
por `test_dir = ../tests` (que é opção de `[platformio]`, **não** de `[env:...]`
— em `[env:]` o PlatformIO ignora com um aviso e depois falha procurando
`./test`).

**Nunca copiar `protocol.h` para dentro de um dos projetos.** Divergência de
frequência, SF, BW, CR, sync word ou layout de payload entre as pontas não gera
erro de compilação: gera "o gateway parou de receber", sem mensagem nenhuma. Dentro de
cada projeto, o `build_src_filter` do `platformio.ini` escolhe o `main` do
caminho: `main_ascon.cpp` nos envs `*_ascon`, `main.cpp` nos de AES.


## Comandos

Rodam da raiz do repositório, com `-d` apontando o projeto:

```powershell
py -m platformio run -d firmware/node               # sem -e = Ascon (node_ascon)
py -m platformio run -d firmware/gateway            # sem -e = Ascon (gateway_ascon)
py -m platformio run -d firmware/node    -e node    # AES-GCM, comparação
py -m platformio run -d firmware/gateway -e gateway # AES-GCM, comparação

# Ascon, uma vez por nó: gera a chave na placa do nó (hoje N2) e imprime o bloco do gateway.
# O bloco sai UMA vez, 0,5 s depois do boot: com o monitor aberto, apertar RST.
py -m platformio run -d firmware/provision -t upload --upload-port COM10
py -m platformio device monitor -p COM10 -b 115200  # copiar o bloco para gateway/src/node_keys.h

py -m platformio run  -d firmware/gateway -t upload --upload-port COM6
py -m platformio run  -d firmware/node    -t upload --upload-port COM10
py -m platformio device monitor -p COM6 -b 115200
py -m platformio device monitor -p COM6 -b 115200 -f log2file   # coleta
py -m platformio device list

py -m platformio test -d firmware/gateway --upload-port COM6    # bring-up
py -m platformio test -d firmware/gateway -f test_frame --upload-port COM6  # quadro v2
py -m platformio test -d firmware/node -f test_ascon_link --upload-port COM10  # quadro v3, AsconSecure
```

Backend (PC): `py -m venv backend\.venv`, instalar `fastapi uvicorn pydantic pytest httpx`,
`cd backend && .venv\Scripts\python -m pytest -q`, servir com `uvicorn app.main:app`.
Teste sem placa: `py tools\replay_csv.py data\baseline.csv --start 2026-08-23T17:03:13-03:00`
— deve dar 2 sessões, 989 quadros e 0 perdidos na longa, igual ao `analyze_log.py`.
Ver `backend/README.md`.

Sessão de integração (nó + gateway + servidor + Ascon): `docs/runbook-integracao.md`.

Baixo consumo: ambiente `node_ascon_lp` (`-D LOW_POWER=1` em `main_ascon.cpp`):
sono leve entre envios, rádio dormindo e CPU a 80 MHz. Criado em 26/11 depois
da medição de energia; compila, mas ainda não foi validado nem medido na placa.
Não é o firmware das coletas.

Teste de alcance: `docs/teste-alcance.md`. Ambientes `node_range`,
`node_range_sf12`, `node_range_low`, `node_range_sf12_low` (nó envia 32 quadros
por energização e para com o LED fixo) e `gateway_ascon_sf12`. SF e potência
entram por `-D LINK_SF` e `-D LINK_TX_DBM` no `protocol.h`, com teto de 5 dBm.
Análise por religada em `tools/analyze_range.py` (não usar o `analyze_log.py`
nesse registro) e figura em `analise/fig_alcance.py`. Não são firmware de
coleta: regravar `node_ascon` e `gateway_ascon` depois.

Dashboard: `http://localhost:8000/` (servidor rodando). Swagger: `/docs`.

Gateway com uplink: copiar `firmware/gateway/src/net/wifi_secrets.h.example` para
`wifi_secrets.h` e preencher SSID, senha, `BACKEND_URL` (IP do PC) e token. Servir com
`uvicorn app.main:app --host 0.0.0.0 --port 8000` — e liberar a porta 8000 no firewall
do Windows, que bloqueia entrada da LAN por padrão. O heartbeat do gateway mostra
`wifi ok ntp ok` e os contadores do uplink; `GET /sessions` no PC confirma a chegada.

A suíte de bring-up **sobrescreve o firmware da placa**. Depois de rodá-la,
regrave o `node` ou o `gateway`.

Ambiente: **Windows + PowerShell** (não WSL — o WSL2 não enxerga USB serial sem
usbipd, e o ESP32-S3 reseta a porta durante o upload).

**Há dois PIO Core instalados:** o terminal usa 6.1.19 (pip) e a extensão do
VS Code usa 6.2.0 (`~/.platformio/penv`). Build pela IDE e pelo terminal podem
divergir. Alinhar com `py -m pip install -U platformio`.


## Checkpoint

**Fase atual (desde 08/11/2026): monografia e defesa.** Feira em 15/12 e
banca em 16 a 18/12. Leia `docs/plano-monografia-defesa.md` (tarefas por
identificador) e `docs/diagnostico-monografia-2026-11-08.md` (problemas da
monografia, fatos e números de referência, interfaces entre as frentes,
argumento de motivação). A cópia da monografia está em
`../implementacao-tcc/monografia/`.

**T0.1 em 16/11/2026: enlace Ascon retomado nas placas novas** (N1 gateway, N2
nó; tabela na seção Hardware). Coleta de retomada em
`data/retomada-2026-11-16.csv`: 140 quadros em 11,6 min, perda 0, cadência
4999,99 ms (desvio 0,23), RSSI médio -17,1 dBm, `replay 0, auth 0, crc 0`,
`entregues` igual a `rx`. O nó ficou no USB do notebook, não em powerbank. O
`wifi_secrets.h` aponta para a rede de casa (2,4 GHz) e para o IP do notebook
nela; em outra rede, trocar SSID, senha e `BACKEND_URL`. **Pendente:** as
placas A e B não estavam à mão em 16/11 e o estado delas depois do incidente
de 22/10 continua desconhecido; a terceira placa do T0.4 depende disso.

**Leia primeiro `docs/checkpoint-2026-09-24.md`**: estado ao fim da sessão de
integração de 24/09. Depois dele: o caminho Ascon (ADR-013) foi ao ar em
08/10, com heartbeat HTTP, e o dashboard ganhou os gráficos de tempo
(decifragem, validação no gateway, entrega). O gateway que envia essas
medidas compila mas ainda não foi gravado; ver os adendos de 08/10 do ADR-013
e do ADR-008.

Revisão do texto do TCC (LaTeX no Prism, cópia local em `../TCC - ML + LoRa +
Segurança/`): plano por partes em `docs/plano-revisao-texto-tcc.md`. Regras:
sem travessão; "LoRa ponto a ponto" para a implementação; a cópia local é só
leitura, entregar trechos para colar no Prism.

Coleta automatizada com backend no Railway: planejada e adiada em 01/10; a
coleta continua local. Plano, custo medido e pré-requisitos (incluindo o atraso
do contador do nó a cada 32 quadros) em `docs/plano-railway.md`.

Ascon (ADR-013): integrado em 01/10 a 07/10 com a biblioteca do Felipe. Os
cinco firmwares compilam (`provision`, `node_ascon`, `node`, `gateway_ascon`,
`gateway`). `test_ascon_link` passou na placa B em 07/10 (14 de 14; a saída foi lida pelo
monitor serial, porque o executor de teste do PlatformIO não a mostrou). Falta
provisionar a placa B, criar `node_keys.h` e gravar os dois lados.

## Marcos

| # | Objetivo | Critério de aceite | Status |
|---|---|---|---|
| 1 | Toolchain + upload | Blink no GPIO35 funciona **nas duas placas** | ✅ |
| 2 | Rádio inicializa | Serial mostra `radio OK: 916.8 MHz SF7...` | ✅ |
| 3 | Enlace ponta a ponta | Gateway imprime JSON com RSSI e SNR | ✅ |
| 4 | Sensores reais | `temp_c` e `lux` param de ser senoides | ⬜ |
| 5 | Wi-Fi + HTTP + API | Backend recebe e persiste (RF3–RF6) | ✅ 2026-09-24: 95 quadros via Wi-Fi → API → SQLite, todos `live` |
| 6 | Medição de energia | Tabela por estado + energia por TX e por cifra | 🟡 2026-11-26: rádio e quadro com cifra medidos na N1 com `radio_burst` (12,5 mJ por quadro em SF7 e 5 dBm; sem cifra, Ascon e AES empatam). Registro em `docs/medicao-energia-2026-11-26.md`. Falta repetir com três capturas e CSV, rádio dormindo e repouso profundo |
| 7 | Segurança do enlace | Quadro v2 (AEAD) + anti-replay no nó e no gateway | ✅ AES-GCM no ar em 2026-09-24 (cadência 4999,99 ± 1,49 ms). 🟡 Ascon (AsconSecure, quadro v3) compila desde 2026-10-01; no ar pendente |

O Marco 6 é independente dos demais e roda com **uma placa só**. Protocolo de
bancada em `docs/metodologia-energia.md`, decisões em `docs/decisoes/010-*.md`.
A medição real exige **USB desconectado** (laço de terra curto-circuita o
shunt), então a serial fica desabilitada e o estado é sinalizado por pulsos no
GPIO 2.

Atualize o status aqui conforme avançarmos.

## Armadilhas desta placa

- **OLED não acende:** GPIO36 (Vext) precisa ir para LOW. Ativo em nível baixo.
- **TX fraco / alcance ridículo:** falta `radio.setDio2AsRfSwitch(true)`. O DIO2
  comuta o switch de antena nesta placa.
- **`radio.begin()` dá timeout:** a V3 tem TCXO alimentado pelo DIO3. O parâmetro
  de tensão do TCXO (1.8 V) precisa estar presente; com 0.0 o oscilador não parte.
- **Upload dá timeout:** segure PRG, toque RST, solte PRG (modo download).
- **Erro de acesso à COM:** o monitor serial está segurando a porta. Feche antes.
- **Firewall do Windows bloqueia a porta 8000 vinda da LAN.** O gateway conecta no
  Wi-Fi, o heartbeat diz `wifi ok ntp ok`, e todo POST falha. Liberar a porta (regra de
  entrada TCP 8000) ou o backlog só cresce.
- **Abrir o monitor serial RESETA a placa.** O CP2102 pulsa DTR/RTS ao abrir a
  porta. Numa coleta isso zera o `fcnt` e cria uma descontinuidade no dataset —
  foi o que aconteceu no baseline de 23/08/2026. **Não monitore o nó durante uma
  coleta**: o log do gateway já basta (o `fcnt` distingue perda de RF de falha de
  TX sozinho). Nó em coleta deve rodar de powerbank.
- **Nunca energizar sem a antena IPEX conectada** — degrada o PA do SX1262.
- **Apagar a flash inteira do nó (`pio run -t erase`) apaga a chave do Ascon.**
  Gravar firmware por cima NÃO apaga. Se apagar: `firmware/provision` de novo e
  trocar o bloco em `gateway/src/node_keys.h`.
- **Nó e gateway em caminhos diferentes (AES × Ascon):** o gateway descarta
  tudo com `quadro versao N descartado`. Gravar os dois com o mesmo caminho.
- **Nó piscando 2 vezes longas:** sem chave na NVS (não provisionado).
- **`pio test` parado em `Testing...`:** aconteceu na B (07/10) e na N2 (16/11),
  as duas com `SER=` vazio; na N1 o executor funcionou. O firmware de teste já
  está gravado: abrir o monitor e apertar RST mostra o resultado.
- **Monitor do `firmware/provision` em branco:** o bloco da chave é impresso
  uma única vez, 0,5 s depois do boot. Apertar RST com o monitor aberto.
- **Há um esqueleto vazio `implementacao-tcc/firmware/gateway/src`** (de 12/09).
  O `node_keys.h` e o `wifi_secrets.h` de verdade ficam só neste repositório;
  no outro eles não estão no `.gitignore`.

## Como quero trabalhar

- Progressão hardware-first: validar cada camada física antes de subir para a
  próxima. Não pular marcos.
- Ao propor mudanças, explicar o *porquê* técnico, não só o código.
- Sinalizar quando uma decisão de implementação tiver impacto no **texto do
  TCC** (justificativas, seções que precisam ser ajustadas, dados que viram
  tabela). Isso importa tanto quanto o código funcionar.
- Código em inglês, comentários em português.
- Placeholders e trabalho futuro marcados com `TODO(marco N)` ou
  `TODO(seção X.Y)` referenciando o TCC.
