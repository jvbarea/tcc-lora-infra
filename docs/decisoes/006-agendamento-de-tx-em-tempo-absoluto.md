# ADR-006 — Agendamento de TX em tempo absoluto

- **Status:** aceito
- **Data:** 2026-08-23

## Contexto

`inter_arrival_ms` é variável de entrada dos modelos de detecção (seção 3.2.2).
O intervalo entre quadros precisa descrever **comportamento da rede**, não
detalhes de implementação do firmware do nó.

O padrão ingênuo — fazer o trabalho e chamar `delay(PERIODO)` no fim do laço —
acumula no intervalo tudo que veio antes: inicialização, leitura de sensor,
transmissão (~48 ms medidos) e impressão na serial.

## Evidência do problema

O firmware do Marco 2, que usava `delay()`, produziu cadências **diferentes nas
duas placas** por um motivo puramente cosmético: o nó pisca o LED uma vez
(300 ms) e o gateway duas (600 ms).

| placa | passo observado |
|---|---|
| nó (1 pisca) | 2,3 s |
| gateway (2 piscas) | 2,6 s |

Ou seja: a contagem de piscadas do LED estava entrando na cadência. Num dataset,
isso apareceria como característica da rede.

## Alternativas consideradas

- **`delay(PERIODO)` no fim do laço.** Simples, e é o que quase todo exemplo de
  Arduino faz. Descartada pelo motivo acima.
- **Timer de hardware com interrupção.** Preciso, mas transmitir dentro de ISR
  não é viável (o RadioLib bloqueia e adquire recursos), exigindo uma fila de
  qualquer forma. Complexidade sem ganho nesta escala.
- **Agendamento em tempo absoluto no laço.** Escolhida.

## Decisão

```c
if ((int32_t)(millis() - next_tx_ms) < 0) { delay(2); return; }
next_tx_ms += TX_PERIOD_MS;   // absoluto: nao acumula o tempo de trabalho
```

A comparação com **sinal** trata o wraparound do `millis()` (~49,7 dias).

## Resultado medido

Coleta de referência, 988 intervalos em 82,3 minutos:

| métrica | valor |
|---|---|
| média | **5000,00 ms** |
| desvio padrão | **1,00 ms** |
| faixa | 4999 – 5001 ms |
| erro relativo | 0,0000 % |

A alternância 4999/5001 **não é instabilidade**: é quantização. O nó acorda a
cada 2 ms para checar o relógio e o gateway carimba com `millis()`, de 1 ms de
resolução. Os dois batem e produzem um padrão de dois valores em torno da média.

## Consequências

- `inter_arrival_ms` mede a rede, não o firmware. Jitter de 0,02% do período.
- Qualquer trabalho novo dentro do laço do nó (sensores reais, no Marco 4) **não
  desloca a cadência**, desde que caiba dentro do período.
- Exige atenção ao wraparound; a comparação com sinal é obrigatória e está
  comentada no código para não ser "simplificada" por engano.
