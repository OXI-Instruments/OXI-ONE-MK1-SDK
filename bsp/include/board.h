#ifndef BOARD_H
#define BOARD_H

#include "stm32f4xx_hal.h"

/*
 * OXI ONE (MK1) hardware map.
 *
 * MCU: GigaDevice GD32F405RG (STM32F405RG compatible), 8 MHz crystal, 168 MHz.
 * Pins are taken from the official firmware. Pins marked "unverified" have
 * not been confirmed on hardware yet.
 */

/*
 * Front panel bus, SPI1: shift registers for the pads, function buttons and
 * encoders (MISO), the gate outputs (MOSI, latched by GATES_LATCH), and the
 * TM1638-style driver for the function button LEDs (own chip select).
 */
#define PANEL_SPI               SPI1
#define PANEL_SCK_PORT          GPIOA
#define PANEL_SCK_PIN           GPIO_PIN_5
#define PANEL_MISO_PORT         GPIOA
#define PANEL_MISO_PIN          GPIO_PIN_6
#define PANEL_MOSI_PORT         GPIOA
#define PANEL_MOSI_PIN          GPIO_PIN_7
#define PANEL_LATCH_PORT        GPIOA
#define PANEL_LATCH_PIN         GPIO_PIN_2
#define PANEL_RCLK_PORT         GPIOA
#define PANEL_RCLK_PIN          GPIO_PIN_4
#define GATES_LATCH_PORT        GPIOA
#define GATES_LATCH_PIN         GPIO_PIN_8
#define BUTTON_LEDS_CS_PORT     GPIOA
#define BUTTON_LEDS_CS_PIN      GPIO_PIN_15

/* Mute button, read directly (high = pressed). Held at power-on, it starts the bootloader. */
#define MUTE_BTN_PORT           GPIOB
#define MUTE_BTN_PIN            GPIO_PIN_0

/* Pad grid LEDs: one chain of 128 WS2812, PWM on TIM2 channel 2. */
#define GRID_LEDS_PORT          GPIOA
#define GRID_LEDS_PIN           GPIO_PIN_1

/* OLED (SSD1306 compatible, 128x64) on SPI3, transmit only. */
#define OLED_SPI                SPI3
#define OLED_SCK_PORT           GPIOB
#define OLED_SCK_PIN            GPIO_PIN_3
#define OLED_MOSI_PORT          GPIOC
#define OLED_MOSI_PIN           GPIO_PIN_12
#define OLED_DC_PORT            GPIOC
#define OLED_DC_PIN             GPIO_PIN_13
#define OLED_CS_PORT            GPIOC
#define OLED_CS_PIN             GPIO_PIN_14
#define OLED_RES_PORT           GPIOC
#define OLED_RES_PIN            GPIO_PIN_15

/* SPI NOR flash for user data (8 MB, 256 B pages, 4 KB sectors) on SPI2. */
#define STORAGE_SPI             SPI2
#define STORAGE_SCK_PORT        GPIOB
#define STORAGE_SCK_PIN         GPIO_PIN_13
#define STORAGE_MISO_PORT       GPIOC
#define STORAGE_MISO_PIN        GPIO_PIN_2
#define STORAGE_MOSI_PORT       GPIOC
#define STORAGE_MOSI_PIN        GPIO_PIN_3
#define STORAGE_CS_PORT         GPIOC
#define STORAGE_CS_PIN          GPIO_PIN_4

/* MIDI over TRS, 31250 baud. The output circuit inverts, so USART1 TX is inverted. */
#define MIDI_OUT_UART           USART1
#define MIDI_OUT_PORT           GPIOA
#define MIDI_OUT_PIN            GPIO_PIN_9
#define MIDI_IN_UART            USART2
#define MIDI_IN_PORT            GPIOA
#define MIDI_IN_PIN             GPIO_PIN_3

/*
 * GD32 only: USART_CTL3, bit 9 inverts the TX pin. Not present on STM32F405.
 * The TRS MIDI output needs it.
 */
#define GD32_USART_CTL3(uart)   (*(volatile uint32_t *)((uint32_t)(uart) + 0x80U))
#define GD32_USART_CTL3_TINV    (1U << 9)

/* CV outputs: two 4-channel 12-bit DACs on I2C1 and I2C2. */
#define CV_A_I2C                I2C1    /* PB6 SCL, PB7 SDA */
#define CV_B_I2C                I2C2    /* PB10 SCL, PB11 SDA */
#define GATES_LEVEL_PORT        GPIOB   /* gate level select: low = 5 V, high = 10 V */
#define GATES_LEVEL_PIN         GPIO_PIN_9

/* Clock and start/stop jacks. */
#define CLOCK_OUT_PORT          GPIOC
#define CLOCK_OUT_PIN           GPIO_PIN_7
#define START_STOP_OUT_PORT     GPIOC
#define START_STOP_OUT_PIN      GPIO_PIN_6
#define CLOCK_IN_PORT           GPIOC
#define CLOCK_IN_PIN            GPIO_PIN_8
#define START_STOP_IN_PORT      GPIOA   /* unverified */
#define START_STOP_IN_PIN       GPIO_PIN_0

/* USB OTG FS. VBUS is not connected to the USB core. */
#define USB_PORT                GPIOA
#define USB_DM_PIN              GPIO_PIN_11
#define USB_DP_PIN              GPIO_PIN_12
#define USB_MUX_PORT            GPIOD   /* high = USB device, set by the SDK (unverified what low selects) */
#define USB_MUX_PIN             GPIO_PIN_2

/* Bluetooth chip (nRF52832) on USART3. Held in reset by the SDK until used. */
#define BLE_UART                USART3
#define BLE_TX_PORT             GPIOC
#define BLE_TX_PIN              GPIO_PIN_10
#define BLE_RX_PORT             GPIOC
#define BLE_RX_PIN              GPIO_PIN_11
#define BLE_RESET_PORT          GPIOB
#define BLE_RESET_PIN           GPIO_PIN_4
#define BLE_BOOT_PORT           GPIOC
#define BLE_BOOT_PIN            GPIO_PIN_9

/* Power and battery. */
#define PWR_OFF_PORT            GPIOC   /* high = power off */
#define PWR_OFF_PIN             GPIO_PIN_0
#define PWR_BTN_PORT            GPIOC   /* power button, high = pressed */
#define PWR_BTN_PIN             GPIO_PIN_5
#define PWR_10V_EN_PORT         GPIOB   /* 10 V DC-DC enable, high = on */
#define PWR_10V_EN_PIN          GPIO_PIN_12
#define PWR_EXT_OK_PORT         GPIOC   /* charger: low = valid external supply */
#define PWR_EXT_OK_PIN          GPIO_PIN_1
#define PWR_CHARGE_STAT_PORT    GPIOB   /* charger status, low = USB power present */
#define PWR_CHARGE_STAT_PIN     GPIO_PIN_14
#define PWR_BOOST_PORT          GPIOB   /* charger 5 V boost for USB host, high = on. Never on as a USB device. */
#define PWR_BOOST_PIN           GPIO_PIN_15
#define BATTERY_ADC_PORT        GPIOB   /* ADC2 channel 9 */
#define BATTERY_ADC_PIN         GPIO_PIN_1

/* Bootloader handshake. */
#define APP_FLASH_BASE          0x08004000UL
#define BOOTLOADER_MAGIC        0xDEADBEEFUL

#endif
