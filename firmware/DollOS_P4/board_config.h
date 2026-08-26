#pragma once

/*********************** Pin define ***********************/

// This map targets the CrowPanel Advance ESP32-P4 7.0-inch hardware V1.1 only.
#define DOLL_BOARD_NAME "CrowPanel Advance ESP32-P4 7.0 V1.1"

// The external HY2.0 UART1 connector is routed to these ESP32-P4 GPIOs.
#define DOLL_SLAVE_UART_NUM       (1)      // Use Arduino HardwareSerial/Serial1 for the DS-Slave link.
#define DOLL_SLAVE_UART_TX_PIN    (47)     // CrowPanel TXD1; connect to DS-Slave GPIO18 RX.
#define DOLL_SLAVE_UART_RX_PIN    (48)     // CrowPanel RXD1; connect to DS-Slave GPIO17 TX.
#define DOLL_SLAVE_UART_BAUD      (115200) // Match DS-Slave's UART1 baud rate.

// GPIO pins for GT911 touch panel
#define Touch_GPIO_RST      (40)    // Reset pin
#define Touch_GPIO_INT      (42)    // Interrupt pin

// GPIO pins for I2C, has touch chip GT911
#define I2C_GPIO_SCL        (46)    // GPIO number used for I2C SCL (clock) line
#define I2C_GPIO_SDA        (45)    // GPIO number used for I2C SDA (data) line

// GPIO pins for display backlight
#define LCD_GPIO_BLIGHT     (31)    // LCD Blight GPIO
#define BLIGHT_PWM_Hz       (30000) // LCD Blight PWM Hz
#define BLIGHT_ON_LEVEL     (1)     // Active level, 0: low, 1: high

// GPIO pins for display
#define LCD_GPIO_RST        (41)    // LCD Blight GPIO

// panel parameters
#define V_size              (600)  // Vertical resolution (Y-axis)
#define H_size              (1024)  // Horizontal resolution (X-axis)
#define LCD_CLK_MHZ         (51)
#define LCD_HPW             (70)
#define LCD_HBP             (160)
#define LCD_HFP             (160)
#define LCD_VPW             (10)
#define LCD_VBP             (23)
#define LCD_VFP             (21)

static_assert(DOLL_SLAVE_UART_TX_PIN != DOLL_SLAVE_UART_RX_PIN,
              "The DS-Slave UART pins must be different");
static_assert(DOLL_SLAVE_UART_TX_PIN != Touch_GPIO_RST &&
              DOLL_SLAVE_UART_TX_PIN != Touch_GPIO_INT &&
              DOLL_SLAVE_UART_TX_PIN != I2C_GPIO_SCL &&
              DOLL_SLAVE_UART_TX_PIN != I2C_GPIO_SDA &&
              DOLL_SLAVE_UART_TX_PIN != LCD_GPIO_BLIGHT &&
              DOLL_SLAVE_UART_TX_PIN != LCD_GPIO_RST,
              "DS-Slave TX conflicts with an onboard display/touch pin");
static_assert(DOLL_SLAVE_UART_RX_PIN != Touch_GPIO_RST &&
              DOLL_SLAVE_UART_RX_PIN != Touch_GPIO_INT &&
              DOLL_SLAVE_UART_RX_PIN != I2C_GPIO_SCL &&
              DOLL_SLAVE_UART_RX_PIN != I2C_GPIO_SDA &&
              DOLL_SLAVE_UART_RX_PIN != LCD_GPIO_BLIGHT &&
              DOLL_SLAVE_UART_RX_PIN != LCD_GPIO_RST,
              "DS-Slave RX conflicts with an onboard display/touch pin");
/*********************** Pin define ***********************/
