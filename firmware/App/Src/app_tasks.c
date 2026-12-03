#include "app_tasks.h"
#include "app_config.h"
#include "led_pwm.h"
#include "protocol.h"
#include "cmsis_os.h"
#include "stm32f4xx_hal.h"

#include <stdbool.h>
#include <string.h>

extern TIM_HandleTypeDef  htim3;
extern IWDG_HandleTypeDef hiwdg;
extern UART_HandleTypeDef huart2;
extern CRC_HandleTypeDef  hcrc;

/* --- Paylasilan LED Durumu (Mutex ile Korunur) --- */
typedef struct
{
    uint16_t fl;
    uint16_t fr;
    uint16_t rl;
    uint16_t rr;
    uint32_t lastValidTick;
    bool     hasValidPacket;
} LedSharedState_t;

static LedSharedState_t s_ledState = {0};

static osMutexId_t s_ledStateMutexHandle = NULL;
static const osMutexAttr_t s_ledStateMutexAttr = {
    .name      = "LedStateMutex",
    .attr_bits = osMutexPrioInherit,
};

/* --- PWM Control Task --- */
static osThreadId_t s_pwmControlTaskHandle;
static const osThreadAttr_t s_pwmControlTaskAttr = {
    .name       = "PwmControlTask",
    .stack_size = 256U * 4U,
    .priority   = (osPriority_t)osPriorityNormal,
};

/* --- UART RX Task & Queue --- */
static osThreadId_t s_uartRxTaskHandle;
static const osThreadAttr_t s_uartRxTaskAttr = {
    .name       = "UartRxTask",
    .stack_size = 256U * 4U,
    .priority   = (osPriority_t)osPriorityAboveNormal,
};

static osMessageQueueId_t s_uartRxQueueHandle;
static uint8_t s_uartRxByte = 0U;

/* Dogrulama ve teshis sayaclari (Live Expressions ile izlenebilir) */
static volatile uint32_t s_rxFrameCount     = 0U;
static volatile uint32_t s_crcValidCount    = 0U;
static volatile uint32_t s_crcErrorCount    = 0U;
static volatile uint32_t s_rxQueueDropCount = 0U;

static void StartPwmControlTask(void *argument)
{
    (void)argument;

    LedPwm_Init(&htim3);

    uint32_t tick = osKernelGetTickCount();

    for (;;)
    {
        uint16_t fl = 0U;
        uint16_t fr = 0U;
        uint16_t rl = 0U;
        uint16_t rr = 0U;

        /* Kritik bolgeyi minimumda tut: kopyala ve kilidi hemen birak */
        if (osMutexAcquire(s_ledStateMutexHandle, osWaitForever) == osOK)
        {
            fl = s_ledState.fl;
            fr = s_ledState.fr;
            rl = s_ledState.rl;
            rr = s_ledState.rr;

            (void)osMutexRelease(s_ledStateMutexHandle);
        }

        /* Donanim guncellemesini mutex disinda yap */
        LedPwm_SetAll(fl, fr, rl, rr);

        /* Watchdog'u (~2s) her 20 ms'de bir besle */
        (void)HAL_IWDG_Refresh(&hiwdg);

        tick += APP_PWM_TASK_PERIOD_MS;
        (void)osDelayUntil(tick);
    }
}

static void StartUartRxTask(void *argument)
{
    (void)argument;

    ProtocolParser_t parser;
    LedCmdPacket_t   rxPacket;
    uint8_t          rxByte = 0U;

    Protocol_Init(&parser);

    for (;;)
    {
        /* Kuyrukta veri yoksa bloklan ve CPU'yu mesgul etme */
        if (osMessageQueueGet(s_uartRxQueueHandle, &rxByte, NULL, osWaitForever) == osOK)
        {
            if (Protocol_FeedByte(&parser, rxByte, &rxPacket))
            {
                s_rxFrameCount++;

                /* 1. Packed struct'tan 4-byte hizali diziye guvenli kopyalama */
                uint32_t crcWords[PROTO_CRC_WORD_LEN];
                memcpy(crcWords, &rxPacket, sizeof(crcWords));

                /* 2. Donanimsal CRC-32 dogrulamasi (Reset + 3 word) */
                uint32_t calcCrc = HAL_CRC_Calculate(&hcrc, crcWords, PROTO_CRC_WORD_LEN);

                if (calcCrc == rxPacket.crc32)
                {
                    s_crcValidCount++;

                    /* 3. Paylasilan LED hedeflerini ve zaman damgasini guncelle */
                    if (osMutexAcquire(s_ledStateMutexHandle, osWaitForever) == osOK)
                    {
                        s_ledState.fl             = rxPacket.fl;
                        s_ledState.fr             = rxPacket.fr;
                        s_ledState.rl             = rxPacket.rl;
                        s_ledState.rr             = rxPacket.rr;
                        s_ledState.lastValidTick  = osKernelGetTickCount();
                        s_ledState.hasValidPacket = true;

                        (void)osMutexRelease(s_ledStateMutexHandle);
                    }
                }
                else
                {
                    /* Bozuk paket: hedefleri ve lastValidTick'i guncelleme */
                    s_crcErrorCount++;
                }
            }
        }
    }
}

void App_RtosInit(void)
{
    /* 1. Paylasilan durumu guvenli sifira cek */
    s_ledState.fl             = 0U;
    s_ledState.fr             = 0U;
    s_ledState.rl             = 0U;
    s_ledState.rr             = 0U;
    s_ledState.lastValidTick  = osKernelGetTickCount();
    s_ledState.hasValidPacket = false;

    /* 2. Mutex ve UART RX kuyrugunu task'lardan ONCE olustur */
    s_ledStateMutexHandle = osMutexNew(&s_ledStateMutexAttr);
    s_uartRxQueueHandle   = osMessageQueueNew(APP_UART_RX_QUEUE_SIZE, sizeof(uint8_t), NULL);

    /* 3. Gorevleri olustur */
    s_pwmControlTaskHandle = osThreadNew(StartPwmControlTask, NULL, &s_pwmControlTaskAttr);
    s_uartRxTaskHandle     = osThreadNew(StartUartRxTask, NULL, &s_uartRxTaskAttr);

    /* 4. Kesmeli 1-byte UART alimini baslat */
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
