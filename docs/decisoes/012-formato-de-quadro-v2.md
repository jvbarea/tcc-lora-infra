# ADR-012 — Formato de quadro v2: cabeçalho em claro autenticado, nonce derivado

- **Status:** aceito (substitui o item "Em aberto" do [ADR-004](004-payload-binario-10-bytes.md))
- **Data:** 2026-09-19

## Contexto

O [ADR-004](004-payload-binario-10-bytes.md) fixou o payload lógico de 10 bytes
e previa o envelope Ascon como `nonce(16) + ciphertext(10) + tag(16) = 42 B`,
cifrando **tudo**, inclusive `dev_id` e `fcnt`. Três problemas apareceram ao
detalhar a segurança (`docs/dossie-tcc.md` §6):

1. **Replay não tem defesa.** Com o `fcnt` dentro do ciphertext o gateway precisa
   decifrar para saber se o quadro é repetido — e, pior, o `fcnt` só é confiável
   depois da tag conferir, então não há como rejeitar barato.
2. **Não espelha o modelo de referência.** No LoRaWAN 1.0.4 o FHDR (DevAddr,
   FCnt) vai **em claro, coberto pelo MIC**; só o FRMPayload é cifrado. É o que
   permite ao network server operar sem a chave de aplicação.
3. **16 bytes de nonce no ar** que o receptor poderia derivar sozinho.

## Alternativas consideradas

- **Manter tudo cifrado (v1).** Simples, mas sem replay e sem aderência ao
  modelo de referência. Descartada pelos motivos acima.
- **Cabeçalho em claro sem autenticação.** Permitiria replay-check barato, mas
  um atacante alteraria o `fcnt` de um quadro gravado e furaria a janela.
  Inaceitável.
- **Cabeçalho em claro como *associated data* do AEAD, nonce derivado.**
  Escolhida.

## Decisão

```
┌──────────────────────────┬─────────────────┬──────────┐
│ cabeçalho (6 B, claro)   │ ciphertext (4B) │ tag (16) │  = 26 bytes
│ version dev_id fcnt      │ temp_c  lux     │          │
└──────────────────────────┴─────────────────┴──────────┘
           └── associated data: AUTENTICADO, não cifrado
```

- O **payload lógico** `node_payload_t` **não muda** (10 bytes, mesmos offsets).
  Muda só a codificação no ar. Contratos com ETL e ML permanecem.
- O **nonce é derivado** de `(dev_id, fcnt, direção, versão)` e nunca
  transmitido — como o bloco de contador do LoRaWAN deriva de
  `(DevAddr, FCnt, Dir)`. `42 → 26 bytes`.
- A interface AEAD é **agnóstica ao backend** (`aead.h`): AES-128-GCM do mbedTLS
  agora, Ascon-128a com `-D HAVE_ASCON`. A infraestrutura fecha e testa o
  protocolo hoje; a frente de criptografia troca a primitiva sem tocar no quadro.
- **Ordem no gateway:** `replay_check` → `frame_decode` (autentica) →
  `replay_commit`. A janela só avança após a tag conferir.

## Consequências

**Positivas**
- Replay tem defesa (`replay.h`), com pré-checagem barata antes de decifrar.
- Aderência literal à estrutura do LoRaWAN 1.0.4 — fortalece o "modelo de
  referência".
- 16 bytes a menos por quadro: menor tempo no ar, menor energia por TX.
- O AES-GCM vira a **linha de base** da comparação com o Ascon sem trabalho
  extra — é o mesmo código, outro backend.

**Negativas / invariantes que passam a existir**
- **`(chave, dev_id, fcnt)` nunca pode se repetir.** Reuso de nonce é
  catastrófico em GCM e quebra confidencialidade no Ascon. Logo o `fcnt` **tem
  de sobreviver a reinícios do nó** (RTC memory no deep sleep, NVS no boot
  frio). Um nó que reinicia em `fcnt=0` sob a mesma chave está reusando nonce.
  Implementado em `fcnt_store.h` — ver adendo de 2026-09-23.
- O mesmo requisito resolve o reinício sob a janela anti-replay. **Uma medida,
  dois problemas** — e o `fcnt` passa a ser, simultaneamente, fonte de nonce,
  defesa contra replay e variável de detecção (dossiê §7).
- A chave de rede é **placeholder fixo no firmware**. Gestão de chaves é
  limitação declarada (dossiê §6.4).
- A assinatura do backend Ascon foi escrita a partir do sketch da frente de
  criptografia e **não foi compilada** (biblioteca indisponível). Confirmar ao
  integrar.

## Verificação

`firmware/tests/test_frame/` — 14 asserções on-board: tamanho 26, roundtrip,
cabeçalho em claro, app **não** em claro, adulteração de ciphertext / **de
cabeçalho** / de tag e chave errada falham, nonce determinístico e único,
política de replay, replay ponta a ponta rejeitado, e **quadro forjado com
`fcnt` alto não avança a janela**.

---

## Adendo 2026-09-23 — integração no nó e no gateway (Marco 7)

**`fcnt` persistido** (`lora_contract/src/fcnt_store.h`). A NVS guarda um
*teto*; no boot o contador recomeça exatamente nele e o teto avança em blocos
de 32. Invariante: teto gravado > todo `fcnt` já entregue. Custo: um reinício
do nó salta até 32 posições, que o gateway lê como buraco (perda) — nunca como
replay nem reuso de nonce. Escritas na NVS: ~540/dia a 5 s, em vez de ~17 mil.
Testado em `tests/test_fcnt_store` com a NVS real.

**Consequência para o ETL:** reinício do nó **deixa de gerar sessão nova** no
log (o `fcnt` salta para a frente, não regride). Aparece como buraco + um
intervalo longo. O `session_id` do gateway passa a mudar, na prática, só por
reprovisionamento manual.

**`fcnt` é consumido antes do TX e não volta.** O Marco 3 incrementava só em
sucesso, para que o contador refletisse quadros no ar. Com criptografia isso
inverte: o nonce foi usado na cifragem; reusá-lo "porque o TX falhou" seria
reuso de nonce. Falha de TX vira buraco no gateway — leitura honesta.

**Gateway:** `replay_check` → `frame_decode` → `replay_commit`, uma janela por
`dev_id`. Rejeições contadas separadamente (`replay`, `auth`) e expostas no
heartbeat — para a frente de ML, uma tentativa rejeitada é evento.

**Limitação declarada:** a janela anti-replay do gateway está em RAM. Reinício
do gateway a zera até o primeiro quadro válido. O LoRaWAN persiste o FCnt no
network server; aqui, NVS no gateway com a técnica de `fcnt_store.h` é trabalho
futuro.

**Ainda não validado no ar.** Compila nos dois lados; as placas têm v1 gravado.

---

## Adendo 2026-10-01: Ascon pelo ADR-013

O backend Ascon previsto aqui (bloco `HAVE_ASCON` de `aead.h`, só a primitiva
dentro do quadro v2) não foi usado. O Ascon entrou pela biblioteca `AsconSecure`
da frente de criptografia, em envs próprios e com o quadro v3, de mesmo tamanho:
ver [ADR-013](013-camada-ascon-asconsecure.md). O quadro v2 com AES-GCM continua
como está, como linha de base de comparação.
