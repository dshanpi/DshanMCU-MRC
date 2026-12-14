#pragma once
#include <stdint.h>
extern uint32_t SystemCoreClock;
void board_panic(uint32_t line);
#define configCPU_CLOCK_HZ                  SystemCoreClock
#define configTICK_RATE_HZ                  1000U
#define configTICK_TYPE_WIDTH_IN_BITS       TICK_TYPE_WIDTH_32_BITS
#define configUSE_PREEMPTION                1
#define configUSE_TICK_HOOK                 1
#define configUSE_IDLE_HOOK                 0
#define configMAX_PRIORITIES                5
#define configMINIMAL_STACK_SIZE            160U
#define configTOTAL_HEAP_SIZE               (64U * 1024U)
#define configMAX_TASK_NAME_LEN             16
#define configUSE_TIMERS                    0
#define configUSE_MUTEXES                   1
#define configMAX_SYSCALL_INTERRUPT_PRIORITY 0x80U
#define configENABLE_FPU                    0
#define configENABLE_MPU                    0
#define configENABLE_MVE                    0
#define configENABLE_TRUSTZONE              0
#define configRUN_FREERTOS_SECURE_ONLY      1
#define configENABLE_PAC                    0
#define configENABLE_BTI                    0
#define configCHECK_FOR_STACK_OVERFLOW      2
#define configASSERT(x) do { if (!(x)) board_panic(__LINE__); } while (0)
#define INCLUDE_vTaskDelay                  1
