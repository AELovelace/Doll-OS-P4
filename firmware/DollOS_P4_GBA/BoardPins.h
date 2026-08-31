#pragma once

#include <stdint.h>

//   BoardPins.h
//   CrowPanel Advance ESP32-P4 7.0-inch V1.1 pin map, in the same shape as DS's
//   BoardPins.h so files ported from there find the names they expect.
//
//   DS selects between three FNK0104 variants here. This port targets exactly one
//   board, so there is no variant macro -- but the constant names are kept
//   identical on purpose (see docs/PORT-FROM-DS.md, "keep the ported files
//   diffable").
//
//   Values come from Elecrow's V1.1 example; see THIRD_PARTY_NOTICES.md.

static constexpr const char* DOLL_BOARD_NAME = "CrowPanel Advance ESP32-P4 7.0 V1.1";

//   DS-Slave link. UART1 is full-duplex: RX carries keystrokes from DS-Slave's
//   GPIO17 TX, TX carries commands back to its GPIO18 RX. Both ends run 115200 8N1.
//   These are the pins Milestone 1 proved on hardware.
static constexpr int KEYBOARD_SERIAL_RX_PIN = 48;   // CrowPanel RXD1 <- DS-Slave GPIO17 TX.
static constexpr int SLAVE_LINK_TX_PIN      = 47;   // CrowPanel TXD1 -> DS-Slave GPIO18 RX.
static constexpr uint32_t KEYBOARD_SERIAL_BAUD = 115200;

//   Display. The panel itself is described to LovyanGFX in DollPanel.h; these are
//   the raw board facts that description is built from.
static constexpr int DOLL_DISPLAY_RESET_PIN     = 41;
static constexpr int DOLL_DISPLAY_BACKLIGHT_PIN = 31;
static constexpr int DOLL_DISPLAY_BACKLIGHT_HZ  = 30000;
static constexpr int DOLL_DISPLAY_BACKLIGHT_ON_LEVEL = 1;   // Active high on V1.1.

//   GT911 capacitive touch, on the same I2C bus.
static constexpr int TOUCH_RESET_PIN = 40;
static constexpr int TOUCH_INT_PIN   = 42;
static constexpr int I2C_SCL_PIN     = 46;
static constexpr int I2C_SDA_PIN     = 45;

//   Panel timings. LCD_CLK_MHZ and the porch values are the V1.1 numbers; DollPanel.h
//   is the only consumer.
static constexpr int PANEL_WIDTH   = 1024;
static constexpr int PANEL_HEIGHT  = 600;
static constexpr int LCD_CLK_MHZ   = 51;
static constexpr int LCD_HPW       = 70;
static constexpr int LCD_HBP       = 160;
static constexpr int LCD_HFP       = 160;
static constexpr int LCD_VPW       = 10;
static constexpr int LCD_VBP       = 23;
static constexpr int LCD_VFP       = 21;
static constexpr int MIPI_LANE_NUM  = 2;
static constexpr int MIPI_LANE_MBPS = 1000;

//   ESP32-C6 Wi-Fi co-processor, reached over 4-bit SDIO by ESP-Hosted.
//
//   From Elecrow's own ESPHome config for this exact board and revision
//   (example/V1.1/ESPHome/Code/advance-p4-7-inch.yaml in their repo). Their readme
//   corroborates it: "the pin mappings of the data lines D0-D3 chang[ed] from IO14,
//   IO15, IO16, IO17 to IO17, IO16, IO15, IO14" in V1.1. CLK and CMD were not
//   remapped, which is why only the data lines are called out there.
//
//   Two of these differ from what the Arduino core would otherwise use. The generic
//   esp32p4 variant hardcodes Espressif's Function-EV-Board map, whose data lines run
//   the other way and whose slave reset is GPIO54. Reset here is GPIO32.
static constexpr int C6_SDIO_CLK_PIN   = 18;
static constexpr int C6_SDIO_CMD_PIN   = 19;
static constexpr int C6_SDIO_D0_PIN    = 17;
static constexpr int C6_SDIO_D1_PIN    = 16;
static constexpr int C6_SDIO_D2_PIN    = 15;
static constexpr int C6_SDIO_D3_PIN    = 14;
static constexpr int C6_SDIO_RESET_PIN = 32;   // active high, matching the core's default

