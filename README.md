# tcc-lora-infra

Bancada de rede de sensores **LoRa ponto-a-ponto** para um TCC sobre **detecção
de anomalias em redes LoRaWAN**. Este repositório é a **frente de
infraestrutura**: firmware do nó sensor, firmware do gateway, ferramentas de ETL
e o backend de ingestão.

> **A implementação é LoRa P2P, não LoRaWAN.** O LoRaWAN entra como *modelo de
> referência conceitual*. Não há gateway multicanal nem network server: as duas
> placas conversam diretamente. O motivo não é apenas falta de hardware — é
> controle experimental, porque detecção de anomalias exige anomalias rotuladas,
> e isso exige controlar as duas pontas. O raciocínio completo, com as
> alternativas descartadas, está em
> [ADR-001](docs/decisoes/001-lora-p2p-em-vez-de-lorawan.md).

<sub><b>EN:</b> Point-to-point LoRa sensor testbed for an undergraduate thesis on
anomaly detection in LoRaWAN networks. Firmware for an ESP32-S3/SX1262 sensor
node and receiver, plus ETL tooling. The link is P2P by design — LoRaWAN is used
as a conceptual reference model only. Documentation is in Portuguese.</sub>

---

## Contexto de pesquisa

O TCC tem três frentes, desenvolvidas em paralelo:

| Frente | Escopo | Onde |
|---|---|---|
| **Infraestrutura** | Firmware, coleta, ETL, backend | este repositório |
| **Criptografia** | Ascon-128a sobre o payload | repositório próprio; a biblioteca usada aqui está em `firmware/libs/AsconSecure` |
| **Machine learning** | ARIMA / RNN / LSTM sobre as séries | separado |

As decisões tomadas aqui precisam ser compatíveis com as outras duas. Os pontos
de contato são o **layout de bytes do payload** e o **schema do log**.

## O que a bancada produz

Uma linha JSON por quadro recebido, com os metadados de recepção que alimentam
os modelos:

```json
{"dev_id":1,"fcnt":42,"rssi":-23.0,"snr":12.75,"freq_mhz":916.8,"sf":7,
 "bw_khz":125.0,"cr":5,"rx_ts_ms":30214,"inter_arrival_ms":5001,
 "temp_c":29.36,"lux":719}
```

Os campos **não são arbitrários**. A seção 3.2.2 do TCC define como variáveis
candidatas dos modelos **RSSI, SNR, FCnt, inter-arrival time e data rate** —
todos metadados de *recepção*, não dados de aplicação. Manter esse schema é o que
permite comparar a coleta de campo com o dataset público Tour Perret sem
retrabalho de ETL.

**Convenção do log:** linhas de dado começam com `{`; todo o resto — heartbeat,
erro, quadro descartado, CRC inválido — começa com `#`. A regra de ETL é uma só:
parseie as linhas que começam com `{`.

## Hardware

4× **Heltec WiFi LoRa 32 V3** — ESP32-S3FN8 + SX1262, variante HF (863–928 MHz).
Desde 16/11/2026 o enlace roda nas duas placas novas (N1 e N2); as duas
antigas (A e B) estão sem papel desde um incidente de bancada em 22/10.

| Placa | efuse MAC | Papel |
|---|---|---|
| N1 | `8C32698FEE68` | `gateway` |
| N2 | `1C1EC48FEE68` | `node`, `dev_id` 1 |
| A | `B446D609AF70` | sem papel (foi `gateway` até 22/10) |
| B | `4815D409AF70` | sem papel (foi `node` até 22/10) |

As placas são fisicamente idênticas: o MAC de fábrica, impresso no boot, é o
único identificador confiável. Nem a porta COM nem o campo `SER` da ponte USB
distinguem uma da outra.

**Nunca energizar sem a antena IPEX conectada** — degrada o PA do SX1262 de forma
permanente.

## Arquitetura

Numa rede LoRaWAN há quatro papéis. Nesta bancada, três deles são colapsados
numa placa só:

```
 LoRaWAN real                          esta bancada
 ------------                          ------------
 [1] end device                        [1] node      (placa N2)
        | radio                              | radio LoRa P2P, 916.8 MHz
 [2] gateway         -+                      |
        | IP          |                      v
 [3] network server   +-- colapsados -> [2+3+4] gateway  (placa N1)
        |             |                      |  recebe, decodifica, loga
 [4] application srv -+                      v
                                       serial JSON --> backend (marco 5)
```

