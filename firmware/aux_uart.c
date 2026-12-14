#include "board.h"
#include "FreeRTOS.h"
#include "task.h"

volatile aux_result_t aux;
static void setup(R_SCI_B0_Type *s,bool internal)
{
    s->CCR0=0;
    s->CCR1=R_SCI_B2->CCR1|(internal?R_SCI_B0_CCR1_SPLP_Msk:0);
    s->CCR2=R_SCI_B2->CCR2;
    s->CCR3=R_SCI_B2->CCR3;
    s->CCR4=0;
    s->FCR=R_SCI_B0_FCR_RFRST_Msk|R_SCI_B0_FCR_TFRST_Msk;
    s->FCR=0;
    s->CFCLR=R_SCI_B0_CSR_ORER_Msk|R_SCI_B0_CSR_FER_Msk|R_SCI_B0_CSR_PER_Msk;
    s->CCR0=R_SCI_B0_CCR0_RE_Msk|R_SCI_B0_CCR0_TE_Msk;
}
static bool loop(R_SCI_B0_Type *s)
{
    setup(s,true);
    for (unsigned i=0;i<12;++i) s->TDR=(uint8_t)(i*53);
    vTaskDelay(5);
    bool ok=s->FRSR_b.R==12;
    for (unsigned i=0;ok && i<12;++i) ok=(uint8_t)s->RDR==(uint8_t)(i*53);
    s->CCR0=0;
    return ok;
}
void uart_aux_test(bool probe)
{
    if (!probe) {
        R_SYSTEM->PRCR=0xa503;
        R_MSTP->MSTPCRB &= ~((1UL<<24)|(1UL<<28));
        (void)R_MSTP->MSTPCRB;
        R_SYSTEM->PRCR=0xa500;
        /* Leave J6 entirely unmuxed while checking the two SCI controllers. */
        aux.loop3=loop(R_SCI_B3);
        aux.loop7=loop(R_SCI_B7);
        return;
    }
    setup(R_SCI_B7,false);
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x40;
    uint32_t mux=(5UL<<24)|R_PFS_PORT_PIN_PmnPFS_PMR_Msk;
    R_PFS->PORT[12].PIN[3].PmnPFS=mux;
    R_PFS->PORT[12].PIN[4].PmnPFS=mux;
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x80;
    aux.rx_count=aux.rx_errors=0;
    const char cmd[]="AT\r\n";
    vTaskDelay(5);
    for (unsigned i=0;i<sizeof cmd-1;++i) R_SCI_B7->TDR=cmd[i];
    TickType_t start=xTaskGetTickCount();
    while (xTaskGetTickCount()-start<300) {
        if (R_SCI_B7->CSR & (R_SCI_B0_CSR_ORER_Msk|R_SCI_B0_CSR_FER_Msk|R_SCI_B0_CSR_PER_Msk)) {
            ++aux.rx_errors;
            break;
        }
        while (R_SCI_B7->FRSR_b.R && aux.rx_count<sizeof aux.reply)
            aux.reply[aux.rx_count++]=(uint8_t)R_SCI_B7->RDR;
        if (aux.rx_count>=sizeof aux.reply) break;
        vTaskDelay(1);
    }
}
