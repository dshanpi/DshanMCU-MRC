#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
volatile dram_report_t dram;
static bool ready(void)
{
    TickType_t start=xTaskGetTickCount();
    while (R_BUS->SDRAM.SDSR!=0)
        if (xTaskGetTickCount()-start>=10) return false;
    return true;
}
static void check_word(uint32_t offset, uint32_t expect, uint32_t actual)
{
    if (expect==actual) return;
    if (dram.errors++==0) {
        dram.first=offset;
        dram.expected=expect;
        dram.actual=actual;
    }
}
static bool initialize(void)
{
    if (SystemCoreClock!=100000000U || (SCB->CCR & SCB_CCR_DC_Msk)) return false;
    /* U4 ball mapping to IS42S16160J, SDRAM x16, MA[0..12], BA[0..1]. */
    static const unsigned mask[14]={
        [1]=0xf000, [3]=7, [5]=0x07f8, [6]=0x7f00, [8]=1U<<13,
        [10]=0xff7f, [13]=1
    };
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x40;
    for (unsigned p=0;p<14;++p) for (unsigned i=0;i<16;++i)
        if (mask[p]&(1U<<i))
            R_PFS->PORT[p].PIN[i].PmnPFS=(11UL<<24)|R_PFS_PORT_PIN_PmnPFS_PMR_Msk|(3U<<10);
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x80;
    dram.stage=1;
    if (!ready()) return false;
    R_BUS->SDRAM.SDIR=0x185; /* precharge 4 cycles, 8 refreshes separated by 8 cycles */
    R_BUS->SDRAM.SDCCR=0;
    R_SYSTEM->PRCR=0xa503;
    R_SYSTEM->SDCKOCR=1;
    R_SYSTEM->PRCR=0xa500;
    vTaskDelay(2);
    R_BUS->SDRAM.SDICR=1;
    dram.stage=2;
    if (!ready()) return false;
    R_BUS->SDRAM.SDAMOD=0;
    R_BUS->SDRAM.SDCMOD=0;
    R_BUS->SDRAM.SDMOD=0x220;
    dram.stage=3;
    if (!ready()) return false;
    R_BUS->SDRAM.SDTR=(3UL<<16)|(1U<<12)|(1U<<9)|(1U<<8)|2;
    R_BUS->SDRAM.SDADR=1; /* 9 column bits */
    R_BUS->SDRAM.SDRFCR=(5U<<12)|319U; /* 6.4 us at BCLK 50 MHz */
    R_BUS->SDRAM.SDRFEN=1;
    R_BUS->SDRAM.SDCCR=1;
    __DSB();
    return (R_BUS->SDRAM.SDCCR&1)!=0;
}
void sdram_test(void)
{
    /* This application never allocates in external RAM. Run only by bench request. */
    if (dram.stage==0 && !initialize()) return;
    if (dram.stage<3 || !(R_BUS->SDRAM.SDCCR&1)) return;
    volatile uint32_t *data=(volatile uint32_t *)0x68000000UL;
    volatile uint8_t *bytes=(volatile uint8_t *)data;
    dram.errors=dram.checked=0;
    dram.stage=4;
    for (unsigned j=0;j<32;++j) {
        data[0]=1UL<<j;
        __DSB();
        check_word(0,1UL<<j,data[0]);
    }
    for (unsigned j=0;j<4;++j) bytes[j]=0x12+0x22*j;
    __DSB();
    check_word(0,0x78563412,data[0]);
    if (dram.errors) return;
    const unsigned words=32UL*1024*1024/4;
    for (unsigned j=1;j<words;j<<=1) data[j]=j;
    data[0]=0x87654321;
    __DSB();
    for (unsigned j=1;j<words;j<<=1) check_word(j*4,j,data[j]);
    check_word(0,0x87654321,data[0]);
    if (dram.errors) return;
    for (unsigned pass=0;pass<2;++pass) {
        dram.stage=5+pass;
        for (unsigned j=0;j<words;++j) {
            uint32_t pattern=0xa55a0000U^(j*0x9e3779b9UL);
            if (pass) {
                check_word(j*4,pattern,data[j]);
                dram.checked=(j+1)*4;
            } else data[j]=pattern;
            if ((j&0x7fff)==0x7fff) vTaskDelay(1);
        }
        __DSB();
        if (!pass) vTaskDelay(100);
    }
    dram.stage=7;
}