//   Onboard microSD slot. Elecrow's V1.1 Arduino and IDF SD examples agree with
//   the V1.1 schematic: the slot is a 1-bit SDMMC device on CLK/CMD/D0 below.
//   Their examples cap the bus at 10 MHz and enable the SDMMC internal pull-ups.
//   Storage.ino uses the IDF mount surface directly because Arduino's generic P4
//   variant assumes a different board and assigns its SD power switch to GPIO45,
//   which is this board's touch SDA pin.
static constexpr int SD_MMC_CLK_PIN = 43;
static constexpr int SD_MMC_CMD_PIN = 44;
static constexpr int SD_MMC_D0_PIN  = 39;
static constexpr int SD_MMC_FREQUENCY_KHZ = 10000;

//   Audio output. Elecrow's V1.1 README and schematic agree on a codec-free
//   standard-I2S path from the P4 into two fitted NS4168 digital amplifiers.
//   The ES8311/ES7210 blocks in the schematic are marked NC, so this revision
//   needs no MCLK or audio-control I2C traffic. GPIO30 drives amplifier shutdown
//   through a P-channel MOSFET: LOW is sound on, HIGH is shutdown.
static constexpr int AUDIO_I2S_WS_PIN   = 21;
static constexpr int AUDIO_I2S_BCLK_PIN = 22;
static constexpr int AUDIO_I2S_DOUT_PIN = 23;
static constexpr int AUDIO_I2S_MCLK_PIN = -1;
static constexpr int AUDIO_I2S_DIN_PIN  = -1;
static constexpr int AUDIO_AMP_ENABLE_PIN = 30;
static constexpr int AUDIO_AMP_ENABLED_LEVEL  = 0;
static constexpr int AUDIO_AMP_DISABLED_LEVEL = 1;

//   The SDIO bus runs at 40 MHz. A pin shared with anything else here would not be a
//   logic bug but a driver fight, so every one of the seven is checked against every
//   pin this board already owns. This is the guard this file exists for.
#define DOLL_PIN_IS_FREE(p) \
    ((p) != KEYBOARD_SERIAL_RX_PIN && (p) != SLAVE_LINK_TX_PIN && \
     (p) != DOLL_DISPLAY_RESET_PIN && (p) != DOLL_DISPLAY_BACKLIGHT_PIN && \
     (p) != TOUCH_RESET_PIN && (p) != TOUCH_INT_PIN && \
     (p) != I2C_SCL_PIN && (p) != I2C_SDA_PIN)

static_assert(DOLL_PIN_IS_FREE(C6_SDIO_CLK_PIN) && DOLL_PIN_IS_FREE(C6_SDIO_CMD_PIN) &&
              DOLL_PIN_IS_FREE(C6_SDIO_D0_PIN) && DOLL_PIN_IS_FREE(C6_SDIO_D1_PIN) &&
              DOLL_PIN_IS_FREE(C6_SDIO_D2_PIN) && DOLL_PIN_IS_FREE(C6_SDIO_D3_PIN) &&
              DOLL_PIN_IS_FREE(C6_SDIO_RESET_PIN),
              "A C6 SDIO pin collides with the panel, touch or DS-Slave UART");

#define DOLL_PIN_IS_FREE_FROM_C6(p) \
    ((p) != C6_SDIO_CLK_PIN && (p) != C6_SDIO_CMD_PIN && \
     (p) != C6_SDIO_D0_PIN && (p) != C6_SDIO_D1_PIN && \
     (p) != C6_SDIO_D2_PIN && (p) != C6_SDIO_D3_PIN && \
     (p) != C6_SDIO_RESET_PIN)

static_assert(SD_MMC_CLK_PIN != SD_MMC_CMD_PIN &&
              SD_MMC_CLK_PIN != SD_MMC_D0_PIN &&
              SD_MMC_CMD_PIN != SD_MMC_D0_PIN,
              "The microSD SDMMC pins must be different");
