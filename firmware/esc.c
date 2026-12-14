#include "board.h"
#include "FreeRTOS.h"
#include "task.h"

/* Bench test only, J3-J4 isolated jumper. The ESC reads U17. Never write U17 here. */
volatile struct {
    uint32_t stage, type, dl, eep, pdi, ram_checked, ram_errors, al;
} esc_test;
static const uint8_t pins[][2]={
    {4,3},{4,4}, /* SII */
    {7,10},{7,3},{4,5},{7,2},{7,1},{7,0},{4,6},{7,4},
    {11,1},{7,5},{11,0},{11,2},{11,3},{11,4},
    {5,11},{9,5},{2,6},{9,6},{9,7},{9,8},{9,9},{3,12},
    {3,11},{3,10},{3,7},{3,6},{3,5},{3,4}
};
static void mux(bool active)
{
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x40;
    for (unsigned i=0;i<sizeof pins/sizeof pins[0];++i) {
        uint32_t value=(26UL<<24)|R_PFS_PORT_PIN_PmnPFS_PMR_Msk|(1U<<10);
        if (i<2) value|=R_PFS_PORT_PIN_PmnPFS_NCODR_Msk;
        R_PFS->PORT[pins[i][0]].PIN[pins[i][1]].PmnPFS=active?value:0;
    }
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x80;
}
void esc_run(bool enable)
{
    if (board_status.clock_stage!=5) return;
    if (!enable) {
        if (esc_test.stage>=2) {
            R_ESC_INI->ESCRST=0;
            mux(false);
        }
        esc_test.stage=0;
        return;
    }
    if (esc_test.stage) return;
    esc_test.stage=1;
    R_SYSTEM->PRCR=0xa503;
    R_SYSTEM->ESCCKCR|=0x40;
    unsigned n=0;
    while (!(R_SYSTEM->ESCCKCR&128)) if (++n>100000) goto out;
    R_SYSTEM->ESCCKDIVCR=0;
    R_SYSTEM->ESCCKCR=0xc5;
    R_SYSTEM->ESCCKCR=5;
    n=0;
    while ((R_SYSTEM->ESCCKCR&0x8f)!=5) if (++n>100000) goto out;
    R_MSTP->MSTPCRC &= ~(1UL<<29);
    (void)R_MSTP->MSTPCRC;
    R_SYSTEM->PRCR=0xa500;
    esc_test.stage=2;
    R_ESC_INI->ESCRST=0;
    R_ESC_INI->ECATOFFADR=1;
    R_ESC_INI->ECATOPMOD=0;
    R_ESC_INI->ECATDBGC=0;
    /* LED0 strap is active low at address 1 and active high at address 2. */
    R_ESC_INI->PHYLINK=1;
    mux(true);
    vTaskDelay(5);
    R_ESC_INI->ESCRST=1;
    vTaskDelay(5);
    R_ESC_INI->ESCRST=3;
    vTaskDelay(100);
    esc_test.stage=3;
    esc_test.type=R_ESC->TYPE;
    esc_test.dl=R_ESC->ESC_DL_STATUS;
    esc_test.eep=R_ESC->EEP_CONT_STAT;
    esc_test.pdi=R_ESC->PDI_CONTROL;
    esc_test.al=R_ESC->AL_STATUS;
    esc_test.ram_checked=0;
    esc_test.ram_errors=0;
    /* Exercise unused DPRAM after a valid SII load, before a master configures SMs. */
    if ((esc_test.dl&1) && !(esc_test.eep&0xf800) && esc_test.pdi==0x80 &&
         (esc_test.al&15)<=1) {
        volatile uint32_t *mem=(volatile uint32_t *)(R_ESC_BASE+0x1000);
        for (unsigned j=0;j<2048;++j) {
            uint32_t old=mem[j],v=0xa55a55aaU^(j*0x01010101UL);
            mem[j]=v;
            if (mem[j]!=v) ++esc_test.ram_errors;
            mem[j]=~v;
            if (mem[j]!=~v) ++esc_test.ram_errors;
            mem[j]=old;
            if (mem[j]!=old) ++esc_test.ram_errors;
            esc_test.ram_checked+=4;
        }
        esc_test.stage=4;
    }
out:
    R_SYSTEM->PRCR=0xa500;
}
