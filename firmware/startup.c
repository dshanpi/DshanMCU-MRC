#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>

extern uint32_t _stack_top, _sdata, _edata, _sidata, _sbss, _ebss;
extern void SVC_Handler(void), PendSV_Handler(void), SysTick_Handler(void);
void Reset_Handler(void);
void usb_task(void *arg);
volatile board_status_t board_status;
uint32_t SystemCoreClock;

void board_panic(uint32_t line)
{
    __disable_irq();
    board_status.fault_line = line;
    board_status.cfsr = SCB->CFSR;
    board_status.hfsr = SCB->HFSR;
    for (;;) __NOP();
}
static void unexpected_exception(void) { board_panic(0x10000U | __get_IPSR()); }

__attribute__((used, section(".vectors"), aligned(512)))
const uintptr_t vectors[112] = {
    [0] = (uintptr_t)&_stack_top, [1] = (uintptr_t)Reset_Handler,
    [2 ... 10] = (uintptr_t)unexpected_exception, [11] = (uintptr_t)SVC_Handler,
    [12 ... 13] = (uintptr_t)unexpected_exception, [14] = (uintptr_t)PendSV_Handler,
    [15] = (uintptr_t)SysTick_Handler, [16 ... 111] = (uintptr_t)unexpected_exception
};
void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task; (void)name; board_panic(0x20000U);
}
static void bringup_task(void *arg)
{
    (void)arg;
    if (board_status.uart_ok) {
        static const char boot[] = "\r\nDShanMCU RA8T2 V1.0 | CPU0 FreeRTOS | UART2 115200 8N1\r\n";
        uart_write((const uint8_t *)boot, sizeof boot - 1);
    }
    vTaskDelay(pdMS_TO_TICKS(100));
    peripherals_probe();
    configASSERT(xTaskCreate(usb_task, "usb", 1024, NULL, 3, NULL) == pdPASS);
    px4_stream();
}
void Reset_Handler(void)
{
    __disable_irq();
    SCB->VTOR = (uintptr_t)vectors;
    __DSB(); __ISB();
    const uint32_t *src = &_sidata;
    for (uint32_t *dst = &_sdata; dst < &_edata;) *dst++ = *src++;
    for (uint32_t *dst = &_sbss; dst < &_ebss;) *dst++ = 0;
    board_status.boot_stage = 1;
    board_status.cpuid = SCB->CPUID;
    board_init();
    board_status.boot_stage = 2;
    configASSERT(xTaskCreate(bringup_task, "board", 1536, NULL, 2, NULL) == pdPASS);
    board_status.boot_stage = 3;
    vTaskStartScheduler();
    board_panic(__LINE__);
}
