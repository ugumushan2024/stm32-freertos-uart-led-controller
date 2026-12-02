#include "app_tasks.h"
#include "app_config.h"
#include "led_pwm.h"
#include "cmsis_os.h"
#include "stm32f4xx_hal.h"

extern TIM_HandleTypeDef htim3;
extern IWDG_HandleTypeDef hiwdg;

static osThreadId_t s_pwmControlTaskHandle;
static const osThreadAttr_t s_pwmControlTaskAttr = {
    .name = "PwmControlTask",
    .stack_size = 256 * 4,
    .priority = (osPriority_t)osPriorityNormal,
};

static void StartPwmControlTask(void *argument)
{
    (void)argument;

    LedPwm_Init(&htim3);

    uint16_t duty = 0U;
    int16_t step = 5;
    uint32_t tick = osKernelGetTickCount();

    for (;;)
    {
        /* 4 kanali faz farkli test ederek her pinin ayri calistigini dogrula */
        uint16_t fl = duty;
        uint16_t fr = (uint16_t)(APP_CMD_MAX_VALUE - duty);
        uint16_t rl = duty / 2U;
        uint16_t rr = (uint16_t)((APP_CMD_MAX_VALUE - duty) / 2U);

        LedPwm_SetAll(fl, fr, rl, rr);

        /* Watchdog'u (~2s) her 20 ms'de bir besle */
        HAL_IWDG_Refresh(&hiwdg);

        if ((int16_t)duty + step >= (int16_t)APP_CMD_MAX_VALUE)
        {
            duty = APP_CMD_MAX_VALUE;
            step = -5;
        }
        else if ((int16_t)duty + step <= 0)
        {
            duty = 0U;
            step = 5;
        }
        else
        {
            duty = (uint16_t)((int16_t)duty + step);
        }

        tick += APP_PWM_TASK_PERIOD_MS;
        osDelayUntil(tick);
    }
}

void App_RtosInit(void)
{
    s_pwmControlTaskHandle = osThreadNew(StartPwmControlTask, NULL, &s_pwmControlTaskAttr);
}
