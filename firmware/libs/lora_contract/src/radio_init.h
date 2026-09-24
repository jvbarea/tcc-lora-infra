#pragma once
//
// Inicialização do SX1262 na Heltec V3 — compartilhada entre nó e gateway.
//
// O nó e o gateway divergem no que FAZEM com o rádio (transmitir vs. receber),
// mas a inicialização precisa ser byte a byte idêntica: qualquer diferença de
// frequência, SF, BW, CR ou sync word entre os dois e eles simplesmente não se
// enxergam — e o sintoma é "não recebe nada", sem nenhuma mensagem de erro.
// Por isso mora aqui, e não duplicado nos dois main.cpp.

#include <Arduino.h>
#include <RadioLib.h>
#include <SPI.h>
#include "board_config.h"
#include "protocol.h"

// Barramento SPI dedicado ao rádio. Não dá para usar o SPI default: no ESP32-S3
// ele aponta para outros pinos, e o SX1262 desta placa está no 9/10/11.
inline SPIClass &lora_spi() {
    static SPIClass spi(FSPI);
    return spi;
}

// Traduz o código de erro do RadioLib para uma pista acionável. As três causas
// abaixo cobrem quase tudo que dá errado no primeiro bring-up desta placa.
inline const char *radio_error_hint(int16_t state) {
    switch (state) {
        case RADIOLIB_ERR_CHIP_NOT_FOUND:
            return "SX1262 nao respondeu: conferir pinos SPI (9/10/11) e NSS (8)";
        case RADIOLIB_ERR_SPI_CMD_TIMEOUT:
            return "timeout de SPI: quase sempre TCXO. O DIO3 alimenta o "
                   "oscilador; com 0.0 V ele nao parte";
        case RADIOLIB_ERR_INVALID_FREQUENCY:
            return "frequencia fora da faixa da variante HF da placa";
        case RADIOLIB_ERR_INVALID_OUTPUT_POWER:
            return "potencia fora do range do SX1262 (-9 a +22 dBm)";
        default:
            return "ver os codigos RADIOLIB_ERR_* em RadioLib/src/TypeDef.h";
    }
}

// Aplica toda a configuração de rádio. Devolve RADIOLIB_ERR_NONE em caso de
// sucesso, ou o código do RadioLib no primeiro passo que falhar.
inline int16_t radio_setup(SX1262 &radio) {
    lora_spi().begin(PIN_LORA_SCK, PIN_LORA_MISO, PIN_LORA_MOSI, PIN_LORA_NSS);

    // O último parâmetro (useRegulatorLDO = false) mantém o regulador em DC-DC,
    // que é como a V3 é montada. Se o rádio inicializar mas a transmissão sair
    // instável, este é o primeiro parâmetro a testar em true.
    int16_t state = radio.begin(RADIO_FREQ_MHZ, RADIO_BW_KHZ, RADIO_SF, RADIO_CR,
                                RADIO_SYNC_WORD, RADIO_TX_DBM, RADIO_PREAMBLE,
                                RADIO_TCXO_V, false);
    if (state != RADIOLIB_ERR_NONE) {
        return state;
    }

    // Nesta placa o DIO2 comuta o switch de antena. Sem isto o rádio inicializa
    // normalmente, transmite sem erro e o alcance é ridículo — é a falha mais
    // traiçoeira da V3, porque nada no software indica que há algo errado.
    state = radio.setDio2AsRfSwitch(true);
    if (state != RADIOLIB_ERR_NONE) {
        return state;
    }

    return RADIOLIB_ERR_NONE;
}

// Imprime o banner de aceite do Marco 2, ou o erro com a pista correspondente.
inline void radio_report(int16_t state) {
    if (state == RADIOLIB_ERR_NONE) {
        Serial.printf("radio OK: %.1f MHz SF%u BW%.0f CR4/%u TX%ddBm sync0x%02X\n",
                      RADIO_FREQ_MHZ, RADIO_SF, RADIO_BW_KHZ, RADIO_CR,
                      RADIO_TX_DBM, RADIO_SYNC_WORD);
    } else {
        Serial.printf("radio FALHOU: codigo %d\n", state);
        Serial.printf("  -> %s\n", radio_error_hint(state));
    }
}