## Como rodar

**Primeira vez, com uma placa em mãos:** siga o [`SETUP.md`](SETUP.md), que
cobre a instalação (Git, Python, PlatformIO, VS Code), como descobrir qual
placa é qual, os dois arquivos locais do gateway e a gravação.

Resumo dos comandos, para quem já tem o ambiente. Requer
[PlatformIO Core](https://platformio.org/). No Windows, se `pio` não for
reconhecido, use `py -m platformio`. As portas `COM6` e `COM11` são exemplos:
confira a sua com `py -m platformio device list`.

```powershell
# compilar (sem -e = caminho Ascon; -e node / -e gateway = AES-GCM, comparação)
py -m platformio run -d firmware/node
py -m platformio run -d firmware/gateway

# Ascon, uma vez por nó: gera a chave na placa e imprime o bloco do gateway
py -m platformio run -d firmware/provision -t upload --upload-port COM11
py -m platformio device monitor -p COM11 -b 115200
# copiar firmware/gateway/src/node_keys.h.example para node_keys.h e colar o bloco

# gravar (atencao a porta e ao projeto)
py -m platformio run -d firmware/gateway -t upload --upload-port COM6
py -m platformio run -d firmware/node    -t upload --upload-port COM11

# observar
py -m platformio device monitor -p COM6 -b 115200

# coletar para arquivo
py -m platformio device monitor -p COM6 -b 115200 -f log2file

# bring-up da placa (sobrescreve o firmware!)
py -m platformio test -d firmware/gateway --upload-port COM6
```

Sessão de integração com o servidor e a frente de criptografia:
[`docs/runbook-integracao.md`](docs/runbook-integracao.md).

Com o servidor no ar (`backend/README.md`), o **dashboard** fica em
`http://localhost:8000/` e a documentação interativa da API em
`http://localhost:8000/docs`.

Analisar uma coleta:

```powershell
py tools/analyze_log.py logs/<arquivo>.log --csv data/<nome>.csv
```

## Estrutura

```
firmware/
  libs/lora_contract/     contrato - copia unica, nunca duplicar
    src/board_config.h      pinagem e TCXO (propriedade da placa)
    src/protocol.h          freq/SF/BW/CR, sync word, node_payload_t
    src/radio_init.h        init do SX1262, identico nas duas pontas
    src/aead.h              AEAD do caminho AES: AES-128-GCM
    src/frame.h             quadro v2 (26 B): cabecalho em claro autenticado, nonce derivado
    src/replay.h            janela anti-replay
    src/fcnt_store.h        fcnt persistido em NVS (sobrevive a reinicio, nunca reusa nonce)
  libs/gateway_core/      logica pura do gateway (sessoes, JSON, ISO-8601), testavel sem radio
  libs/ASCON/             nucleo Ascon da frente de criptografia (copia sem modificacao)
  libs/AsconSecure/       camada do Felipe: chave por no, contador e anti-replay na NVS (idem)
  libs/ascon_link/        quadro v3 (26 B): nosso cabecalho autenticado + pacote AsconSecure
  provision/              gera a chave do no na propria placa (uma vez) e imprime o bloco do gateway
  node/                   TX periodico. Envs: node_ascon (padrao) e node (AES-GCM)
  gateway/                nucleo 1: RX + JSON na serial | nucleo 0: Wi-Fi, NTP, POST, backlog
                          Envs: gateway_ascon (padrao) e gateway (AES-GCM)
  power_bench/            estados de consumo conhecidos, para medicao de energia
  tests/test_board/       bring-up (Unity) - a mesma suite nas duas placas
  tests/test_frame/       quadro v2 + AEAD + anti-replay (14 assercoes, sem radio)
  tests/test_gateway/     gateway_core (16 casos, sem radio/Wi-Fi)
  tests/test_fcnt_store/  persistencia do fcnt (4 assercoes, usa a NVS)
  tests/test_ascon_link/  quadro v3 + AsconSecure numa placa so, sem radio (14 testes)
backend/                  FastAPI + SQLite; dashboard em / e Swagger em /docs
tools/analyze_log.py      ETL: metricas + export CSV
tools/time_on_air.py      tempo no ar pela formula do datasheet (docs/tempo-no-ar.md)
tools/medir_api.py        memoria e CPU da API, para custo de hospedagem (docs/plano-railway.md)
analise/                  notebooks
docs/decisoes/            ADRs - o porque de cada escolha
data/                     datasets processados (versionados)
logs/                     logs brutos (fora do git)
```

`protocol.h` é o contrato entre as duas placas. **Nunca copiar para dentro de um
dos projetos**: divergência de frequência, SF, BW, CR, sync word ou layout de
payload não gera erro de compilação — gera "o gateway parou de receber", sem
mensagem nenhuma.

## Estado

| # | Marco | Critério de aceite | Status |
|---|---|---|---|
| 1 | Toolchain + upload | Blink no GPIO35 nas duas placas | ✅ |
| 2 | Rádio inicializa | `radio OK: 916.8 MHz SF7...` | ✅ |
| 3 | Enlace ponta a ponta | Gateway imprime JSON com RSSI e SNR | ✅ |
| 4 | Sensores reais | `temp_c` e `lux` deixam de ser senoides | ⬜ |
| 5 | Wi-Fi + HTTP + API | Backend recebe e persiste | ✅ validado no ar |
| 6 | Medição de energia | Tabela de consumo por estado, energia por TX e por operação de cifra | 🟡 firmware pronto |
| 7 | Segurança do enlace | Quadro autenticado + anti-replay no ar | ✅ AES-GCM no ar (quadro v2). ✅ Ascon (AsconSecure, quadro v3) no ar em 08/10 |

O protocolo de bancada está em
[`docs/metodologia-energia.md`](docs/metodologia-energia.md).

## Resultados da coleta de referência

82,3 minutos estáticos, 989 quadros, 916,8 MHz / SF7 / BW125 / CR 4-5 /
TX 5 dBm, período de 5 s. Dados em [`data/baseline.csv`](data/baseline.csv),
análise em [`analise/baseline.ipynb`](analise/baseline.ipynb).

| Métrica | Resultado |
|---|---|
| Perda de pacotes | **0,000 %** — nenhum buraco de `fcnt` em 989 quadros |
| `inter_arrival_ms` | média **5000,00 ms**, desvio **1,00 ms** |
| Deriva do RSSI | **+0,013 dB/min** — nula |
| RSSI | média −24,7 dBm, com quedas isoladas até −39 dBm |
| SNR | faixa de apenas **2,25 dB** — estimador saturado |

Duas leituras que importam para o texto:

**O SNR é inútil como feature em bancada.** O RSSI variou 16 dB e o SNR se moveu
2,25 dB, sem correlação. O estimador do SX1262 satura por volta de +13 dB. No
dataset de bancada o SNR é uma coluna praticamente constante; só passa a variar
de forma útil nos testes de alcance.

**Um enlace com PER zero é o caso trivial.** Ele valida a infraestrutura, mas
quase toda a variância das features está ausente. Serve como *referência de
piso* — o que o sistema faz quando nada está errado. O dataset que interessa à
detecção vem dos testes de alcance.

## Decisões

Cada escolha de arquitetura está registrada em
[`docs/decisoes/`](docs/decisoes/README.md), no formato
contexto → alternativas → decisão → consequências, com as consequências
negativas registradas junto das positivas.

## Para a redação e a defesa

[`docs/reuniao-orientador-4-meses.md`](docs/reuniao-orientador-4-meses.md) é o
relatório de acompanhamento para o orientador: estado, decisões, medições,
riscos e as perguntas que precisam de resposta.

[`docs/dossie-tcc.md`](docs/dossie-tcc.md) reúne o estado das três frentes, os
argumentos que sustentam as escolhas, o quadro de métricas AES × Ascon, o modelo
de ameaça da camada de infraestrutura e as lacunas em aberto.

## Armadilhas desta placa

Custaram tempo e estão aqui para não custarem de novo:

- **OLED não acende:** GPIO36 (Vext) é **ativo em LOW**.
- **TX fraco, alcance ridículo:** falta `radio.setDio2AsRfSwitch(true)` — o DIO2
  comuta o switch de antena. Sem isso o rádio inicializa e transmite sem erro
  nenhum, e nada no software indica o problema.
- **`radio.begin()` dá timeout:** a V3 tem TCXO alimentado pelo DIO3; com 0,0 V
  o oscilador não parte.
- **Upload dá timeout:** segure PRG, toque RST, solte PRG.
- **Abrir o monitor serial RESETA a placa** (pulso de DTR/RTS). Numa coleta isso
  zera o `fcnt` e cria descontinuidade no dataset — não monitore o nó durante uma
  coleta.
