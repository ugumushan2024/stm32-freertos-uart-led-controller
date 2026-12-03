#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* --- UART ve Güvenli Mod Ayarları --- */
#define APP_UART_TIMEOUT_MS          500U   /* 500 ms geçerli paket gelmezse güvenli moda geç */
#define APP_UART_RX_QUEUE_SIZE       64U    /* ISR'dan Task'a aktarım kuyruğu (byte) */

/* --- PWM ve Kontrol Ayarları --- */
#define APP_PWM_MAX_ARR              999U   /* TIM3 ARR değeri (0 - 999 çözünürlük) */
#define APP_CMD_MAX_VALUE            255U   /* PC'den gelecek maksimum hız/parlaklık değeri */

/* --- FreeRTOS Task ve Watchdog Ayarları --- */
#define APP_PWM_TASK_PERIOD_MS       20U    /* 20 ms periyot = 50 Hz PWM ve Watchdog kontrolü */
#define APP_UART_RX_QUEUE_TIMEOUT_MS 100U   /* UART task'ın kuyrukta max bekleme süresi */
#define APP_UART_TASK_LIVENESS_MS    500U   /* UART task'ın canlı sayılacağı max sessizlik */

#endif /* APP_CONFIG_H */
