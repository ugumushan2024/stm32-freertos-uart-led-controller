#include "app_tasks.h"
#include "app_config.h"
#include "led_pwm.h"
#include "protocol.h"
#include "cmsis_os.h"
#include "stm32f4xx_hal.h"

extern TIM_HandleTypeDef htim3;
extern IWDG_HandleTypeDef hiwdg;
extern UART_HandleTypeDef huart2;

/* --- PWM Control Task --- */
static osThreadId_t s_pwmControlTaskHandle;
static const osThreadAttr_t s_pwmControlTaskAttr = {
    .name = "PwmControlTask",
    .stack_size = 256U * 4U,
    .priority = (osPriority_t)osPriorityNormal,
};

/* --- UART RX Task & Queue --- */
static osThreadId_t s_uartRxTaskHandle;
static const osThreadAttr_t s_uartRxTaskAttr = {
    .name = "UartRxTask",
    .stack_size = 256U * 4U,
    .priority = (osPriority_t)osPriorityAboveNormal,
};

static osMessageQueueId_t s_uartRxQueueHandle;
static uint8_t s_uartRxByte = 0U;

/* Asama 3 dogrulama sayaclari (Live Expressions ile izlenebilir) */
static volatile uint32_t s_rxFrameCount = 0U;
static volatile uint32_t s_rxQueueDropCount = 0U;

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

static void StartUartRxTask(void *argument)
{
    (void)argument;

    ProtocolParser_t parser;
    LedCmdPacket_t rxPacket;
    uint8_t rxByte = 0U;

    Protocol_Init(&parser);

    for (;;)
    {
        /* Kuyrukta veri yoksa bloklan ve CPU'yu mesgul etme */
        if (osMessageQueueGet(s_uartRxQueueHandle, &rxByte, NULL, osWaitForever) == osOK)
        {
            if (Protocol_FeedByte(&parser, rxByte, &rxPacket))
            {
                s_rxFrameCount++;
                /* ASAMA 4'TE BURAYA EKLENECEK:
                 * 1. Donanimsal CRC-32 dogrulamasi (hcrc)
                 * 2. osMutexAcquire -> Paylasilan LED hedeflerini ve son tick'i guncelle
                 */
            }
        }
    }
}

void App_RtosInit(void)
{
    /* 1. UART RX byte kuyrugunu olustur */
    s_uartRxQueueHandle = osMessageQueueNew(APP_UART_RX_QUEUE_SIZE, sizeof(uint8_t), NULL);

    /* 2. Gorevleri olustur */
    s_pwmControlTaskHandle = osThreadNew(StartPwmControlTask, NULL, &s_pwmControlTaskAttr);
    s_uartRxTaskHandle     = osThreadNew(StartUartRxTask, NULL, &s_uartRxTaskAttr);

    /* 3. Kesmeli 1-byte UART alimini baslat */
    (void)HAL_UART_Receive_IT(&huart2, &s_uartRxByte, 1U);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2)
    {
        uint8_t received = s_uartRxByte;

        /* ISR icinde timeout KESINLIKLE 0U olmali */
        if (s_uartRxQueueHandle != NULL)
        {
            if (osMessageQueuePut(s_uartRxQueueHandle, &received, 0U, 0U) != osOK)
            {
                s_rxQueueDropCount++;
            }
        }

        /* Bir sonraki byte icin kesmeyi hemen yeniden kur */
        (void)HAL_UART_Receive_IT(&huart2, &s_uartRxByte, 1U);
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2)
    {
        /* Overrun, Framing, Noise veya Parity bayraklarini temizle */
        __HAL_UART_CLEAR_OREFLAG(huart);
        __HAL_UART_CLEAR_FEFLAG(huart);
        __HAL_UART_CLEAR_NEFLAG(huart);
        __HAL_UART_CLEAR_PEFLAG(huart);

        /* Hata sonrasi duran kesmeli alimi yeniden baslat */
        (void)HAL_UART_Receive_IT(&huart2, &s_uartRxByte, 1U);
    }
}
