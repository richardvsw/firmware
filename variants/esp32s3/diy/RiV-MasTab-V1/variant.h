#ifndef _VARIANT_RIV_MASTAB_V1_
#define _VARIANT_RIV_MASTAB_V1_

// MAS TAB SAMBILOTO V1 PCB: ESP32-S3-WROOM-1 N16R8, HT-RA62 (SX1262), 3.5" IPS ST7796 320x480 + FT6336
// (black LCD PCB, SD card on the main board). Settings follow the board maker's
// mesh-tab-3-5-IPS-black-capacitive-DIY env. Jumper wires on the "R=RESISTIVE TS" pads
// move touch to SDA 16 / RST 18 (silkscreen says 18 / 1).

#define CONFIG_SOC_IEEE802154_SUPPORTED 0

// ==================== POWER & SYSTEM ====================
#define PIN_3V3_EN 41 // 3.3 V LDO for the peripherals, on at boot, off in deep sleep (variant.cpp)

#define USE_POWERSAVE
#define SLEEP_TIME 180

#define BUTTON_PIN 0 // Boot button

#define PIN_BUZZER 39

// Battery on GPIO8 through 120k/100k; the INA219 (0x40) also reports voltage and charging
#define BATTERY_PIN 8
#define ADC_MULTIPLIER 2.2
#define ADC_CHANNEL ADC_CHANNEL_7 // GPIO8 = ADC1 channel 7 on ESP32-S3

// ==================== I2C BUS (touch FT6336 0x38, INA219 0x40) ====================
#define I2C_SDA 16
#define I2C_SCL 17

// ==================== GPS (header G T R V) ====================
#define HAS_GPS 1
#define PIN_GPS_EN 47
#define GPS_EN_ACTIVE LOW // P-channel switch on the GPS supply
#define GPS_RX_PIN 44
#define GPS_TX_PIN 43
#define GPS_BAUDRATE 9600
#define GPS_RX_ONLY 1 // the module does not answer the probe: read plain NMEA
#define GPS_THREAD_INTERVAL 50

// ==================== LORA (HT-RA62 / SX1262, SPI shared with the TFT) ====================
#define USE_SX1262
#define LORA_SCK 12
#define LORA_MISO 13
#define LORA_MOSI 11
#define LORA_CS 10
#define LORA_DIO0 -1
#define LORA_RESET 9
#define LORA_DIO1 14 // SX1262 IRQ

#define SX126X_CS LORA_CS
#define SX126X_DIO1 LORA_DIO1
#define SX126X_BUSY 21
#define SX126X_RESET LORA_RESET
#define SX126X_DIO2_AS_RF_SWITCH
#define SX126X_RXEN RADIOLIB_NC
#define SX126X_TXEN RADIOLIB_NC
#define SX126X_DIO3_TCXO_VOLTAGE 1.8
#define TCXO_OPTIONAL

// ==================== DISPLAY (ST7796, SPI2 shared with LoRa) ====================
#define HAS_TFT 1
#define TFT_CS 15

// ==================== TOUCH (FT6336) ====================
#define HAS_TOUCHSCREEN 1
#define TOUCH_RST 18 // held high at boot by variant.cpp

// ==================== SD CARD (own SPI bus) ====================
// CS 4, MOSI 42, MISO 48, SCK 40 - set in platformio.ini

#endif // _VARIANT_RIV_MASTAB_V1_
