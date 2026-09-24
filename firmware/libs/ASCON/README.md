# Biblioteca Ascon-128a — onde colocar

Esta pasta e o ponto de entrada da biblioteca da frente de criptografia. O
PlatformIO encontra qualquer biblioteca em `firmware/libs/` via `lib_extra_dirs`.

## Layout esperado

```
firmware/libs/ASCON/
  library.json          (opcional; ajuda o PlatformIO a identificar a lib)
  src/
    ASCON.h             <- o header que o firmware inclui: #include <ASCON.h>
    *.c / *.cpp         <- implementacao
```

Se a biblioteca vier em outro layout, basta que `ASCON.h` fique em `src/`.

## API que o firmware assume (ver `lora_contract/src/aead.h`)

```c
#define ASCON128_KEY_SIZE    16
#define ASCON128_NONCE_SIZE  16
#define ASCON128_TAG_SIZE    16

// devolve 0 em sucesso; c = ciphertext || tag ; *clen = mlen + 16
int ascon128a_aead_encrypt(uint8_t *c, size_t *clen,
                           const uint8_t *m, size_t mlen,
                           const uint8_t *ad, size_t adlen,
                           const uint8_t *npub, const uint8_t *k);

// devolve 0 em sucesso, != 0 se a tag NAO conferir; *mlen = clen - 16
int ascon128a_aead_decrypt(uint8_t *m, size_t *mlen,
                           const uint8_t *c, size_t clen,
                           const uint8_t *ad, size_t adlen,
                           const uint8_t *npub, const uint8_t *k);
```

Se os nomes ou a ordem dos parametros forem diferentes, o unico lugar a
adaptar e o bloco `#if defined(HAVE_ASCON)` de `aead.h` — duas funcoes.

## Ligar

Em `firmware/node/platformio.ini`, `firmware/gateway/platformio.ini` e
`firmware/power_bench/platformio.ini`, descomente a linha `-D HAVE_ASCON` nos
`build_flags`. **Nos dois lados do enlace ao mesmo tempo**: no e gateway com
backends diferentes nao se entendem (a tag nunca confere).

## Validar, nesta ordem

1. `py -m platformio test -d firmware/gateway -f test_frame --upload-port COM6`
   com `HAVE_ASCON` ligado: as 14 assercoes do quadro v2 passam a exercitar o
   Ascon. Se `test_tampered_header_fails_auth` passar, os associated data estao
   sendo autenticados corretamente.
2. `power_bench` com `HAVE_ASCON`: o estado 6 (6 pulsos) deixa de ser pulado.
3. No + gateway com `HAVE_ASCON`: o heartbeat do gateway mostra `aead: ascon128a`
   e as linhas JSON continuam saindo.
