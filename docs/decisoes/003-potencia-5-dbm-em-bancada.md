# ADR-003 — TX 5 dBm em bancada

- **Status:** aceito
- **Data:** 2026-08-22

## Contexto

O SX1262 desta placa transmite até **21 dBm**. Nos ensaios de bancada as duas
placas ficam sobre a mesma mesa, a algumas dezenas de centímetros.

**RSSI é variável de entrada dos modelos de detecção** (seção 3.2.2). Potência
excessiva a curta distância satura o estágio de entrada do receptor, e o RSSI
medido deixa de ter relação com o que se quer medir. Dado coletado errado nesta
fase contamina o dataset de forma irrecuperável.

## Alternativas consideradas

- **21 dBm (máximo).** Saturaria o receptor na distância de bancada.
- **14 dBm.** Ainda alto para a distância envolvida.
- **Atenuador ou blindagem.** Mais fiel fisicamente, mas exige material que não
  há e acrescenta uma variável não caracterizada.
- **5 dBm.** Escolhida.

## Decisão

**5 dBm** para todos os ensaios de bancada. Aumentar **apenas** nos testes de
alcance.

## Consequências

**Positivas**
- RSSI utilizável: a coleta de referência de 82 min mediu média de −24,7 dBm,
  com quedas profundas isoladas até −39 dBm. Faixa coerente, sem saturação.

**Negativas**
- **O SNR permanece saturado mesmo a 5 dBm.** Medido: variação de apenas
  2,25 dB em 82 minutos, enquanto o RSSI variou 16 dB no mesmo período —
  correlação praticamente nula entre os dois. O estimador do SX1262 satura em
  torno de +13 dB. Consequência direta: **no dataset de bancada o SNR é uma
  coluna quase constante e não carrega informação**. Só passa a variar de forma
  útil nos testes de alcance. Isso precisa constar no texto.
- **Datasets coletados em potências diferentes não são comparáveis.** Mudar a
  potência exige começar um dataset novo, não continuar o anterior.

## Salvaguarda

A suíte de bring-up contém `test_tx_power_is_bench_safe`, que **falha** se a
potência for elevada acima de 5 dBm. O teste é deliberado: quando quebrar, serve
de lembrete de que o dado coletado dali em diante pertence a outro regime.
