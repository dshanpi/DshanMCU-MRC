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
    probe_memory_phy();
    bus_init();
    fixture_init();
    board_status.boot_stage = 4;
    configASSERT(xTaskCreate(usb_task, "usb", 1024, NULL, 2, NULL) == pdPASS);
    for (;;) {
        board_sample(++board_status.heartbeat);
        if (board_status.imu_ok) sample_imu();
        if ((board_status.heartbeat & 7U)==1U) phy_link_sample();
        bus_poll();
        fixture_poll();
        vTaskDelay(pdMS_TO_TICKS(250));
    }
}
static void serial_task(void *arg)
{
    (void)arg;
    while (board_status.boot_stage != 4) vTaskDelay(10);
    char line[200];
    uint8_t command;
    for (;;) {
        int n = snprintf(line,sizeof line,
            "tick=%lu beat=%lu keys=%lX enc=%02lX IMU=%02lX OLED=%02lX ack=%lu "
            "JEDEC=%06lX PHY1=%08lX PHY2=%08lX drops=%lu\r\n",
            (unsigned long)xTaskGetTickCount(),(unsigned long)board_status.heartbeat,
            (unsigned long)board_status.keys,(unsigned long)board_status.encoder_ab,
            (unsigned long)board_status.imu_id,(unsigned long)board_status.oled_addr,
            (unsigned long)board_status.oled_ok,(unsigned long)board_status.nor_jedec,
            (unsigned long)board_status.phy_id[0],(unsigned long)board_status.phy_id[1],
            (unsigned long)board_status.rx_drops);
        if (n>0 && (size_t)n<sizeof line) uart_write((uint8_t *)line,(size_t)n);
        n = snprintf(line,sizeof line,
            "ADC[0,1,4,5,6]=%lu,%lu,%lu,%lu,%lu invalid=0x%lX DRAM=%lu checked=%lu errors=%lu\r\n",
            (unsigned long)analog.raw[0],(unsigned long)analog.raw[1],(unsigned long)analog.raw[2],
            (unsigned long)analog.raw[3],(unsigned long)analog.raw[4],(unsigned long)analog.invalid,
            (unsigned long)dram.stage,(unsigned long)dram.checked,(unsigned long)dram.errors);
        if (n>0 && (size_t)n<sizeof line) uart_write((uint8_t *)line,(size_t)n);
        n = snprintf(line,sizeof line,
            "5V_nominal[mV]~%lu VREFraw=%lu I[mA, -1=invalid] M12=%ld M34=%ld BUS=%ld\r\n",
            (unsigned long)analog.rail_mv,(unsigned long)analog.reference,(long)analog.current_ma[0],
            (long)analog.current_ma[1],(long)analog.current_ma[2]);
        if (n>0 && (size_t)n<sizeof line) uart_write((uint8_t *)line,(size_t)n);
        n = snprintf(line,sizeof line,
            "A[mg]=%ld,%ld,%ld G[mdps]=%ld,%ld,%ld ST=%02lX n=%lu err=%lu CPU=%luMHz CLK=%lu\r\n",
            (long)board_status.accel_mg[0],(long)board_status.accel_mg[1],(long)board_status.accel_mg[2],
            (long)board_status.gyro_mdps[0],(long)board_status.gyro_mdps[1],(long)board_status.gyro_mdps[2],
            (unsigned long)board_status.imu_selftest,(unsigned long)board_status.imu_samples,
            (unsigned long)board_status.imu_errors,(unsigned long)SystemCoreClock/1000000UL,
            (unsigned long)board_status.clock_stage);
        if (n>0 && (size_t)n<sizeof line) uart_write((uint8_t *)line,(size_t)n);
        n = snprintf(line,sizeof line,
            "RS485-int=%lX CAN-int=%lX,%lX CANopen=%lX PHY-link=%lu,%lu RS485-wire=%lX CAN-wire=%lX\r\n",
            (unsigned long)buses.sci_loop,(unsigned long)buses.can_loop[0],(unsigned long)buses.can_loop[1],
            (unsigned long)buses.canopen,(unsigned long)((board_status.phy_bmsr[0]>>2)&1),
            (unsigned long)((board_status.phy_bmsr[1]>>2)&1),
            (unsigned long)buses.rs485_wire,(unsigned long)buses.can_wire);
        if (n>0 && (size_t)n<sizeof line) uart_write((uint8_t *)line,(size_t)n);
        if (uart_read(&command,1,2000) == 1) {
            if (command == 'b') fixture_beep();
            if (command == 'r') {
                static const char ready[] = "micro-ROS serial mode\r\n";
                uart_write((const uint8_t *)ready,sizeof ready-1);
                ros_task(NULL);
            }
        }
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
    configASSERT(xTaskCreate(bringup_task, "board", 768, NULL, 2, NULL) == pdPASS);
    if (board_status.uart_ok)
        configASSERT(xTaskCreate(serial_task, "serial", 4096, NULL, 1, NULL) == pdPASS);
    board_status.boot_stage = 3;
    vTaskStartScheduler();
    board_panic(__LINE__);
}
