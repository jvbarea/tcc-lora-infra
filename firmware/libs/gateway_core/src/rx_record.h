#pragma once
//
// Registro de um quadro recebido — POD de tamanho fixo.
//
// Atravessa a fila FreeRTOS entre o nucleo da recepcao (1) e o do uplink (0)
// POR COPIA, sem ponteiros: nenhum dos lados precisa saber quanto tempo o outro
// vai segurar o dado. Os parametros de radio (freq/sf/bw/cr) nao entram aqui:
// sao constantes do contrato (protocol.h) e sao acrescentados na serializacao.

#include <Arduino.h>

typedef struct {
    uint8_t  dev_id;
    uint32_t fcnt;
    float    rssi;
    float    snr;
    uint32_t rx_ts_ms;          // millis() do gateway na recepcao — base do inter_arrival
    int32_t  inter_arrival_ms;  // -1 = null (primeiro quadro da sessao, ADR-007)
    int16_t  temp_c_x100;
    uint16_t lux;
    uint16_t session_n;         // sessao deste dev_id; incrementa quando o fcnt regride
} rx_record_t;

// Medidas de tempo de um quadro no gateway. Viajam AO LADO do registro, e nao
// dentro dele: so o caminho que mede as preenche (hoje, o Ascon), e quem nao
// mede nao precisa saber que existem. 0 = nao medido, e o campo nao e emitido.
typedef struct {
    uint32_t aead_cycles;  // ciclos de CPU da operacao AEAD de decifragem (so a primitiva)
    uint32_t sec_call_us;  // us da validacao inteira: tag, replay e gravacao do contador
} rx_timing_t;
