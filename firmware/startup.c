#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>
#include <string.h>
#include "ipc.h"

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
    char line[200];
    CoreDebug->DEMCR|=CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL|=DWT_CTRL_CYCCNTENA_Msk;
    if (SystemCoreClock==1000000000U && !(SCB->CCR&SCB_CCR_DC_Msk)) {
        memset((void *)IPC,0,sizeof(*IPC));
        __DSB();
        R_CPU_CTRL->CPU1INITVTOR=0x02040000;
        R_CPU_CTRL->CPU1WAITCR=0;
        R_CPU_CTRL->CPU1ACTCSR=0xa501;
        __DSB();
    }
    vTaskDelay(100);
    peripherals_probe();
    board_status.boot_stage=4;
    uint32_t previous=DWT->CYCCNT, lost=0;
    TickType_t target=xTaskGetTickCount();
    for (;;) {
        uint32_t cycles=DWT->CYCCNT;
        board_sample(++board_status.heartbeat);
        if (board_status.imu_ok) sample_imu();
        uint32_t expected=0;
        for (unsigned i=0;i<3;i++) {
            int32_t x=board_status.accel_mg[i];
            IPC->mg[i]=x;
            expected+=(uint32_t)(x*x);
        }
        __DMB();
        IPC->request=board_status.heartbeat;
        for (unsigned n=0;IPC->ack!=board_status.heartbeat && n<20;++n) vTaskDelay(1);
        __DMB();
        if (IPC->ack!=board_status.heartbeat || IPC->magnitude2!=expected) ++lost;
        int n=snprintf(line,sizeof(line),
            "MRC M85=%luMHz cycles=%lu ms=%lu M33=%08lX ms=%lu IMU=%02lX ST=%02lX mg2=%lu seq=%lu ack=%lu errors=%lu fault=%lX\r\n",
            (unsigned long)SystemCoreClock/1000000UL,(unsigned long)(cycles-previous),
            (unsigned long)xTaskGetTickCount(),(unsigned long)IPC->id,(unsigned long)IPC->ticks,
            (unsigned long)board_status.imu_id,(unsigned long)board_status.imu_selftest,
            (unsigned long)IPC->magnitude2,(unsigned long)board_status.heartbeat,(unsigned long)IPC->ack,
            (unsigned long)lost,(unsigned long)IPC->error);
        if (n>0 && (size_t)n<sizeof line) uart_write((uint8_t *)line,n);
        previous=cycles;
        target+=1000;
        TickType_t delay=target-xTaskGetTickCount();
        vTaskDelay(delay<=1000?delay:1);
    }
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
    configASSERT(xTaskCreate(bringup_task, "board", 2048, NULL, 2, NULL) == pdPASS);
    board_status.boot_stage = 3;
    vTaskStartScheduler();
    board_panic(__LINE__);
}
