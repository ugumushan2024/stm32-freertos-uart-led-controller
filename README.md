# STM32 FreeRTOS UART LED Controller

![MCU](https://img.shields.io/badge/MCU-STM32F401RE-blue)
![RTOS](https://img.shields.io/badge/RTOS-FreeRTOS%20CMSIS__V2-green)
![Language](https://img.shields.io/badge/Language-C%20%7C%20Python-orange)
![Protocol](https://img.shields.io/badge/Protocol-16B%20Binary%20UART%20%2B%20HW%20CRC32-red)

Real-time 4-channel PWM controller on **STM32 NUCLEO-F401RE (84 MHz)** using **STM32 HAL + FreeRTOS CMSIS_V2**. Modeled after a 4-wheel rover drive topology (`FL`, `FR`, `RL`, `RR`), the firmware receives 16-byte binary frames over interrupt-driven UART from a Python host, validates integrity with the **hardware CRC-32 peripheral**, prevents data races with priority-inheriting mutexes, and enforces a **dual-layer fail-safe** (500 ms software UART timeout + ~2 s hardware IWDG with lock-free task liveness monitoring).

---

## Hardware Setup

![Hardware Setup](docs/images/hardware_setup.jpg)

| Peripheral | Configuration | Role |
| :--- | :--- | :--- |
| **MCU** | STM32F401RE @ 84 MHz | Cortex-M4 main controller |
| **TIM3** | 4-Ch PWM, `1 kHz`, `ARR = 999` | Drives 4 LEDs (`FL`, `FR`, `RL`, `RR`) |
| **USART2** | `115200 bps`, `8-N-1`, 1-byte RX IT | Binary command link via ST-LINK VCP |
| **CRC** | HW CRC-32/MPEG-2 (`0x04C11DB7`) | Frame integrity verification |
| **IWDG** | ~2 s timeout | Hardware deadlock/hang recovery |
| **TIM11** | 1 kHz | Dedicated HAL timebase (FreeRTOS uses SysTick) |

---

## System Architecture

```mermaid
flowchart LR
    PC["PC Host (Python WASD)<br/>20 Hz Heartbeat + CRC-32"] -->|16B Binary UART| ISR["USART2 RX ISR<br/>HAL_UART_RxCpltCallback"]
    ISR -->|osMessageQueuePut<br/>timeout=0| Q[("osMessageQueue<br/>64 Bytes")]
    Q -->|osMessageQueueGet<br/>timeout=100ms| RX["StartUartRxTask<br/>(AboveNormal)<br/>SOF Parser + HW CRC-32"]
    RX -->|osMutexPrioInherit| STATE[("LedSharedState_t<br/>FL, FR, RL, RR, Tick")]
    RX -.->|Lock-Free SWSR<br/>volatile uint32_t| ALIVE["s_uartTaskLastAliveTick"]
    STATE -->|osMutexPrioInherit| PWM["StartPwmControlTask<br/>(Normal, 20ms / 50Hz)<br/>500ms Timeout Check"]
    ALIVE -.->|Liveness < 500ms| PWM
    PWM -->|Valid| TIM3["TIM3 4-Ch PWM<br/>LedPwm_SetAll()"]
    PWM -->|Timeout| SAFE["Safe Stop<br/>LedPwm_SafeStop()"]
    PWM -->|Task Alive| IWDG["HAL_IWDG_Refresh()<br/>(~2s HW Reset)"]
```

---

## Key Engineering Decisions

* **CubeMX Isolation & Pure CMSIS_V2:** All application logic lives under `firmware/App/Inc` and `firmware/App/Src`, keeping `Core/Src/main.c` clean for safe CubeMX regeneration. Strictly uses CMSIS_V2 APIs (`osThreadNew`, `osDelayUntil`, `osMutexAcquire/Release`, `osMessageQueue`, `osKernelGetTickCount`) with zero polling UART or `HAL_Delay()` inside tasks.
* **Data Race & Priority Inversion Protection:** `LedSharedState_t` is guarded by a mutex configured with `osMutexPrioInherit`. Critical sections only copy local state; hardware PWM register updates execute outside the lock.
* **Hardware CRC-32/MPEG-2 Alignment:** The first 12 bytes of the `__attribute__((packed))` packet are copied via `memcpy` into a 4-byte-aligned `uint32_t[3]` buffer and verified with `HAL_CRC_Calculate()` (Poly `0x04C11DB7`, Init `0xFFFFFFFF`, no reflection, no final XOR).
* **Dual-Layer Fail-Safe:**
  * **500 ms Software UART Timeout:** Communication loss does **not** reset the MCU. `StartPwmControlTask` checks `(now - lastValidTick) >= 500U` (unsigned wrap-around safe), clears `hasValidPacket` to prevent 49.7-day tick-rollover false triggers, and calls `LedPwm_SafeStop()`.
  * **~2 s Hardware IWDG + Lock-Free Liveness:** `StartUartRxTask` wakes at least every 100 ms to update a single-writer/single-reader `volatile uint32_t` timestamp. `StartPwmControlTask` refreshes `IWDG` only if `StartUartRxTask` reported alive within 500 ms—detecting deadlocks in either task without mutex dependency.

---

## 16-Byte Binary Packet Protocol

Little-endian, `__attribute__((packed))` (`LedCmdPacket_t`):

| Offset | Size | Field | Type | Description |
| :--- | :--- | :--- | :--- | :--- |
| `0` | 1 B | `sof1` | `uint8_t` | Start of Frame 1 (`0xAA`) |
| `1` | 1 B | `sof2` | `uint8_t` | Start of Frame 2 (`0x55`) |
| `2` | 2 B | `seq` | `uint16_t` | Rolling sequence counter |
| `4` | 2 B | `fl` | `uint16_t` | Front-Left target (`0–255`) |
| `6` | 2 B | `fr` | `uint16_t` | Front-Right target (`0–255`) |
| `8` | 2 B | `rl` | `uint16_t` | Rear-Left target (`0–255`) |
| `10` | 2 B | `rr` | `uint16_t` | Rear-Right target (`0–255`) |
| `12` | 4 B | `crc32` | `uint32_t` | STM32F4 HW CRC-32 over bytes `0..11` |

---

## Repository Structure

```text
stm32-freertos-uart-led-controller/
├── firmware/
│   ├── App/
│   │   ├── Inc/          # app_config.h, app_tasks.h, led_pwm.h, protocol.h
│   │   └── Src/          # app_tasks.c, led_pwm.c, protocol.c
│   ├── Core/             # CubeMX HAL & FreeRTOS startup
│   └── firmware.ioc      # STM32CubeMX configuration
├── pc_controller/
│   ├── controller.py     # Cross-platform WASD host (20 Hz heartbeat, CRC-32)
│   └── requirements.txt  # pyserial
└── docs/
    └── images/
        └── hardware_setup.jpg
```

---

## Build & Run

### 1. Firmware (STM32CubeIDE)
1. Import `firmware/` into **STM32CubeIDE**, build (`Ctrl+B`), and flash to **NUCLEO-F401RE**.
2. *(Optional)* Inspect runtime health in **Live Expressions**: `s_rxFrameCount`, `s_crcValidCount`, `s_crcErrorCount`, `s_rxQueueDropCount`, `s_uartTimeoutCount`.

### 2. PC Controller (Python)
```bash
pip install -r pc_controller/requirements.txt

# Windows (check Device Manager for ST-LINK COM port)
python pc_controller/controller.py --port COM3

# Linux
python3 pc_controller/controller.py --port /dev/ttyACM0
```

### Controls & Fault Injection
| Key | Action | Target `(FL, FR, RL, RR)` |
| :--- | :--- | :--- |
| `W` | Forward (High) | `(255, 255, 255, 255)` |
| `S` | Slow / Reverse | `(80, 80, 80, 80)` |
| `A` | Turn Left | `(60, 255, 60, 255)` |
| `D` | Turn Right | `(255, 60, 255, 60)` |
| `Space` | Stop | `(0, 0, 0, 0)` |
| `E` | **CRC Fault Test** | Injects 1 corrupted CRC packet (`s_crcErrorCount++`) |
| `Q` | **Timeout Test** | Exits script; MCU enters `SafeStop` after 500 ms (`s_uartTimeoutCount++`) |