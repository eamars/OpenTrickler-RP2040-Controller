#ifndef ESP32S3_PICO_CONFIG_H_
#define ESP32S3_PICO_CONFIG_H_

/*
 * The controller board's pins with the Waveshare ESP32-S3-Pico in its Pico socket (ADR-007): each signal on the
 * ESP32-S3 pin that sits where the Pico's did (raspberrypi_pico_w_config.h), every one checked on the board in the
 * V2.1 controller's socket (ADR-007, gate 1). The names are the Pico's map's, so a module reads either.
 *
 * A port's number is the S3's own: UART1 and UART2 (UART0 is the module's CH343's, where the ROM prints), I2C0, and
 * SPI2 (ESP-IDF's SPI2_HOST).
 */

#define DISPLAY0_SPI 2
#define DISPLAY0_RX_PIN 42          // the Pico's GP16: not connected on V2.1
#define DISPLAY0_TX_PIN 2
#define DISPLAY0_CS_PIN 41
#define DISPLAY0_SCK_PIN 1
#define DISPLAY0_A0_PIN 4
#define DISPLAY0_RESET_PIN 5

#define BUTTON0_ENCODER_PIN1 40
#define BUTTON0_ENCODER_PIN2 39
#define BUTTON0_ENC_PIN 6
#define BUTTON0_RST_PIN 37

#define NEOPIXEL_PIN 38
#define NEOPIXEL_PWM3_PIN 9

#define MOTOR_UART 2
#define MOTOR_UART_TX 15
#define MOTOR_UART_RX 16

#define COARSE_MOTOR_ADDR 0
#define COARSE_MOTOR_EN_PIN 17
#define COARSE_MOTOR_STEP_PIN 14
#define COARSE_MOTOR_DIR_PIN 13

#define FINE_MOTOR_ADDR 1
#define FINE_MOTOR_EN_PIN 34
#define FINE_MOTOR_STEP_PIN 33
#define FINE_MOTOR_DIR_PIN 18

#define SCALE_UART 1
#define SCALE_UART_BAUDRATE 19200
#define SCALE_UART_TX 11
#define SCALE_UART_RX 12

#define EEPROM_I2C 0
#define EEPROM_SDA_PIN 35
#define EEPROM_SCL_PIN 36
#define EEPROM_ADDR 0x50

#define SERVO0_PWM_PIN 7
#define SERVO1_PWM_PIN 8

// The module's own LED, a WS2812 on GPIO21 (Waveshare's schematic: through R19), sent by SPI3: in the Pico W's radio
// LED's place (ADR-007, gate 5)
#define MODULE_LED_PIN 21
#define MODULE_LED_SPI 3

#endif  // ESP32S3_PICO_CONFIG_H_