static_assert(DOLL_PIN_IS_FREE(SD_MMC_CLK_PIN) &&
              DOLL_PIN_IS_FREE(SD_MMC_CMD_PIN) &&
              DOLL_PIN_IS_FREE(SD_MMC_D0_PIN) &&
              DOLL_PIN_IS_FREE_FROM_C6(SD_MMC_CLK_PIN) &&
              DOLL_PIN_IS_FREE_FROM_C6(SD_MMC_CMD_PIN) &&
              DOLL_PIN_IS_FREE_FROM_C6(SD_MMC_D0_PIN),
              "A microSD pin collides with another V1.1 peripheral");

static_assert(AUDIO_I2S_WS_PIN != AUDIO_I2S_BCLK_PIN &&
              AUDIO_I2S_WS_PIN != AUDIO_I2S_DOUT_PIN &&
              AUDIO_I2S_BCLK_PIN != AUDIO_I2S_DOUT_PIN,
              "The audio I2S pins must be different");
static_assert(DOLL_PIN_IS_FREE(AUDIO_I2S_WS_PIN) &&
              DOLL_PIN_IS_FREE(AUDIO_I2S_BCLK_PIN) &&
              DOLL_PIN_IS_FREE(AUDIO_I2S_DOUT_PIN) &&
              DOLL_PIN_IS_FREE(AUDIO_AMP_ENABLE_PIN) &&
              DOLL_PIN_IS_FREE_FROM_C6(AUDIO_I2S_WS_PIN) &&
              DOLL_PIN_IS_FREE_FROM_C6(AUDIO_I2S_BCLK_PIN) &&
              DOLL_PIN_IS_FREE_FROM_C6(AUDIO_I2S_DOUT_PIN) &&
              DOLL_PIN_IS_FREE_FROM_C6(AUDIO_AMP_ENABLE_PIN),
              "An audio pin collides with another V1.1 peripheral");
static_assert(AUDIO_I2S_WS_PIN != SD_MMC_CLK_PIN &&
              AUDIO_I2S_WS_PIN != SD_MMC_CMD_PIN &&
              AUDIO_I2S_WS_PIN != SD_MMC_D0_PIN &&
              AUDIO_I2S_BCLK_PIN != SD_MMC_CLK_PIN &&
              AUDIO_I2S_BCLK_PIN != SD_MMC_CMD_PIN &&
              AUDIO_I2S_BCLK_PIN != SD_MMC_D0_PIN &&
              AUDIO_I2S_DOUT_PIN != SD_MMC_CLK_PIN &&
              AUDIO_I2S_DOUT_PIN != SD_MMC_CMD_PIN &&
              AUDIO_I2S_DOUT_PIN != SD_MMC_D0_PIN &&
              AUDIO_AMP_ENABLE_PIN != SD_MMC_CLK_PIN &&
              AUDIO_AMP_ENABLE_PIN != SD_MMC_CMD_PIN &&
              AUDIO_AMP_ENABLE_PIN != SD_MMC_D0_PIN,
              "An audio pin collides with the V1.1 microSD bus");

static_assert(KEYBOARD_SERIAL_RX_PIN != SLAVE_LINK_TX_PIN,
              "The DS-Slave UART pins must be different");
static_assert(SLAVE_LINK_TX_PIN != TOUCH_RESET_PIN &&
              SLAVE_LINK_TX_PIN != TOUCH_INT_PIN &&
              SLAVE_LINK_TX_PIN != I2C_SCL_PIN &&
              SLAVE_LINK_TX_PIN != I2C_SDA_PIN &&
              SLAVE_LINK_TX_PIN != DOLL_DISPLAY_BACKLIGHT_PIN &&
              SLAVE_LINK_TX_PIN != DOLL_DISPLAY_RESET_PIN,
              "DS-Slave TX conflicts with an onboard display/touch pin");
static_assert(KEYBOARD_SERIAL_RX_PIN != TOUCH_RESET_PIN &&
              KEYBOARD_SERIAL_RX_PIN != TOUCH_INT_PIN &&
              KEYBOARD_SERIAL_RX_PIN != I2C_SCL_PIN &&
              KEYBOARD_SERIAL_RX_PIN != I2C_SDA_PIN &&
              KEYBOARD_SERIAL_RX_PIN != DOLL_DISPLAY_BACKLIGHT_PIN &&
              KEYBOARD_SERIAL_RX_PIN != DOLL_DISPLAY_RESET_PIN,
              "DS-Slave RX conflicts with an onboard display/touch pin");
