#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>

volatile uint32_t bus_request;
volatile bus_report_t buses;
void can_init_test(void);
void can_test(unsigned mode);
void esc_run(bool enable);
void sdram_test(void);
void analog_init(void);
void analog_sample(void);
void nor_test(void);
static R_SCI_B0_Type * const sci[] = {R_SCI_B8,R_SCI_B6};
static void de(unsigned ch, bool on)
{
    if (ch) gpio_write(12,10,on); else gpio_write(5,2,on);
}
static uint16_t crc16(const uint8_t *p, unsigned n)
{
    uint16_t v = 0xffff;
    while (n--) {
        v ^= *p++;
        for (unsigned i=0; i<8; ++i) v=(v>>1)^((v&1)?0xa001:0);
    }
    return v;
}
static void setup_sci(unsigned ch, bool loop)
{
    R_SCI_B0_Type *s = sci[ch];
    de(ch,false);
    s->CCR0=0;
    s->CCR1=R_SCI_B2->CCR1 | (loop ? R_SCI_B0_CCR1_SPLP_Msk : 0);
    s->CCR2=R_SCI_B2->CCR2;
    s->CCR3=R_SCI_B2->CCR3;
    s->CCR4=0;
    s->FCR=R_SCI_B0_FCR_RFRST_Msk | R_SCI_B0_FCR_TFRST_Msk;
    s->FCR=0;
    s->CFCLR=R_SCI_B0_CSR_ORER_Msk | R_SCI_B0_CSR_FER_Msk | R_SCI_B0_CSR_PER_Msk;
    s->CCR0=R_SCI_B0_CCR0_RE_Msk | R_SCI_B0_CCR0_TE_Msk;
}
static bool frame(unsigned ch, bool wire, uint8_t seq)
{
    R_SCI_B0_Type *tx=sci[ch], *rx=sci[wire ? ch^1U : ch];
    uint8_t bytes[10]={0x55,0xaa,ch,seq,0x00,0xff,0x81,0x42};
    uint16_t crc=crc16(bytes,8);
    bytes[8]=crc; bytes[9]=crc>>8;
    uint8_t got[10];
    if (wire) { de(ch,true); vTaskDelay(2); }
    for (unsigned i=0;i<sizeof bytes;++i) tx->TDR=bytes[i];
    TickType_t start=xTaskGetTickCount();
    while (!tx->CSR_b.TEND) {
        if (xTaskGetTickCount()-start>10) { de(ch,false); return false; }
    }
    de(ch,false);
    while (rx->FRSR_b.R<sizeof got) {
        if (xTaskGetTickCount()-start>20) return false;
        vTaskDelay(1);
    }
    for (unsigned i=0;i<sizeof got;++i) got[i]=rx->RDR;
    return crc16(got,10)==0 && !memcmp(got,bytes,10);
}
static uint32_t rs_test(bool wire)
{
    uint32_t mask=3;
    for (unsigned ch=0;ch<2;++ch) setup_sci(ch,!wire);
    for (uint8_t seq=0;seq<16;++seq) {
        for (unsigned ch=0;ch<2;++ch) {
            if (!frame(ch,wire,seq)) mask&=~(1U<<ch);
        }
    }
    for (unsigned ch=0;ch<2;++ch) setup_sci(ch,false);
    return mask;
}
void bus_init(void)
{
    R_SYSTEM->PRCR=0xa503;
    R_MSTP->MSTPCRB &= ~((1UL<<23)|(1UL<<25));
    (void)R_MSTP->MSTPCRB;
    R_SYSTEM->PRCR=0xa500;
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x40;
    R_PFS->PORT[5].PIN[2].PmnPFS=R_PFS_PORT_PIN_PmnPFS_PDR_Msk;
    R_PFS->PORT[12].PIN[10].PmnPFS=R_PFS_PORT_PIN_PmnPFS_PDR_Msk;
    uint32_t mux=(4UL<<24)|R_PFS_PORT_PIN_PmnPFS_PMR_Msk;
    for (unsigned i=0;i<2;++i) {
        R_PFS->PORT[5].PIN[i].PmnPFS=mux;
        R_PFS->PORT[12].PIN[13+i].PmnPFS=mux;
    }
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x80;
    buses.sci_loop=rs_test(false);
    if (board_status.clock_stage>=4) can_init_test();
    analog_init();
    uart_aux_test(false);
}
void bus_poll(void)
{
    analog_sample();
    uint32_t cmd=bus_request;
    if (!cmd) return;
    bus_request=0;
    buses.done=0;
    if (cmd==1) buses.rs485_wire=rs_test(true);
    if ((cmd==2 || cmd==3 || cmd==7) && board_status.clock_stage>=4) can_test(cmd);
    if (cmd==4 || cmd==5) esc_run(cmd==4);
    if (cmd==6) sdram_test();
    if (cmd==8) uart_aux_test(true);
    if (cmd==9) nor_test();
    buses.done=cmd;
}
