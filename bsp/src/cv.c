/*
 * CV outputs: two MCP4728 4-channel 12-bit DACs, one on I2C1 (CV 1-4), one
 * on I2C2 (CV 5-8). Gates: a shift register on the front panel bus (panel.c).
 *
 * The factory calibration is at 0x1000 in the external flash: per channel
 * the DAC codes for -3 V, -2 V, ... +5 V (9 x 16 bits), 8 channels, then a
 * CRC32 from the chip's CRC unit over those 144 bytes as 32-bit words.
 * Codes fall as the voltage rises; between two volts it's linear.
 */
#include "cv.h"

#include <string.h>

#include "board.h"
#include "storage.h"
#include "system.h"

#define DACS                2
#define CHANNELS_PER_DAC    4
#define POINTS              9       /* -3 V to +5 V */
#define ZERO_V_POINT        3
#define CALIBRATION_ADDR    0x1000u
#define CALIBRATION_BYTES   (CV_COUNT * POINTS * 2)
#define I2C_PRIORITY        8

void panel_start(void);             /* panel.c */
void panel_gates(uint8_t bits);

static I2C_HandleTypeDef i2c[DACS];
static uint8_t address[DACS];       /* 8-bit form, as HAL wants it */

static uint16_t table[CV_COUNT][POINTS];
static bool calibrated;

/* Per DAC: the codes to send, whether they changed, whether a transfer is running. */
static uint16_t code[CV_COUNT];
static volatile bool dirty[DACS];
static volatile bool busy[DACS];
static uint8_t frame[DACS][2 * CHANNELS_PER_DAC];

static uint8_t gates;

/* ---- Calibration ---- */

static uint32_t crc32_words(const uint32_t *words, size_t count)
{
    __HAL_RCC_CRC_CLK_ENABLE();
    CRC->CR = CRC_CR_RESET;
    for (size_t i = 0; i < count; i++) {
        CRC->DR = words[i];
    }
    return CRC->DR;
}

static void load_calibration(void)
{
    /* Nominal: 4095 at -3 V down to 0 at +5 V, what the official firmware assumes without one. */
    for (int ch = 0; ch < CV_COUNT; ch++) {
        for (int i = 0; i < POINTS; i++) {
            table[ch][i] = (uint16_t)(4095 - 4095 * i / (POINTS - 1));
        }
    }
    calibrated = false;

    uint32_t data[(CALIBRATION_BYTES + 3) / 4 + 1];
    if (!storage_init()) {
        return;
    }
    storage_read(CALIBRATION_ADDR, data, sizeof(data));
    size_t words = (CALIBRATION_BYTES + 3) / 4;
    if (crc32_words(data, words) != data[words]) {
        return;
    }
    uint16_t read[CV_COUNT][POINTS];
    memcpy(read, data, sizeof(read));

    /* A valid table that is still the nominal one means the unit was never calibrated. */
    int nominal = 0;
    for (int ch = 0; ch < CV_COUNT; ch++) {
        nominal += read[ch][1] == 3584;
    }
    if (nominal > CV_COUNT / 2) {
        return;
    }
    memcpy(table, read, sizeof(table));
    calibrated = true;
}

bool cv_calibrated(void)
{
    return calibrated;
}

/* ---- DAC transfers ---- */

static void start(int dac)
{
    if (busy[dac] || !dirty[dac]) {
        return;
    }
    dirty[dac] = false;
    busy[dac] = true;
    for (int i = 0; i < CHANNELS_PER_DAC; i++) {
        uint16_t c = code[dac * CHANNELS_PER_DAC + i];
        frame[dac][2 * i] = (uint8_t)(c >> 8 & 0x0F);    /* fast write: power on, upper 4 bits */
        frame[dac][2 * i + 1] = (uint8_t)c;
    }
    if (HAL_I2C_Master_Transmit_IT(&i2c[dac], address[dac], frame[dac], sizeof(frame[dac])) != HAL_OK) {
        busy[dac] = false;
        dirty[dac] = true;
    }
}

static void kick(int dac)
{
    IRQn_Type ev = dac == 0 ? I2C1_EV_IRQn : I2C2_EV_IRQn;
    IRQn_Type er = dac == 0 ? I2C1_ER_IRQn : I2C2_ER_IRQn;
    NVIC_DisableIRQ(ev);
    NVIC_DisableIRQ(er);
    start(dac);
    NVIC_EnableIRQ(ev);
    NVIC_EnableIRQ(er);
}

void HAL_I2C_MasterTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
    int dac = hi2c == &i2c[0] ? 0 : 1;
    busy[dac] = false;
    start(dac);     /* anything that changed meanwhile */
}

void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
    int dac = hi2c == &i2c[0] ? 0 : 1;
    busy[dac] = false;
    dirty[dac] = true;  /* try again with the next change */
}

