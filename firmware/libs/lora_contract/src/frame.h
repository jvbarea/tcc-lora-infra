#pragma once
//
// Quadro v2: codificação e decodificação do node_payload_t para o ar.
//
//   frame_encode : node_payload_t -> wire[26]        (nó)
//   frame_decode : wire[len]      -> node_payload_t  (gateway), com autenticação
//
// A proteção contra REPLAY não mora aqui — mora em replay.h — e a ordem no
// gateway importa:
//
//     replay_check(fcnt)  ->  frame_decode (autentica)  ->  replay_commit(fcnt)
//
// Checar antes de decifrar economiza a decifragem de quadros repetidos; mas a
// janela só avança DEPOIS que a tag confere, senão um quadro forjado com fcnt
// alto travaria o receptor para o nó legítimo. É a ordem do LoRaWAN (FCnt, MIC).

#include <Arduino.h>
#include <string.h>

#include "protocol.h"
#include "aead.h"

// ---------------------------------------------------------------------------
// Nonce derivado — NUNCA transmitido
// ---------------------------------------------------------------------------
//
//   byte 0     dev_id
//   bytes 1-4  fcnt (little-endian, mesma ordem do cabeçalho)
//   byte 5     direção (0 = uplink)
//   byte 6     versão do formato
//   bytes 7-15 zero
//
// INVARIANTE DE SEGURANÇA: (chave, dev_id, fcnt) nunca pode se repetir. Reuso de
// nonce é catastrófico em GCM (recupera a chave de autenticação) e quebra a
// confidencialidade no Ascon. Logo o fcnt precisa ser MONOTÔNICO ATRAVÉS DE
// REINÍCIOS do nó — em RTC memory no deep sleep e em NVS no boot frio. Um nó
// que reinicia e volta a fcnt=0 sob a mesma chave está reusando nonce.
// Ver docs/dossie-tcc.md §7: a mesma falha é vulnerabilidade, ataque e anomalia.
// A persistência está em fcnt_store.h (teto na NVS, salto no boot).

static constexpr uint8_t FRAME_DIR_UPLINK = 0x00;

inline void frame_nonce(uint8_t dev_id, uint32_t fcnt, uint8_t out[16]) {
    memset(out, 0, 16);
    out[0] = dev_id;
    memcpy(&out[1], &fcnt, sizeof(fcnt));
    out[5] = FRAME_DIR_UPLINK;
    out[6] = PAYLOAD_VERSION;
}

// ---------------------------------------------------------------------------

typedef enum {
    FRAME_OK = 0,
    FRAME_BAD_LEN,      // tamanho diferente de FRAME_WIRE_LEN
    FRAME_BAD_VERSION,  // cabeçalho com versão desconhecida
    FRAME_AUTH_FAIL,    // tag não confere: cabeçalho ou ciphertext adulterados,
                        // ou chave errada
} frame_result_t;

inline int frame_encode(const node_payload_t &p, const uint8_t key[16],
                        uint8_t wire[FRAME_WIRE_LEN]) {
    uint8_t raw[sizeof(node_payload_t)];
    memcpy(raw, &p, sizeof(raw));

    const uint8_t *hdr = raw;                     // 6 B: em claro, autenticados
    const uint8_t *app = raw + FRAME_HEADER_LEN;  // 4 B: cifrados

    uint8_t nonce[16];
    frame_nonce(p.dev_id, p.fcnt, nonce);

    memcpy(wire, hdr, FRAME_HEADER_LEN);
    return aead_seal(key, nonce, hdr, FRAME_HEADER_LEN, app, FRAME_APP_LEN,
                     wire + FRAME_HEADER_LEN,
                     wire + FRAME_HEADER_LEN + FRAME_APP_LEN);
}

// Lê os campos do cabeçalho SEM autenticar. Útil para a checagem de replay
// pré-decifragem. O chamador não deve confiar nesses valores para nada além
// de decidir se vale a pena decifrar.
inline bool frame_peek_header(const uint8_t *wire, size_t len,
                              uint8_t &version, uint8_t &dev_id, uint32_t &fcnt) {
    if (len != FRAME_WIRE_LEN) return false;
    version = wire[0];
    dev_id  = wire[1];
    memcpy(&fcnt, wire + 2, sizeof(fcnt));
    return true;
}

inline frame_result_t frame_decode(const uint8_t *wire, size_t len,
                                   const uint8_t key[16], node_payload_t &out) {
    if (len != FRAME_WIRE_LEN) return FRAME_BAD_LEN;
    if (wire[0] != PAYLOAD_VERSION) return FRAME_BAD_VERSION;

    uint8_t  version, dev_id;
    uint32_t fcnt;
    frame_peek_header(wire, len, version, dev_id, fcnt);

    uint8_t nonce[16];
    frame_nonce(dev_id, fcnt, nonce);

    uint8_t raw[sizeof(node_payload_t)];
    memcpy(raw, wire, FRAME_HEADER_LEN);

    const int rc = aead_open(key, nonce, wire, FRAME_HEADER_LEN,
                             wire + FRAME_HEADER_LEN, FRAME_APP_LEN,
                             wire + FRAME_HEADER_LEN + FRAME_APP_LEN,
                             raw + FRAME_HEADER_LEN);
    if (rc != 0) return FRAME_AUTH_FAIL;

    memcpy(&out, raw, sizeof(out));
    return FRAME_OK;
}
