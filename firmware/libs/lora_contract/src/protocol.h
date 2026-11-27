#pragma once
//
// CONTRATO DA REDE — precisa ser idêntico nas duas pontas.
//
// Compartilhado por node, gateway e power_bench via `lib_extra_dirs`. Existe uma
// cópia só de propósito: divergência de frequência, SF, BW, CR, sync word ou
// layout de quadro entre as pontas não gera erro de compilação — gera "o
// gateway parou de receber", sem mensagem nenhuma.
//
// Modelo de referência conceitual: LoRaWAN 1.0.4 (docs/decisoes/011-*.md).
// A implementação é P2P; o quadro v2 espelha o PHYPayload do LoRaWAN —
// cabeçalho em claro autenticado, payload cifrado, tag (docs/decisoes/012-*.md).

#include <Arduino.h>

// ---------------------------------------------------------------------------
// Parâmetros de rádio — LoRa P2P (não LoRaWAN)
// ---------------------------------------------------------------------------

// 916.8 MHz = canal 8 da sub-banda 2 do plano AU915, dentro da faixa de radiação
// restrita autorizada pela ANATEL (915–928 MHz).
static constexpr float RADIO_FREQ_MHZ = 916.8f;

// SF e potência aceitam valor de compilação (-D LINK_SF=12, -D LINK_TX_DBM=-9),
// só para o teste de alcance (docs/teste-alcance.md). Sem as opções valem os
// valores das coletas, e o binário é o mesmo de antes. As duas pontas precisam
// do MESMO LINK_SF: um nó em SF12 e um gateway em SF7 não se ouvem, sem erro.
#ifndef LINK_SF
#define LINK_SF 7
#endif
#ifndef LINK_TX_DBM
#define LINK_TX_DBM 5
#endif

static_assert((LINK_SF) >= 7 && (LINK_SF) <= 12, "LINK_SF precisa estar entre 7 e 12");
// Teto em 5 dBm de propósito: subir a potência é decisão a discutir (ADR-003),
// não um efeito colateral de um ambiente de compilação.
static_assert((LINK_TX_DBM) >= -9 && (LINK_TX_DBM) <= 5,
              "LINK_TX_DBM precisa estar entre -9 e 5 dBm");

static constexpr float    RADIO_BW_KHZ   = 125.0f;
static constexpr uint8_t  RADIO_SF       = (LINK_SF);
static constexpr uint8_t  RADIO_CR       = 5;  // taxa 4/5
static constexpr uint16_t RADIO_PREAMBLE = 8;

// Sync word "privada" (0x12). A 0x34 é reservada para redes LoRaWAN públicas e
// faria o rádio conversar com quadros que não são nossos.
static constexpr uint8_t RADIO_SYNC_WORD = 0x12;

// 5 dBm em bancada, não os 21 dBm que a placa faz: com as duas placas na mesma
// mesa, potência alta satura o receptor e o RSSI vira lixo. Como RSSI é variável
// de entrada dos modelos, medir errado agora contamina o dataset. Só aumentar
// nos testes de alcance — e o dataset de depois não se mistura com o de antes.
static constexpr int8_t RADIO_TX_DBM = (LINK_TX_DBM);

// ---------------------------------------------------------------------------
// Payload LÓGICO — o que a aplicação vê. Inalterado desde a v1.
// ---------------------------------------------------------------------------
//
// Os offsets são interface com as frentes de criptografia e de ML e estão
// travados por teste. O que muda na v2 é só a CODIFICAÇÃO NO AR (abaixo).
//
// fcnt é de 32 bits (e não 16) porque o frame counter é variável candidata dos
// modelos (seção 3.2.2) — 16 bits dariam wraparound em ~91 h a 5 s. E porque,
// na v2, ele alimenta o nonce: reuso de fcnt sob a mesma chave é falha
// criptográfica (ver frame.h).

