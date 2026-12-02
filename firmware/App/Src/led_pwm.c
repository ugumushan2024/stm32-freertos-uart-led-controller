#include "led_pwm.h"
#include "app_config.h"
#include <stddef.h>

static TIM_HandleTypeDef *s_htim = NULL;

static uint32_t scale_cmd_to_ccr(uint16_t cmd)
{
    if (cmd > APP_CMD_MAX_VALUE)
    {
        cmd = APP_CMD_MAX_VALUE;
    }

    return ((uint32_t)cmd * APP_PWM_MAX_ARR) / APP_CMD_MAX_VALUE;
}

void LedPwm_Init(TIM_HandleTypeDef *htim)
{
    if (htim == NULL)
    {
        return;
    }

    s_htim = htim;
    LedPwm_SafeStop();

    HAL_TIM_PWM_Start(s_htim, TIM_CHANNEL_1);
    HAL_TIM_PWM_Start(s_htim, TIM_CHANNEL_2);
    HAL_TIM_PWM_Start(s_htim, TIM_CHANNEL_3);
    HAL_TIM_PWM_Start(s_htim, TIM_CHANNEL_4);
}

void LedPwm_SetAll(uint16_t fl, uint16_t fr, uint16_t rl, uint16_t rr)
{
    if (s_htim == NULL)
    {
        return;
    }

    __HAL_TIM_SET_COMPARE(s_htim, TIM_CHANNEL_1, scale_cmd_to_ccr(fl));
    __HAL_TIM_SET_COMPARE(s_htim, TIM_CHANNEL_2, scale_cmd_to_ccr(fr));
    __HAL_TIM_SET_COMPARE(s_htim, TIM_CHANNEL_3, scale_cmd_to_ccr(rl));
    __HAL_TIM_SET_COMPARE(s_htim, TIM_CHANNEL_4, scale_cmd_to_ccr(rr));
}

void LedPwm_SafeStop(void)
{
    if (s_htim == NULL)
    {
        return;
    }

    __HAL_TIM_SET_COMPARE(s_htim, TIM_CHANNEL_1, 0U);
    __HAL_TIM_SET_COMPARE(s_htim, TIM_CHANNEL_2, 0U);
    __HAL_TIM_SET_COMPARE(s_htim, TIM_CHANNEL_3, 0U);
    __HAL_TIM_SET_COMPARE(s_htim, TIM_CHANNEL_4, 0U);
}
