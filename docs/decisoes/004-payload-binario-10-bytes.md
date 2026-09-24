# ADR-004 — Payload binário fixo de 10 bytes

- **Status:** aceito (com item em aberto)
- **Data:** 2026-08-22

## Contexto

O payload da aplicação será envelopado pelo **Ascon-128a** pela frente de
criptografia. O envelope acrescenta nonce e tag:

```
nonce(16) + ciphertext(N) + tag(16)
```

O quadro resultante precisa caber no menor data rate de interesse. Nos
parâmetros regionais AU915, o DR0 (SF12/BW125) comporta **51 bytes** de payload
de aplicação.

## Alternativas consideradas

- **JSON em texto.** Legível e autodescritivo, mas um objeto com os mesmos
  campos passa de 60 bytes só de texto — antes do envelope. Não fecha a conta.
- **CBOR ou MessagePack.** Bem menores que JSON e ainda autodescritivos, mas de
  **tamanho variável**, o que torna o orçamento do envelope criptográfico
  imprevisível e complica o dimensionamento de buffers no firmware.
- **Struct binária de tamanho fixo.** Escolhida.

## Decisão

`node_payload_t`, empacotada, com **exatamente 10 bytes**:

| offset | campo | tipo | observação |
|---|---|---|---|
| 0 | `version` | `uint8` | versão do formato |
| 1 | `dev_id` | `uint8` | identificador do nó |
| 2 | `fcnt` | `uint32` | frame counter, monotônico |
| 6 | `temp_c_x100` | `int16` | °C × 100 |
| 8 | `lux` | `uint16` | iluminância |

Conta do envelope: `16 + 10 + 16 = 42 bytes ≤ 51`. Cabe, com folga.

**`fcnt` é de 32 bits e não de 16** por decisão explícita: um contador de 16 bits
daria wraparound em ~91 horas a 5 s, criando uma descontinuidade artificial no
meio de uma coleta longa — justamente na variável que o detector observa.

## Consequências

**Positivas**
- Tamanho determinístico: o orçamento do envelope é conhecido em tempo de
  compilação, com `static_assert`.
- Serialização e desserialização são `memcpy`, sem custo relevante.

**Negativas**
- **Não é autodescritivo.** Decodificar exige o contrato — daí o campo
  `version`, que permite ao gateway rejeitar formato desconhecido.
- **O layout de bytes é interface com as frentes de criptografia e de ML.** Dois
  campos trocados de lugar mantêm os 10 bytes e corrompem silenciosamente todo o
  dataset já coletado. Por isso a suíte de bring-up trava não só o `sizeof` mas
  o **`offsetof` de cada campo**.

## Em aberto — resolvido

O cabeçalho em claro como *associated data*, com nonce derivado, foi adotado no
[ADR-012](012-formato-de-quadro-v2.md). O payload lógico de 10 bytes deste ADR
**não muda**; muda só a codificação no ar: `42 → 26 bytes`.
