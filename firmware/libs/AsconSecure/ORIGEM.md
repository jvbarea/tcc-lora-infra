# Origem desta pasta

Biblioteca `AsconSecure` da frente de criptografia (Felipe Korbes), copiada
sem modificação.

- fonte: pasta `ascon-lora/` enviada pelo Felipe (`ascon_Felipe/ascon-lora.zip`
  na raiz deste repositório), copiada em 2026-10-01
- equivale ao commit `50ca8f43dfc197045daf8edfd404b44cd381751d` de
  https://github.com/luis-fk/ascon-suite-tcc mais a instrumentação de tempo
  (`ASCON_SECURE_TIMING`), que ainda não estava publicada no GitHub
- licença: MIT, a do repositório dele (`LICENSE`)

Depende do núcleo `ASCON` (pasta irmã).

**Não edite os fontes aqui.** `ASCON_SECURE_MAX_PAYLOAD` e
`ASCON_SECURE_TIMING` são ajustados pelo Felipe no `AsconSecure.h` dele e
voltam por uma nova cópia.

Como o firmware usa: `firmware/libs/ascon_link/` monta o quadro v3 com a
camada crua (`asconSecureWrap`/`asconSecureUnwrap`), e `firmware/provision/`
é o exemplo `Provisionamento` daqui. Ver ADR-013.
