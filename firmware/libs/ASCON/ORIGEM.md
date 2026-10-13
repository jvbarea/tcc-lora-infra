# Origem desta pasta

Núcleo `ASCON` da frente de criptografia (Felipe Korbes), copiado sem
modificação do repositório dele:

- repositório: https://github.com/luis-fk/ascon-suite-tcc
  (derivado de https://github.com/rweather/ascon-suite, licença MIT)
- commit: `50ca8f43dfc197045daf8edfd404b44cd381751d` (2026-09-27)
- copiado em 2026-10-01: `src/`, `library.json`, `library.properties`,
  `LICENSE` e `README.md`

As pastas de validação do repositório (`kat-validation/`, `aead-validation/`,
`benchmark-validation/`) não vêm para cá: rodam em sketches próprios, na
frente de criptografia.

Quem usa: a biblioteca `AsconSecure` (pasta irmã), que inclui `<ASCON.h>`.

**Não edite os fontes aqui.** Correções vão para o repositório do Felipe e
voltam por uma nova cópia, com o commit atualizado acima.

Observação da integração: `ascon128a_aead_encrypt` devolve `void`, não `int`.
O esboço antigo do backend Ascon em `lora_contract/src/aead.h` (bloco
`HAVE_ASCON`, nunca compilado) supunha `int` e não compila contra este núcleo.
Ele não é usado: o caminho Ascon do enlace é o da `AsconSecure` (ADR-013).
