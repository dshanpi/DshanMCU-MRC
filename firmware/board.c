#include "board.h"
#include "FreeRTOS.h"
#include "task.h"

static uint8_t rx_buffer[1024];
static volatile uint32_t rx_in, rx_out;

static void pin_config(unsigned port, unsigned pin, uint32_t config)
{
    R_PFS->PORT[port].PIN[pin].PmnPFS = config;
}
static bool wait_clock(bool stopped)
{
    for (unsigned i = 0; i < 100000; ++i) {
        if ((R_SYSTEM->SCICKCR_b.CKSRDY != 0) == stopped) return true;
    }
    return false;
}

static bool uart_init(void)
{
    /* Dedicated SCICLK, 8 MHz MOCO / 1. Follow FSP's stop/select/start sequence. */
    R_SYSTEM->SCICKCR |= R_SYSTEM_SCICKCR_CKSREQ_Msk;
    if (!wait_clock(true)) return false;
    R_SYSTEM->SCICKDIVCR = 0;
    R_SYSTEM->SCICKCR = 1U | R_SYSTEM_SCICKCR_CKSREQ_Msk | R_SYSTEM_SCICKCR_CKSRDY_Msk;
    R_SYSTEM->SCICKCR &= (uint8_t)~R_SYSTEM_SCICKCR_CKSREQ_Msk;
    if (!wait_clock(false)) return false;
    R_MSTP->MSTPCRB &= ~(1UL << 29); /* SCI2 */
    (void)R_MSTP->MSTPCRB;
    R_SCI_B2->CCR0 = 0;
    R_SCI_B2->CCR1 = R_SCI_B0_CCR1_SPB2DT_Msk | R_SCI_B0_CCR1_SPB2IO_Msk;
    /* 8 MHz / (8 * (7+1)) * 236/256 = 115234 baud. */
    R_SCI_B2->CCR2 = (236UL << 24) | R_SCI_B0_CCR2_BRME_Msk | (7U << 8) |
                      R_SCI_B0_CCR2_BGDM_Msk | R_SCI_B0_CCR2_ABCS_Msk;
    R_SCI_B2->CCR3 = (2U << 8) | R_SCI_B0_CCR3_LSBF_Msk | R_SCI_B0_CCR3_FM_Msk;
    R_SCI_B2->CCR4 = 0;
    R_SCI_B2->FCR = R_SCI_B0_FCR_RFRST_Msk | R_SCI_B0_FCR_TFRST_Msk;
    R_SCI_B2->FCR = 0;
    R_SCI_B2->CCR0 = R_SCI_B0_CCR0_RE_Msk | R_SCI_B0_CCR0_TE_Msk;
    return true;
}

void board_init(void)
{
    const uint32_t output = R_PFS_PORT_PIN_PmnPFS_PDR_Msk;
    R_PMISC->PWPRS = 0;
    R_PMISC->PWPRS = 0x40;
    pin_config(2, 3, output);  /* TB6612 STBY_A */
    pin_config(13, 4, output); /* TB6612 STBY_B */
    pin_config(10, 7, output); /* Buzzer off */
    pin_config(9, 10, output | 1U);
    pin_config(9, 13, output | 1U);
    pin_config(7, 7, 0);
    pin_config(7, 15, 0);
    /* Both lines released; J8 and U9 share the external pull-ups. */
    pin_config(4, 9, output | R_PFS_PORT_PIN_PmnPFS_NCODR_Msk | 1U);
    pin_config(4, 10, output | R_PFS_PORT_PIN_PmnPFS_NCODR_Msk | 1U);
    const uint32_t sci_even = (4UL << 24) | R_PFS_PORT_PIN_PmnPFS_PMR_Msk;
    pin_config(8, 1, sci_even);
    pin_config(8, 2, sci_even);
    R_PMISC->PWPRS = 0;
    R_PMISC->PWPRS = 0x80;
    R_SYSTEM->PRCR = 0xA503;
    R_SYSTEM->MOCOCR = 0;
    for (volatile unsigned i = 0; i < 20000; ++i) __NOP();
    R_SYSTEM->SCKSCR = 1U;
    if (R_SYSTEM->SCKSCR_b.CKSEL != 1U) board_panic(__LINE__);
    static const uint8_t divs[] = {1,2,4,8,16,32,64,128,3,6,12,24};
    unsigned sel = R_SYSTEM->SCKDIVCR2_b.CPUCK;
    if (sel >= sizeof(divs)) board_panic(__LINE__);
    SystemCoreClock = 8000000U / divs[sel];
    board_clocks();
    board_status.cpu_hz = SystemCoreClock;
    board_status.clock_flags = R_SYSTEM->OSCSF;
    board_status.uart_ok = uart_init();
    R_SYSTEM->PRCR = 0xA500;
}
void board_sample(uint32_t beat)
{
    gpio_write(9, 10, (beat & 2U) == 0);
    board_status.keys = (!gpio_read(7,7)) | ((!gpio_read(7,15)) << 1);
    gpio_write(9, 13, board_status.keys == 0);
    const uint8_t enc[][2] = {{8,4},{5,13},{9,12},{9,11},{1,9},{1,8},{9,3},{9,4}};
    uint32_t ab = 0;
    for (unsigned i = 0; i < 8; ++i)
        ab |= (uint32_t)gpio_read(enc[i][0],enc[i][1]) << i;
    board_status.encoder_ab = ab;
}

/* At 115200 8N1, up to 12 bytes arrive per 1 ms tick. The hardware FIFO holds 16. */
void vApplicationTickHook(void)
{
    if (!board_status.uart_ok) return;
    uint32_t errors = R_SCI_B2->CSR & (R_SCI_B0_CSR_ORER_Msk |
                        R_SCI_B0_CSR_FER_Msk | R_SCI_B0_CSR_PER_Msk);
    if (errors) {
        ++board_status.rx_drops;
        R_SCI_B2->CFCLR = errors;
    }
    while (R_SCI_B2->FRSR_b.R != 0) {
        const uint8_t byte = (uint8_t)R_SCI_B2->RDR;
        if (rx_in - rx_out < sizeof(rx_buffer)) {
            rx_buffer[rx_in % sizeof(rx_buffer)] = byte;
            __DMB();
            ++rx_in;
        } else ++board_status.rx_drops;
    }
}
size_t uart_write(const uint8_t *data, size_t len)
{
    TickType_t start = xTaskGetTickCount();
    for (size_t i = 0; i < len; ++i) {
        while (R_SCI_B2->FTSR_b.T >= 16) {
            if (xTaskGetTickCount() - start >= pdMS_TO_TICKS(500)) return i;
            vTaskDelay(1);
        }
        R_SCI_B2->TDR = data[i];
    }
    return len;
}
size_t uart_read(uint8_t *data, size_t len, int timeout_ms)
{
    if (!len) return 0;
    TickType_t start = xTaskGetTickCount();
    while (rx_out == rx_in) {
        if (timeout_ms <= 0 || xTaskGetTickCount() - start >= pdMS_TO_TICKS((uint32_t)timeout_ms)) return 0;
        vTaskDelay(1);
    }
    size_t n = 0;
    while (n < len && rx_out != rx_in) {
        data[n++] = rx_buffer[rx_out % sizeof(rx_buffer)];
        __DMB();
        ++rx_out;
    }
    return n;
}
