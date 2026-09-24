# ADR-007 — `inter_arrival_ms` nulo no primeiro quadro

- **Status:** aceito
- **Data:** 2026-08-23

## Contexto

O gateway calcula `inter_arrival_ms` como a diferença entre o carimbo de
recepção do quadro atual e o do anterior. **No primeiro quadro de uma sessão não
existe anterior.**

## Alternativas consideradas

- **Emitir `0`.** Descartada, e este é o ponto central: um intervalo zero é
  exatamente o padrão que um detector de anomalias sinaliza como evento.
  Preencher com zero **inventa um dado** e planta um falso positivo na primeira
  amostra de toda sessão.
- **Emitir `-1` como sentinela.** Evita o falso positivo, mas exige que todo
  consumidor conheça a convenção. Um valor negativo que escape do filtro
  contamina média e desvio silenciosamente.
- **Omitir o campo.** Quebraria o schema fixo — o gateway emite sempre os mesmos
  12 campos —, complicando o ETL.
- **`null` em JSON.** Escolhida.

## Decisão

Emitir `"inter_arrival_ms": null`. É a representação honesta de "não existe", é
nativa de JSON, e mapeia diretamente para `NaN` no pandas e `NULL` em SQL, onde
as funções de agregação já a ignoram por padrão.

## Consequências

- O ETL descarta a primeira amostra de cada sessão. Implementado em
  `tools/analyze_log.py` e documentado no `CLAUDE.md`.
- O campo é anulável no schema do banco (ver
  [ADR-008](008-http-e-sqlite-no-backend.md)).

## Caso derivado, descoberto na prática

Quando o **nó reinicia**, o `fcnt` volta a zero mas o gateway não sabe disso —
ele mede o intervalo do primeiro quadro da sessão nova contra o **último quadro
da sessão anterior**. O valor atravessa o reset e não descreve cadência nenhuma.

Isso foi um bug real em `tools/analyze_log.py`: um único ponto de 8313 ms
deslocou a média de 5000,00 para 5003,35 ms e explodiu o desvio padrão de 1,00
para **105,35 ms** — a diferença entre relatar "cadência perfeita" e "cadência
com jitter de 105 ms".

**Regra que decorre daí:** descartar o primeiro quadro de *cada sessão*, e não
apenas o primeiro do arquivo. A detecção de sessão é feita por `fcnt` que anda
para trás.

Causa raiz do reinício: abrir o monitor serial pulsa DTR/RTS e **reseta a
placa**. Por isso o nó não deve ser monitorado durante uma coleta.
