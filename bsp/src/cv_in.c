/* The CV input (cv.h): ADC1 channel 0 on PA0, converting continuously. */
#include "board.h"
#include "cv.h"

void cv_in_init(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = START_STOP_IN_PIN;
    gpio.Mode = GPIO_MODE_ANALOG;
    gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(START_STOP_IN_PORT, &gpio);

    __HAL_RCC_ADC1_CLK_ENABLE();
    ADC->CCR = (ADC->CCR & ~ADC_CCR_ADCPRE) | ADC_CCR_ADCPRE_0;    /* APB2 / 4 = 21 MHz */
    ADC1->CR1 = 0;                                                  /* 12 bits */
    ADC1->SMPR2 = (ADC1->SMPR2 & ~ADC_SMPR2_SMP0) | (2u << ADC_SMPR2_SMP0_Pos);    /* 28 cycles */
    ADC1->SQR1 = 0;                                                 /* one conversion */
    ADC1->SQR3 = 0;                                                 /* channel 0 */
    ADC1->CR2 = ADC_CR2_ADON | ADC_CR2_CONT;
    for (volatile int i = 0; i < 100; i++) {
    }
    ADC1->CR2 |= ADC_CR2_SWSTART;
}

int cv_in_read(void)
{
    return (int)(ADC1->DR & 0x0FFF) - 2048;
}
