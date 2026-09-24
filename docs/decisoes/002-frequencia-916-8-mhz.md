# ADR-002 — 916,8 MHz (AU915, faixa de radiação restrita)

- **Status:** aceito
- **Data:** 2026-08-22

## Contexto

As placas são da variante **HF (863–928 MHz)** do SX1262, o que permite operar
tanto em planos europeus quanto americanos/australianos. É preciso escolher uma
frequência legal no Brasil e coerente com o modelo de referência do texto.

## Alternativas consideradas

- **EU868.** O rádio suporta, mas é o plano europeu — sem relação com a
  regulamentação brasileira e incoerente com o texto.
- **US915.** Plano norte-americano, também dentro da faixa do rádio.
- **AU915.** Plano cujo mapeamento de canais é o adotado no Brasil pela maioria
  das operadoras LoRaWAN.

## Decisão

**916,8 MHz** — canal 8 da sub-banda 2 do plano **AU915**, dentro da faixa de
**radiação restrita (915–928 MHz)** autorizada pela ANATEL para equipamentos de
radiocomunicação de radiação restrita.

> **Pendência para o texto:** citar o ato normativo específico da ANATEL. Aqui a
> faixa está identificada, mas a referência formal precisa entrar na redação.

## Consequências

- Operação legal em território nacional, sem licenciamento.
- Coerência com o modelo de referência: se o projeto migrar para LoRaWAN
  (ver [ADR-001](001-lora-p2p-em-vez-de-lorawan.md)), o plano regional já é o
  correto — e o RadioLib traz a banda `AU915` pronta, verificado na versão 7.7.1.
- A frequência é parte do contrato entre as pontas e mora em `protocol.h`. A
  suíte de bring-up tem uma asserção que falha se alguém a colocar fora de
  915–928 MHz.