void I2C1_EV_IRQHandler(void) { HAL_I2C_EV_IRQHandler(&i2c[0]); }
void I2C1_ER_IRQHandler(void) { HAL_I2C_ER_IRQHandler(&i2c[0]); }
void I2C2_EV_IRQHandler(void) { HAL_I2C_EV_IRQHandler(&i2c[1]); }
void I2C2_ER_IRQHandler(void) { HAL_I2C_ER_IRQHandler(&i2c[1]); }

void cv_set_raw(int channel, uint16_t value)
{
    if (channel < 0 || channel >= CV_COUNT) {
        return;
    }
    if (value > 4095) {
        value = 4095;
    }
    int dac = channel / CHANNELS_PER_DAC;
    if (address[dac] == 0) {
        return;     /* that DAC didn't answer in cv_init() */
    }
    code[channel] = value;
    dirty[dac] = true;
    kick(dac);
}

void cv_set_mv(int channel, int32_t mv)
{
    if (channel < 0 || channel >= CV_COUNT) {
        return;
    }
    if (mv < CV_MIN_MV) {
        mv = CV_MIN_MV;
    }
    if (mv > CV_MAX_MV) {
        mv = CV_MAX_MV;
    }
    int32_t from_min = mv - CV_MIN_MV;
    int point = from_min / 1000;
    if (point >= POINTS - 1) {
        point = POINTS - 2;
    }
    int32_t frac = from_min - point * 1000;
    int32_t a = table[channel][point];
    int32_t b = table[channel][point + 1];
    cv_set_raw(channel, (uint16_t)(a + (b - a) * frac / 1000));
}

/* ---- Gates ---- */

void gates_set(uint8_t mask)
{
    gates = mask;
    panel_gates(mask);
}

void gate_set(int gate, bool high)
{
    if (gate < 0 || gate >= GATE_COUNT) {
        return;
    }
    uint8_t bit = (uint8_t)(1 << gate);
    gates_set(high ? gates | bit : gates & (uint8_t)~bit);
}

void gates_10v(bool on)
{
    HAL_GPIO_WritePin(GATES_LEVEL_PORT, GATES_LEVEL_PIN, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/* ---- Setup ---- */

static bool bus_init(int dac, I2C_TypeDef *instance, GPIO_TypeDef *port, uint32_t pins, IRQn_Type ev, IRQn_Type er)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = pins;
    gpio.Mode = GPIO_MODE_AF_OD;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF4_I2C1;     /* the same AF number for I2C2 */
    HAL_GPIO_Init(port, &gpio);

    I2C_HandleTypeDef *h = &i2c[dac];
    h->Instance = instance;
    h->Init.ClockSpeed = 400000;
    h->Init.DutyCycle = I2C_DUTYCYCLE_2;
    h->Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
    h->Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    h->Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    h->Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    HAL_I2C_Init(h);

    /* The DAC's address can be changed in its EEPROM, so look for it. */
    address[dac] = 0;
    for (uint16_t a = 0x08; a < 0x78; a++) {
        if (HAL_I2C_IsDeviceReady(h, (uint16_t)(a << 1), 1, 2) == HAL_OK) {
            address[dac] = (uint8_t)(a << 1);
            break;
        }
    }
    if (address[dac] == 0) {
        return false;
    }

    /* All channels: reference VDD, gain x1. */
    uint8_t cmd = 0x80;
    HAL_I2C_Master_Transmit(h, address[dac], &cmd, 1, 10);
    cmd = 0xC0;
    HAL_I2C_Master_Transmit(h, address[dac], &cmd, 1, 10);

    HAL_NVIC_SetPriority(ev, I2C_PRIORITY, 0);
    HAL_NVIC_SetPriority(er, I2C_PRIORITY, 0);
    HAL_NVIC_EnableIRQ(ev);
    HAL_NVIC_EnableIRQ(er);
    return true;
}

bool cv_init(void)
{
    panel_start();
    gates_set(0);
    gates_10v(false);
    load_calibration();

    __HAL_RCC_I2C1_CLK_ENABLE();
    __HAL_RCC_I2C2_CLK_ENABLE();
    bool ok = bus_init(0, I2C1, GPIOB, GPIO_PIN_6 | GPIO_PIN_7, I2C1_EV_IRQn, I2C1_ER_IRQn);
    ok &= bus_init(1, I2C2, GPIOB, GPIO_PIN_10 | GPIO_PIN_11, I2C2_EV_IRQn, I2C2_ER_IRQn);

    for (int ch = 0; ch < CV_COUNT; ch++) {
        code[ch] = table[ch][ZERO_V_POINT];
    }
    for (int dac = 0; dac < DACS; dac++) {
        if (address[dac] != 0) {
            dirty[dac] = true;
            kick(dac);
        }
    }
    return ok;
}
