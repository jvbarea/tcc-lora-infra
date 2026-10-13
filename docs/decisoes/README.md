# Registros de decisão (ADR)

Um arquivo por decisão de arquitetura, no formato
**contexto → alternativas → decisão → consequências**.

O objetivo é responder à pergunta que mais aparece em banca — *"por que você
escolheu X?"* — com o raciocínio registrado no momento em que a escolha foi
feita, incluindo as alternativas descartadas e o motivo. As consequências
negativas estão registradas junto das positivas: decisão sem custo é decisão mal
analisada.

| # | Decisão | Status |
|---|---|---|
| [001](001-lora-p2p-em-vez-de-lorawan.md) | LoRa P2P em vez de LoRaWAN | aceito |
| [002](002-frequencia-916-8-mhz.md) | 916,8 MHz (AU915, faixa ANATEL) | aceito |
| [003](003-potencia-5-dbm-em-bancada.md) | TX 5 dBm em bancada | aceito |
| [004](004-payload-binario-10-bytes.md) | Payload binário fixo de 10 bytes | aceito |
| [005](005-radiolib-em-vez-de-heltec-esp32.md) | RadioLib em vez de Heltec_ESP32 | aceito |
| [006](006-agendamento-de-tx-em-tempo-absoluto.md) | Agendamento de TX em tempo absoluto | aceito |
| [007](007-inter-arrival-nulo-no-primeiro-quadro.md) | `inter_arrival_ms` nulo no primeiro quadro | aceito |
| [008](008-http-e-sqlite-no-backend.md) | HTTP + FastAPI + SQLite no backend (local-first; Supabase opcional em lote) | aceito |
| [009](009-dois-projetos-com-contrato-compartilhado.md) | Dois projetos com contrato compartilhado | aceito |
| [010](010-metodologia-de-medicao-de-energia.md) | Metodologia de medição de energia | aceito |
| [011](011-lorawan-1-0-4-como-referencia.md) | LoRaWAN 1.0.4 como modelo de referência | aceito |
| [012](012-formato-de-quadro-v2.md) | Quadro v2: cabeçalho em claro autenticado, nonce derivado | aceito |
| [013](013-camada-ascon-asconsecure.md) | Camada Ascon com a AsconSecure (quadro v3); AES-GCM mantido para comparação | aceito |
