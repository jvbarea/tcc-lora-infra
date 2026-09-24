#pragma once
//
// Adaptador AEAD — uma interface, dois backends selecionados em compilação.
//
//   padrão       : AES-128-GCM do mbedTLS (já no core do ESP32; acelerador AES
//                  em hardware). É a LINHA DE BASE da comparação — e é o que o
//                  LoRaWAN 1.0.4 manda usar (AES-128) na camada MAC.
//   -D HAVE_ASCON: Ascon-128a, biblioteca da frente de criptografia.
//
// O formato de quadro (frame.h) não sabe qual backend está por baixo. É isso que
// permite à infraestrutura fechar o protocolo e testá-lo AGORA, com AES, e à
// frente de criptografia trocar a primitiva depois sem tocar no quadro.
//
// Contrato comum:
//   - chave de 16 bytes, tag de 16 bytes;
//   - o chamador fornece SEMPRE 16 bytes de nonce; o backend usa o prefixo de
//     AEAD_NONCE_LEN (12 para GCM, 16 para Ascon);
//   - aead_open devolve != 0 quando a tag não confere — o plaintext de saída
//     NÃO deve ser usado nesse caso.

#include <Arduino.h>
#include <string.h>

static constexpr size_t AEAD_KEY_LEN = 16;
static constexpr size_t AEAD_TAG_LEN = 16;

#if defined(HAVE_ASCON)
// ---------------------------------------------------------------------------
#include <ASCON.h>
#define AEAD_BACKEND_NAME "ascon128a"
static constexpr size_t AEAD_NONCE_LEN = 16;

// A API da biblioteca de referência devolve ciphertext||tag num buffer só.
// Assinaturas assumidas a partir do sketch da frente de cripto — CONFIRMAR ao
// integrar; este backend ainda não foi compilado.
inline int aead_seal(const uint8_t key[16], const uint8_t nonce[16],
                     const uint8_t *ad, size_t ad_len,
                     const uint8_t *pt, size_t pt_len,
                     uint8_t *ct, uint8_t tag[16]) {
    uint8_t buf[64 + AEAD_TAG_LEN];
    if (pt_len > 64) return -1;
    size_t clen = 0;
    int rc = ascon128a_aead_encrypt(buf, &clen, pt, pt_len, ad, ad_len, nonce, key);
    if (rc != 0) return rc;
    if (clen != pt_len + AEAD_TAG_LEN) return -2;
    memcpy(ct, buf, pt_len);
    memcpy(tag, buf + pt_len, AEAD_TAG_LEN);
    return 0;
}

inline int aead_open(const uint8_t key[16], const uint8_t nonce[16],
                     const uint8_t *ad, size_t ad_len,
                     const uint8_t *ct, size_t ct_len, const uint8_t tag[16],
                     uint8_t *pt) {
    uint8_t buf[64 + AEAD_TAG_LEN];
    if (ct_len > 64) return -1;
    memcpy(buf, ct, ct_len);
    memcpy(buf + ct_len, tag, AEAD_TAG_LEN);
    size_t mlen = 0;
    return ascon128a_aead_decrypt(pt, &mlen, buf, ct_len + AEAD_TAG_LEN,
                                  ad, ad_len, nonce, key);
}

#else
// ---------------------------------------------------------------------------
#include "mbedtls/gcm.h"
#define AEAD_BACKEND_NAME "aes128gcm"
static constexpr size_t AEAD_NONCE_LEN = 12;

inline int aead_seal(const uint8_t key[16], const uint8_t nonce[16],
                     const uint8_t *ad, size_t ad_len,
                     const uint8_t *pt, size_t pt_len,
                     uint8_t *ct, uint8_t tag[16]) {
    mbedtls_gcm_context ctx;
    mbedtls_gcm_init(&ctx);
    int rc = mbedtls_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key, 128);
    if (rc == 0) {
        rc = mbedtls_gcm_crypt_and_tag(&ctx, MBEDTLS_GCM_ENCRYPT, pt_len,
                                       nonce, AEAD_NONCE_LEN, ad, ad_len,
                                       pt, ct, AEAD_TAG_LEN, tag);
    }
    mbedtls_gcm_free(&ctx);
    return rc;
}

inline int aead_open(const uint8_t key[16], const uint8_t nonce[16],
                     const uint8_t *ad, size_t ad_len,
                     const uint8_t *ct, size_t ct_len, const uint8_t tag[16],
                     uint8_t *pt) {
    mbedtls_gcm_context ctx;
    mbedtls_gcm_init(&ctx);
    int rc = mbedtls_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, key, 128);
    if (rc == 0) {
        // Devolve MBEDTLS_ERR_GCM_AUTH_FAILED quando a tag não confere.
        rc = mbedtls_gcm_auth_decrypt(&ctx, ct_len, nonce, AEAD_NONCE_LEN,
                                      ad, ad_len, tag, AEAD_TAG_LEN, ct, pt);
    }
    mbedtls_gcm_free(&ctx);
    return rc;
}
#endif
