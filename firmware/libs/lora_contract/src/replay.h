#pragma once
//
// Janela anti-replay por fluxo (um por dev_id no gateway).
//
// Política: aceita apenas fcnt ESTRITAMENTE MAIOR que o último aceito. Buracos
// são permitidos (perda de pacote não é replay); igual ou menor é rejeitado.
// Com fcnt de 32 bits não há wraparound prático (~680 anos a 5 s), então não é
// preciso a janela de tolerância que o LoRaWAN 1.0.4 usa para os 16 bits do
// FCnt no ar (MAX_FCNT_GAP).
//
// check e commit são SEPARADOS de propósito. O gateway deve:
//     if (!replay_check(s, fcnt)) descarta;      // barato, antes de decifrar
//     if (frame_decode(...) != FRAME_OK) descarta;
//     replay_commit(s, fcnt);                    // só depois de autenticar
// Se commit acontecesse antes da autenticação, um quadro FORJADO com fcnt alto
// avançaria a janela e o nó legítimo passaria a ser rejeitado — negação de
// serviço por replay. Há um teste para isso.
//
// Reinício do nó zera o fcnt e, sob esta política, todo quadro seguinte seria
// rejeitado. A solução correta NÃO é afrouxar a janela: é o nó persistir o fcnt
// (RTC memory + NVS), o que a invariante de nonce em frame.h já exige. Mesma
// medida, dois problemas — ver docs/dossie-tcc.md §7. replay_reset existe para
// operação manual (reprovisionamento), não para uso automático.

#include <Arduino.h>

typedef struct {
    bool     seen;
    uint32_t last_fcnt;
} replay_state_t;

inline void replay_reset(replay_state_t &s) {
    s.seen = false;
    s.last_fcnt = 0;
}

// Puro: não altera estado.
inline bool replay_check(const replay_state_t &s, uint32_t fcnt) {
    return !s.seen || fcnt > s.last_fcnt;
}

// Chamar SOMENTE após a tag do quadro conferir.
inline void replay_commit(replay_state_t &s, uint32_t fcnt) {
    s.seen = true;
    s.last_fcnt = fcnt;
}
