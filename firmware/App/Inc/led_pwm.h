#ifndef LED_PWM_H
#define LED_PWM_H

#include <stdint.h>
#include "stm32f4xx_hal.h"

void LedPwm_Init(TIM_HandleTypeDef *htim);
void LedPwm_SetAll(uint16_t fl, uint16_t fr, uint16_t rl, uint16_t rr);
void LedPwm_SafeStop(void);

#endif /* LED_PWM_H */
