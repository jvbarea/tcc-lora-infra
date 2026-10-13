# Tamanho do quadro e tempo no ar

Decisão de 27/09/2026, combinada com a frente de criptografia.

## Tamanho do quadro

| Grandeza | Valor | Origem |
|---|---|---|
| Quadro em uso | **26 bytes, fixo** | `protocol.h`: cabeçalho 6 (versão 1, dev_id 1, fcnt 4, em claro e autenticado) + dados de aplicação 4 (temperatura int16, lux uint16, cifrados) + tag 16 |
| Teto do protocolo | **51 bytes** | tamanho máximo do LoRaWAN em DR0 (SF12) no plano AU915; `static_assert` em `protocol.h` |
| Dados de aplicação disponíveis dentro do teto | 29 bytes | 51 − 6 − 16 |
| Limite físico do rádio | 255 bytes | campo de comprimento de 8 bits |

O quadro fica em 26 bytes até o fim das coletas. Mudar o tamanho muda o tempo
no ar e quebra a comparação com os dados de 23/08 (989 quadros de 10 B, versão
1) e de 24/09 (857 quadros de 26 B, versão 2).

Filtro de tamanho: o gateway descarta qualquer quadro cujo comprimento não seja
exatamente 26 (`firmware/gateway/src/main.cpp`), antes de tentar decifrar. É
mais estrito do que um limite máximo.

O nonce não vai no ar: é derivado de `dev_id` e `fcnt`, como no LoRaWAN.
Transmiti-lo custaria 16 bytes (coluna "42 B" da tabela).

## Fórmula

SX1276/77/78/79 Datasheet, Rev. 5 (agosto de 2016), seção 4.1.1.7 "Time on
air", p. 31. A fórmula é a mesma no SX1262 para SF7 a SF12. Validação: para
26 B em SF7 ela dá 61,7 ms, o mesmo valor que o RadioLib calcula na placa; o
tempo medido do `transmit()` foi 69 ms, que inclui o processamento.

    Ts        = 2^SF / BW
    Tpreamble = (n_preamble + 4,25) · Ts
    n_payload = 8 + max( ceil( (8·PL − 4·SF + 28 + 16·CRC − 20·IH) / (4·(SF − 2·DE)) ) · (CR + 4), 0 )
    Tpayload  = n_payload · Ts
    Tpacket   = Tpreamble + Tpayload

Parâmetros do enlace (`protocol.h`): BW = 125 kHz; CR = 1 (4/5); n_preamble = 8;
IH = 0 (cabeçalho explícito); CRC = 1. DE (LowDataRateOptimize) é obrigatório
quando o símbolo passa de 16 ms: DE = 1 em SF11 e SF12, DE = 0 nos demais.

## Cálculo para o quadro em uso (26 B, SF7)

    Ts        = 2^7 / 125000                    = 1,024 ms
    Tpreamble = (8 + 4,25) · 1,024              = 12,544 ms
    numerador = 8·26 − 4·7 + 28 + 16·1 − 20·0   = 224
    denominador = 4·(7 − 0)                     = 28
    n_payload = 8 + ceil(224 / 28) · 5          = 48 símbolos
    Tpayload  = 48 · 1,024                      = 49,152 ms
    Tpacket   = 12,544 + 49,152                 = 61,696 ms

## Tabela

| SF | 10 B (v1, claro) | **26 B (em uso)** | 42 B (nonce no ar) | 51 B (teto) | 255 B (máximo) | DE |
|---|---|---|---|---|---|---|
| 7 | 41,2 ms | **61,7 ms** | 87,3 ms | 102,7 ms | 399,6 ms | 0 |
| 8 | 72,2 ms | **113,2 ms** | 154,1 ms | 184,8 ms | 707,1 ms | 0 |
| 9 | 144,4 ms | **205,8 ms** | 287,7 ms | 328,7 ms | 1,25 s | 0 |
| 10 | 288,8 ms | **411,6 ms** | 534,5 ms | 616,4 ms | 2,30 s | 0 |
| 11 | 577,5 ms | **823,3 ms** | 1,15 s | 1,31 s | 5,00 s | 1 |
| 12 | 991,2 ms | **1,65 s** | 2,14 s | 2,47 s | 9,02 s | 1 |

Reproduzir: `py tools/time_on_air.py` (tabela) ou
`py tools/time_on_air.py --pl 26 --sf 7` (passo a passo).

## Leituras

- A camada de segurança custa +50% de tempo no ar em SF7 (41,2 → 61,7 ms),
  quase todo pela tag de 16 bytes.
- Derivar o nonce em vez de transmiti-lo economiza de 26% a 34% de tempo no ar.
- Tempo no ar não é latência total. A latência soma o processamento no nó
  (cifragem e preparo, ~7 ms medidos), o tempo no ar e a validação no gateway.
- Com o período de 5 s, o quadro de 26 B ocupa o canal 1,2% do tempo em SF7 e
  33% em SF12.

## Para o texto

Citar o datasheet do SX1262 (rádio da placa), ou os dois. O SX1276 é o que o
colega indicou; a fórmula coincide.
