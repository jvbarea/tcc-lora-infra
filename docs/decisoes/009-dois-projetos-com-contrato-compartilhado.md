# ADR-009 — Dois projetos PlatformIO com contrato compartilhado

- **Status:** aceito
- **Data:** 2026-09-12

## Contexto

Até aqui o firmware era **um** projeto PlatformIO com dois ambientes (`node` e
`gateway`) separados por `build_src_filter`. O gateway vai crescer bastante no
Marco 5 — Wi-Fi, NTP, fila entre núcleos, cliente HTTP, buffer — enquanto o nó
deve permanecer mínimo.

## O risco que domina a decisão

`protocol.h` é um **contrato entre as duas placas**: frequência, SF, BW, CR,
sync word e layout do payload precisam ser idênticos nas duas pontas.

Divergência aí **não produz erro de compilação**. Produz "o gateway parou de
receber", sem mensagem nenhuma. É a pior classe de falha do projeto, e qualquer
arranjo que permita duas cópias do contrato a reintroduz.

## Alternativas consideradas

- **Manter um projeto com `build_src_filter`.** Protege o contrato de graça, mas
  o filtro é frágil: se quebrar, o build compila zero arquivos e o erro que
  aparece é um erro obscuro de linker, não uma mensagem clara. Também amarra as
  dependências dos dois papéis.
- **Dois repositórios separados.** Separação máxima, mas duas cópias do contrato,
  e ainda o problema de sincronizar a versão do schema entre firmware e backend.
- **Dois projetos no mesmo repositório, com biblioteca compartilhada.**
  Escolhida.

## Decisão

```
firmware/
  libs/lora_contract/     <- copia unica do contrato
  node/      platformio.ini + src/
  gateway/   platformio.ini + src/
  tests/                  <- suite de bring-up compartilhada
```

Cada projeto encontra o contrato por `lib_extra_dirs = ../libs` e a suíte por
`test_dir = ../tests`.

> `test_dir` é opção da seção `[platformio]`, **não** de `[env:...]`. Em
> `[env:]` o PlatformIO apenas avisa que ignorou a opção e em seguida falha
> procurando `./test`.

O `board_config.h` original foi dividido por critério de propriedade:
**`board_config.h`** guarda o que pertence à *placa* (pinagem, tensão do TCXO) e
**`protocol.h`** o que pertence à *rede*. Outra placa com o mesmo SX1262 mudaria
o primeiro e não o segundo.

## Consequências

**Positivas**

- `build_src_filter` deixou de ser necessário: cada projeto tem um `src/` só.
- Dependências independentes — o gateway pode crescer sem afetar o nó.
- Contrato em cópia única: divergência volta a ser impossível por construção.
- A suíte de bring-up agora roda nas **duas** placas
  (`pio test -d firmware/node` e `pio test -d firmware/gateway`), o que não era
  possível com o ambiente dedicado da estrutura anterior.

**Negativas**

- Os comandos passam a exigir `-d firmware/<projeto>`.
- Duas pastas `.pio/`, de ~136 MB cada. Ambas ignoradas pelo git.

## Verificação

Após a migração o tamanho do binário ficou **idêntico** ao anterior — 313.005 B
no nó e 309.601 B no gateway —, confirmando que a mudança foi de organização e
não de comportamento.