typedef struct __attribute__((packed)) {
    uint8_t  version;      // versão do formato        | cabeçalho: em claro,
    uint8_t  dev_id;       // identificador do nó      | AUTENTICADO (AD)
    uint32_t fcnt;         // frame counter monotônico |
    int16_t  temp_c_x100;  // temperatura em °C * 100  | dados de aplicação:
    uint16_t lux;          // iluminância em lux       | CIFRADOS
} node_payload_t;

static_assert(sizeof(node_payload_t) == 10,
              "node_payload_t precisa ter exatamente 10 bytes");

static constexpr uint8_t PAYLOAD_VERSION = 2;

// ---------------------------------------------------------------------------
// Quadro NO AR — v2
// ---------------------------------------------------------------------------
//
//   | cabeçalho (6 B, claro)  | ciphertext (4 B) | tag (16 B) |  = 26 bytes
//   | version dev_id fcnt     | temp_c  lux      |            |
//     `-- associated data do AEAD: autenticado, não cifrado
//
// Espelha o LoRaWAN 1.0.4: FHDR (DevAddr, FCnt) em claro coberto pelo MIC,
// FRMPayload cifrado. Permite ao receptor (a) ler o fcnt sem decifrar, como um
// network server, e (b) rejeitar replay ANTES da decifragem.
//
// O nonce NÃO é transmitido: deriva de (dev_id, fcnt, direção), como o bloco de
// contador do LoRaWAN deriva de (DevAddr, FCnt, Dir). Economia: 42 -> 26 bytes.

static constexpr size_t FRAME_HEADER_LEN = 6;
static constexpr size_t FRAME_APP_LEN    = 4;
static constexpr size_t FRAME_TAG_LEN    = 16;
static constexpr size_t FRAME_WIRE_LEN   = FRAME_HEADER_LEN + FRAME_APP_LEN + FRAME_TAG_LEN;

static_assert(FRAME_HEADER_LEN + FRAME_APP_LEN == sizeof(node_payload_t),
              "cabeçalho + app precisam cobrir exatamente o payload lógico");
static_assert(FRAME_WIRE_LEN == 26, "quadro v2 tem 26 bytes");

// Teto de payload de aplicação do DR0 (SF12/BW125) nos parâmetros regionais
// AU915. O P2P não tem esse limite fisicamente, mas o LoRaWAN é o modelo de
// referência — manter a folga sustenta a justificativa do binário.
static constexpr size_t FRAME_MAX_WIRE_LEN_DR0 = 51;
static_assert(FRAME_WIRE_LEN <= FRAME_MAX_WIRE_LEN_DR0, "quadro não cabe em DR0");

// ---------------------------------------------------------------------------
// Chave de rede — PLACEHOLDER
// ---------------------------------------------------------------------------
//
// Chave fixa no firmware é extraível da flash. Gestão de chaves (provisionamento,
// rotação, flash encryption / secure boot do S3) está FORA do escopo e é
// limitação declarada (docs/dossie-tcc.md §6.4). Existe para o mecanismo ser
// testável; não é segredo.
//
// TODO(seção limitações): substituir por chave provisionada por dispositivo.

static const uint8_t NETWORK_KEY[16] = {
    0x54, 0x43, 0x43, 0x2d, 0x4c, 0x6f, 0x52, 0x61,
    0x2d, 0x31, 0x2e, 0x30, 0x2e, 0x34, 0x21, 0x21,
};

// ---------------------------------------------------------------------------
// Parâmetros da rede
// ---------------------------------------------------------------------------

// Identificador do nó. O gateway separa séries temporais e janelas anti-replay
// por dev_id; um segundo nó precisa do seu.
static constexpr uint8_t NODE_DEV_ID = 1;

// Cadência de transmissão. Define o inter_arrival_ms esperado, que é variável de
// entrada dos modelos (seção 3.2.2): mudar no meio de uma coleta cria quebra de
// regime que o detector lê como anomalia. Se mudar, comece um dataset novo.
static constexpr uint32_t TX_PERIOD_MS = 5000;
