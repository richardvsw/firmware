// Guition 2.8" ESP32 "CYD", resistive touch, used MQTT only (no LoRa radio).
//
// UNCONFIRMED: no pinout for the resistive model was found. Screen pins and backlight 27 come from the pin file of the
// related capacitive model (JC2432W328C). Touch pins are the ones the common CYD (ESP32-2432S028R) uses.
#pragma once

#define HAS_SCREEN 1
#define HAS_SPI_TFT 1
#define USE_TFTDISPLAY 1
#define HAS_TOUCHSCREEN 1

#define ST7789_CS 15
#define ST7789_RS 2 // DC
#define ST7789_SDA 13
#define ST7789_SCK 14
#define ST7789_MISO 12
#define ST7789_RESET -1
#define ST7789_BUSY -1
#define ST7789_BL 27
#define ST7789_SPI_HOST SPI2_HOST
#define SPI_FREQUENCY 40000000
#define SPI_READ_FREQUENCY 16000000
#define TFT_BL ST7789_BL
#define TFT_BACKLIGHT_ON HIGH
#define TFT_WIDTH 240
#define TFT_HEIGHT 320
#define TFT_OFFSET_X 0
#define TFT_OFFSET_Y 0
#define TFT_OFFSET_ROTATION 0

// resistive touch (XPT2046) on its own SPI pins
#define RIV_TOUCH_CS 33
#define RIV_TOUCH_SCLK 25
#define RIV_TOUCH_MOSI 32
#define RIV_TOUCH_MISO 39
// required by the shared ST7789 touch code, then replaced by the XPT2046 settings above
#define SCREEN_TOUCH_INT -1
#define TOUCH_I2C_PORT 0
#define TOUCH_SLAVE_ADDRESS 0

#define BUTTON_PIN 0 // BOOT button

#define I2C_SDA 21
#define I2C_SCL 22

#define HAS_GPS 0

// no LoRa radio is fitted
#define LORA_SCK -1
#define LORA_MISO -1
#define LORA_MOSI -1
#define LORA_CS -1
