#pragma once
//
// Placa Heltec WiFi LoRa 32 V3 (ESP32-S3FN8 + SX1262, variante HF).
//
// Só o que é propriedade do HARDWARE: pinagem e características elétricas. O que
// define a rede (frequência, modulação, payload) mora em protocol.h.
//
// Fonte única da verdade da pinagem: não redescobrir pino em outro arquivo.
//
// AVISO: nunca energizar a placa sem a antena IPEX conectada — degrada o PA do
// SX1262 de forma permanente.

#include <Arduino.h>

// ---------------------------------------------------------------------------
// Pinagem (manual do fabricante)
// ---------------------------------------------------------------------------

// Rádio SX1262 — barramento SPI dedicado
static constexpr int8_t PIN_LORA_NSS  = 8;
static constexpr int8_t PIN_LORA_SCK  = 9;
static constexpr int8_t PIN_LORA_MOSI = 10;
static constexpr int8_t PIN_LORA_MISO = 11;
static constexpr int8_t PIN_LORA_RST  = 12;
static constexpr int8_t PIN_LORA_BUSY = 13;
static constexpr int8_t PIN_LORA_DIO1 = 14;

// Display OLED SSD1306 (I2C)
static constexpr int8_t PIN_OLED_SDA = 17;
static constexpr int8_t PIN_OLED_SCL = 18;
static constexpr int8_t PIN_OLED_RST = 21;

// Alimentação dos periféricos externos (OLED inclusive). ATIVO EM LOW:
// digitalWrite(PIN_VEXT_CTRL, LOW) LIGA. Esse é o motivo nº 1 de OLED apagado.
static constexpr int8_t PIN_VEXT_CTRL = 36;

// Diversos
static constexpr int8_t PIN_LED_WHITE  = 35;  // LED branco onboard
static constexpr int8_t PIN_BUTTON_PRG = 0;   // botão PRG (ativo em LOW)
static constexpr int8_t PIN_VBAT_ADC   = 1;   // leitura da bateria
static constexpr int8_t PIN_ADC_CTRL   = 37;  // habilita o divisor do VBAT

// ---------------------------------------------------------------------------
// Característica elétrica da placa
// ---------------------------------------------------------------------------

// A V3 alimenta o TCXO pelo DIO3. Com 0.0 V o oscilador não parte e o
// radio.begin() devolve timeout — é a falha de bring-up mais comum desta placa.
// Fica aqui, e não em protocol.h, porque é propriedade da placa: outra placa com
// o mesmo SX1262 e cristal comum usaria 0.0.
static constexpr float RADIO_TCXO_V = 1.8f;
