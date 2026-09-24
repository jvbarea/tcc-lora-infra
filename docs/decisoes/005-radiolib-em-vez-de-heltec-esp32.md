# ADR-005 — RadioLib em vez de Heltec_ESP32

- **Status:** aceito
- **Data:** 2026-08-22

## Contexto

É preciso uma biblioteca para operar o SX1262 a partir do ESP32-S3.

## Alternativas consideradas

- **`Heltec_ESP32` (biblioteca do fabricante).** Assume o controle do rádio e do
  display e impõe o próprio ciclo de inicialização, o que conflita com o
  controle explícito de parâmetros que o projeto exige — frequência, SF, BW, CR
  e potência precisam ser fixados e auditáveis, porque são metadados do dataset.
- **LMIC (`arduino-lmic`).** Orientada a LoRaWAN, pesada, e sem utilidade num
  enlace P2P (ver [ADR-001](001-lora-p2p-em-vez-de-lorawan.md)).
- **RadioLib.** Escolhida.

## Decisão

**RadioLib, fixado em `jgromes/RadioLib@7.7.1`** (versão exata, não faixa).

A fixação é deliberada: `^7.1.0` aceitaria qualquer 7.x, e um `pio run` limpo
daqui a um ano poderia trazer uma API diferente. Um TCC precisa ser reproduzível
depois de defendido.

## Consequências

**Positivas**
- Controle explícito de todos os parâmetros de rádio, que é o que permite tratar
  `sf`, `bw_khz` e `cr` como colunas confiáveis do dataset.
- Agnóstica ao transceptor: trocar de rádio não reescreveria a aplicação.
- **Mantém a porta do LoRaWAN aberta.** Verificado na 7.7.1: a biblioteca traz
  uma pilha LoRaWAN de *end-device* completa (`beginOTAA`, `beginABP`, suporte a
  1.0.x e 1.1) e a banda **AU915** entre as regionais. Se o cenário de reabertura
  do ADR-001 se concretizar, o lado do nó já está coberto.

**Negativas**
- ~41 KB de flash (8,0% → 9,4% de ocupação). Irrelevante nos 8 MB disponíveis.
- A biblioteca compila **todos** os rádios que suporta — SX127x, LR11x0, nRF24,
  até SSTV e Morse — o que faz o primeiro build levar ~3,5 minutos. Builds
  seguintes reaproveitam `libRadioLib.a` e levam ~30 s. O linker descarta o que
  não é usado, por isso o custo real em flash é pequeno.
