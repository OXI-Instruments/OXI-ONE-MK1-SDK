#include "system.h"

#include <stdbool.h>

#include "board.h"

/* power.c */
void power_monitor_start(void);
void power_tick(void);

/* The power button switches off after this long held down, like the official firmware. */
#define PWR_BTN_HOLD_MS     400

static volatile uint32_t boot_flag __attribute__((section(".boot_flag")));

static void clock_init(void)
{
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

    RCC_OscInitTypeDef osc = {0};
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState = RCC_HSE_ON;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM = 4;
    osc.PLL.PLLN = 168;
    osc.PLL.PLLP = RCC_PLLP_DIV2;
    osc.PLL.PLLQ = 7;
    HAL_RCC_OscConfig(&osc);

    /*
     * 168 MHz, APB2 84 MHz, APB1 42 MHz (its timers 84 MHz), as in the
     * official firmware. Zero flash wait states rely on the GD32's fast
     * first 512 KB of flash.
     */
    RCC_ClkInitTypeDef clk = {0};
    clk.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV4;
    clk.APB2CLKDivider = RCC_HCLK_DIV2;
    HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_0);
}

static void output(GPIO_TypeDef *port, uint32_t pins, GPIO_PinState level)
{
    HAL_GPIO_WritePin(port, pins, level);
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = pins;
    gpio.Mode = GPIO_MODE_OUTPUT_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(port, &gpio);
}

static void input(GPIO_TypeDef *port, uint32_t pins, uint32_t pull)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = pins;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = pull;
    HAL_GPIO_Init(port, &gpio);
}

/* Every pin with a job at power-on gets a safe level, before anything else runs. */
static void pins_init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_GPIOH_CLK_ENABLE();

    output(PWR_OFF_PORT, PWR_OFF_PIN, GPIO_PIN_RESET);          /* stay on */
    output(PWR_BOOST_PORT, PWR_BOOST_PIN, GPIO_PIN_RESET);      /* no 5 V into the USB port */
    output(BLE_RESET_PORT, BLE_RESET_PIN, GPIO_PIN_RESET);      /* Bluetooth chip held in reset */
    output(BLE_BOOT_PORT, BLE_BOOT_PIN, GPIO_PIN_RESET);
    output(STORAGE_CS_PORT, STORAGE_CS_PIN, GPIO_PIN_SET);      /* flash deselected */
    output(OLED_CS_PORT, OLED_CS_PIN | OLED_DC_PIN | OLED_RES_PIN, GPIO_PIN_RESET);
    output(GPIOA, PANEL_LATCH_PIN | PANEL_RCLK_PIN | GATES_LATCH_PIN | BUTTON_LEDS_CS_PIN, GPIO_PIN_RESET);
    output(GATES_LEVEL_PORT, GATES_LEVEL_PIN, GPIO_PIN_RESET);
    output(GPIOC, CLOCK_OUT_PIN | START_STOP_OUT_PIN, GPIO_PIN_RESET);
    output(USB_MUX_PORT, USB_MUX_PIN, GPIO_PIN_SET);           /* USB to the device core */
    output(PWR_10V_EN_PORT, PWR_10V_EN_PIN, GPIO_PIN_SET);      /* 10 V supply on, as in the official firmware */

    input(PWR_BTN_PORT, PWR_BTN_PIN, GPIO_NOPULL);
    input(MUTE_BTN_PORT, MUTE_BTN_PIN, GPIO_PULLDOWN);
    input(PWR_EXT_OK_PORT, PWR_EXT_OK_PIN, GPIO_PULLUP);
    input(PWR_CHARGE_STAT_PORT, PWR_CHARGE_STAT_PIN, GPIO_PULLUP);
}

void system_init(void)
{
    /*
     * The bootloader jumps here with interrupts masked and possibly some still
     * enabled or pending, and the vector table may still point at its own.
     */
    SCB->VTOR = APP_FLASH_BASE;
    for (uint32_t i = 0; i < 8; i++) {
        NVIC->ICER[i] = 0xFFFFFFFF;
        NVIC->ICPR[i] = 0xFFFFFFFF;
    }
    boot_flag = 0;

    HAL_Init();
    clock_init();
    pins_init();

    /* TIM5, a 32-bit timer, counts microseconds for system_micros(). APB1 timers run at 84 MHz. */
    __HAL_RCC_TIM5_CLK_ENABLE();
    TIM5->PSC = HAL_RCC_GetPCLK1Freq() * 2 / 1000000 - 1;
    TIM5->ARR = 0xFFFFFFFF;
    TIM5->EGR = TIM_EGR_UG;
    TIM5->CR1 = TIM_CR1_CEN;

    __enable_irq();
    power_monitor_start();
}

uint32_t system_micros(void)
{
    return TIM5->CNT;
}

uint32_t system_millis(void)
{
    return HAL_GetTick();
}

void system_delay_ms(uint32_t ms)
{
    HAL_Delay(ms);
}

void system_enter_bootloader(void)
{
    __disable_irq();
    boot_flag = BOOTLOADER_MAGIC;
    NVIC_SystemReset();
}

void system_power_off(void)
{
    __disable_irq();
    HAL_GPIO_WritePin(PWR_10V_EN_PORT, PWR_10V_EN_PIN, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(PWR_OFF_PORT, PWR_OFF_PIN, GPIO_PIN_SET);
    for (;;) {
    }
}

/*
 * The power button. It is still held when the firmware starts (it switched
 * the OXI ONE on), so it only counts once it has been seen released.
 */
static void power_button_tick(void)
{
    static bool armed;
    static uint32_t held_ms;

    if (HAL_GPIO_ReadPin(PWR_BTN_PORT, PWR_BTN_PIN) != GPIO_PIN_SET) {
        armed = true;
        held_ms = 0;
        return;
    }
    if (armed && ++held_ms >= PWR_BTN_HOLD_MS) {
        system_power_off();
    }
}

void SysTick_Handler(void)
{
    HAL_IncTick();
    power_button_tick();
    power_tick();
}
