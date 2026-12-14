#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
/* The bare device header delegates exception numbers to the application. */
typedef enum {
    NonMaskableInt_IRQn = -14, HardFault_IRQn = -13, MemoryManagement_IRQn = -12,
    BusFault_IRQn = -11, UsageFault_IRQn = -10, SecureFault_IRQn = -9,
    SVCall_IRQn = -5, DebugMonitor_IRQn = -4, PendSV_IRQn = -2, SysTick_IRQn = -1
} IRQn_Type;
#include "R7KA8T2LF_core0.h"

typedef struct {
    uint32_t boot_stage, fault_line, cfsr, hfsr, cpuid;
    uint32_t heartbeat, keys, encoder_ab, imu_id, imu_ok, oled_addr, oled_ok;
    uint32_t uart_ok, rx_drops, ros_online, published;
    uint32_t nor_jedec, phy_id[2];
    uint32_t clock_stage, clock_flags, cpu_hz, phy_responders;
    uint32_t imu_samples, imu_errors, imu_selftest;
    int32_t accel_mg[3], gyro_mdps[3], st_delta[6];
    uint32_t phy_bmsr[2], imu_int, imu_temp_centi;
} board_status_t;
extern volatile board_status_t board_status;
void board_panic(uint32_t line) __attribute__((noreturn));
void board_init(void);
void board_sample(uint32_t beat);
void peripherals_probe(void);
void sample_imu(void);
void board_clocks(void);
void probe_memory_phy(void);
void phy_link_sample(void);
void bus_init(void);
void bus_poll(void);
extern volatile uint32_t bus_request;
typedef struct {
    uint32_t sci_loop, rs485_wire, can_loop[2], can_phy[2], can_wire;
    uint32_t can_step[2], can_error[2], can_status[2], canopen, done;
} bus_report_t;
extern volatile bus_report_t buses;
typedef struct {
    uint32_t stage,errors,scans,raw[5],cal,invalid,diag[6],reference,rail_mv;
    int32_t current_ma[3];
} analog_report_t;
extern volatile analog_report_t analog;
typedef struct {
    uint32_t stage,checked,errors,first,expected,actual;
} dram_report_t;
extern volatile dram_report_t dram;
void uart_aux_test(bool probe);
typedef struct { uint32_t loop3,loop7,rx_count,rx_errors; uint8_t reply[96]; } aux_result_t;
extern volatile aux_result_t aux;
void fixture_init(void);
void fixture_poll(void);
void fixture_beep(void);
void ros_task(void *arg);
size_t uart_write(const uint8_t *data, size_t len);
size_t uart_read(uint8_t *data, size_t len, int timeout_ms);
static inline void gpio_write(unsigned port, unsigned pin, bool high)
{
    R_PORT0_Type *reg = (R_PORT0_Type *)(R_PORT0_BASE + port * (R_PORT1_BASE - R_PORT0_BASE));
    reg->PCNTR3 = (1UL << pin) << (high ? 0U : 16U);
}
static inline bool gpio_read(unsigned port, unsigned pin)
{
    return R_PFS->PORT[port].PIN[pin].PmnPFS_b.PIDR != 0;
}
void px4_stream(void);
bool usb_send_imu(const uint8_t frame[60]);
