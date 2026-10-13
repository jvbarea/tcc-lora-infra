#pragma once
//
// Quadro v3: o nosso cabeçalho de enlace + o pacote da AsconSecure, a
// biblioteca da frente de criptografia (firmware/libs/AsconSecure). ADR-013.
//
//   [versão 1][dev_id 1] [contador 4][dados cifrados 4][tag 16]   = 26 B
//   cabeçalho do enlace   pacote da AsconSecure
//
// - O cabeçalho vai em claro e é autenticado pela tag como dado associado
//   (camada crua asconSecureWrap/Unwrap): trocar versão ou dev_id faz a tag
//   falhar. O dev_id escolhe a chave do nó no gateway.
// - O contador da biblioteca É o fcnt do enlace (big-endian, como ela o
//   escreve). Ela o persiste com reserva de 32 na NVS e, ao reiniciar, salta
//   para o próximo múltiplo de 32: a mesma semântica do fcnt_store.h do caminho
//   AES, então a regra de reinício x perda (backend/app/gaps.py) continua valendo.
// - O nonce (prefixo de 12 B do nó + contador) nunca vai no ar.
// - Mesmo tamanho do quadro v2 com AES-GCM, logo o mesmo tempo no ar.
//
// O caminho AES-GCM (frame.h, aead.h, replay.h, fcnt_store.h) não é usado
// aqui nem alterado: fica como linha de base de comparação.

#include <Arduino.h>
#include <string.h>
#include <AsconSecure.h>

#include "protocol.h"

static constexpr uint8_t FRAME_ASCON_VERSION    = 3;
static constexpr size_t  FRAME_ASCON_HEADER_LEN = 2;   // versão, dev_id
static constexpr size_t  FRAME_ASCON_APP_LEN    = 4;   // temp_c_x100, lux
static constexpr size_t  FRAME_ASCON_PACKET_LEN = ASCON_SECURE_OVERHEAD + FRAME_ASCON_APP_LEN;
static constexpr size_t  FRAME_ASCON_WIRE_LEN   = FRAME_ASCON_HEADER_LEN + FRAME_ASCON_PACKET_LEN;

static_assert(FRAME_ASCON_WIRE_LEN == 26, "quadro v3 tem 26 bytes, como o v2");
static_assert(FRAME_ASCON_WIRE_LEN <= FRAME_MAX_WIRE_LEN_DR0, "quadro v3 nao cabe em DR0 (51 B)");
static_assert(FRAME_ASCON_VERSION != PAYLOAD_VERSION,
              "a versao do v3 nao pode colidir com a do quadro AES");

// Dados de aplicação, cifrados. Mesmo layout do trecho cifrado do v2.
typedef struct __attribute__((packed)) {
    int16_t  temp_c_x100;  // temperatura em °C * 100
    uint16_t lux;          // iluminância em lux
} ascon_app_t;
static_assert(sizeof(ascon_app_t) == FRAME_ASCON_APP_LEN, "ascon_app_t precisa ter 4 bytes");

// fcnt em claro, SEM autenticar: serve para metadados e diagnóstico. Só passa
// a valer depois que ascon_frame_open devolve ASCON_SECURE_OK.
inline uint32_t ascon_frame_fcnt(const uint8_t *wire) {
    const uint8_t *c = wire + FRAME_ASCON_HEADER_LEN;
    return ((uint32_t)c[0] << 24) | ((uint32_t)c[1] << 16) |
           ((uint32_t)c[2] << 8)  |  (uint32_t)c[3];
}

// Nó. Consome um contador da biblioteca (e, a cada 32, grava a reserva na
// NVS): por isso o nó chama isto fora do instante agendado. Em qualquer erro,
// nada em wire deve ir ao ar.
inline AsconSecureStatus ascon_frame_seal(uint8_t dev_id, const ascon_app_t &app,
                                          uint8_t wire[FRAME_ASCON_WIRE_LEN],
                                          uint32_t &fcnt) {
    // Buffer à parte: a biblioteca recusa um cabeçalho dentro do pacote.
    const uint8_t hdr[FRAME_ASCON_HEADER_LEN] = {FRAME_ASCON_VERSION, dev_id};
    size_t packet_len = 0;

    const AsconSecureStatus st =
        asconSecureWrap(reinterpret_cast<const uint8_t *>(&app), sizeof(app),
                        hdr, sizeof(hdr),
                        wire + FRAME_ASCON_HEADER_LEN, FRAME_ASCON_PACKET_LEN,
                        &packet_len);
    if (st != ASCON_SECURE_OK) return st;
    if (packet_len != FRAME_ASCON_PACKET_LEN) return ASCON_SECURE_ERR_BUFFER;

    memcpy(wire, hdr, sizeof(hdr));
    fcnt = ascon_frame_fcnt(wire);
    return ASCON_SECURE_OK;
}

// Gateway. O chamador já conferiu tamanho e versão. A biblioteca confere a tag
// e SÓ DEPOIS o replay, e grava na NVS o último contador aceito antes de
// devolver OK. Em qualquer erro, app não é tocado.
inline AsconSecureStatus ascon_frame_open(const uint8_t wire[FRAME_ASCON_WIRE_LEN],
                                          ascon_app_t &app) {
    uint8_t plain[FRAME_ASCON_APP_LEN];
    size_t  plain_len = 0;

    const AsconSecureStatus st =
        asconSecureUnwrap(wire[1],
                          wire + FRAME_ASCON_HEADER_LEN, FRAME_ASCON_PACKET_LEN,
                          wire, FRAME_ASCON_HEADER_LEN,
                          plain, sizeof(plain), &plain_len);
    if (st != ASCON_SECURE_OK) return st;
    if (plain_len != sizeof(app)) return ASCON_SECURE_ERR_BUFFER;

    memcpy(&app, plain, sizeof(app));
    return ASCON_SECURE_OK;
}
