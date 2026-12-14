#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
volatile analog_report_t analog;
/* Default is the schematic nominal rail. Override only after a meter check. */
#ifndef ADC_VREF_MV
#define ADC_VREF_MV 3300U
#endif
_Static_assert(ADC_VREF_MV>=2700 && ADC_VREF_MV<=3630,"VREF out of range");
volatile uint32_t dac_loop[2][9];
static bool internal_loop(void);
static const unsigned inputs[]={0,1,4,5,6};
static bool wait_for(volatile const uint32_t *reg,uint32_t mask,uint32_t value)
{
    TickType_t start=xTaskGetTickCount();
    while ((*reg&mask)!=value) {
        if (xTaskGetTickCount()-start>=100) return false;
        vTaskDelay(1);
    }
    return true;
}
void analog_init(void)
{
    analog.invalid=UINT32_MAX;
    for(unsigned i=0;i<3;++i) analog.current_ma[i]=-1;
    if (SystemCoreClock!=100000000U) return;
    R_SYSTEM->PRCR=0xa503;
    R_MSTP->MSTPCRD&=~(1UL<<21);
    (void)R_MSTP->MSTPCRD;
    R_SYSTEM->PRCR=0xa500;
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x40;
    for (unsigned i=0;i<5;++i)
        R_PFS->PORT[0].PIN[inputs[i]].PmnPFS=R_PFS_PORT_PIN_PmnPFS_ASEL_Msk;
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x80;
    analog.stage=1;
    R_ADC_B->ADCLKENR=0;
    if (!wait_for(&R_ADC_B->ADCLKSR,1,0)) return;
    R_ADC_B->ADCLKCR=2; /* PCLKA 50 MHz */
    R_ADC_B->ADCLKENR=1;
    if (!wait_for(&R_ADC_B->ADCLKSR,1,1)) return;
    R_ADC_B->ADMDR=0;
    R_ADC_B->ADCNVSTR=0x0808;
    R_ADC_B->ADSSTR0=250U|(250U<<16);
    /* Table 52.4, AN000..005 only on ADC0, AN006..011 only on ADC1. */
    R_ADC_B->ADSGCR0=1U<<8;
    R_ADC_B->ADCHCR0=0x001;
    R_ADC_B->ADCHCR1=0x101;
    R_ADC_B->ADCHCR2=0x401;
    R_ADC_B->ADCHCR3=0x501;
    R_ADC_B->ADCHCR4=0x602;
    R_ADC_B->ADDOPCRC0=R_ADC_B0_ADDOPCRC0_SIGNSEL_Msk;
    R_ADC_B->ADDOPCRC1=R_ADC_B0_ADDOPCRC0_SIGNSEL_Msk;
    R_ADC_B->ADDOPCRC2=R_ADC_B0_ADDOPCRC0_SIGNSEL_Msk;
    R_ADC_B->ADDOPCRC3=R_ADC_B0_ADDOPCRC0_SIGNSEL_Msk;
    R_ADC_B->ADDOPCRC4=R_ADC_B0_ADDOPCRC0_SIGNSEL_Msk;
    R_ADC_B->ADTRGENR=0;
    R_ADC_B->ADCALSTCR=(8UL<<16)|250;
    vTaskDelay(5);
    for (unsigned i=0;i<2;++i) {
        analog.stage=2+i;
        R_ADC_B->ADERSCR=3;
        R_ADC_B->ADOVFERSCR=3;
        R_ADC_B->ADCALENDSCR=1U<<i;
        R_ADC_B->ADCALSTR=3U<<(8*i);
        if (!wait_for(&R_ADC_B->ADCALENDSR,1U<<i,1U<<i)) return;
        analog.cal|=R_ADC_B->ADERSR | (R_ADC_B->ADOVFERSR<<8);
        if (analog.cal) return;
    }
    R_ADC_B->ADCHCR5=0xe001; /* differential self-diagnosis ADC0 */
    R_ADC_B->ADCHCR6=0xe102; /* differential self-diagnosis ADC1 */
    R_ADC_B->ADSGER=3;
    for (unsigned j=0;j<3;++j) {
        R_ADC_B->ADSGDCR0=4+j;
        R_ADC_B->ADSGDCR1=4+j;
        R_ADC_B->ADSCANENDSCR=3;
        R_ADC_B->ADSYSTR=3;
        if (!wait_for(&R_ADC_B->ADSCANENDSR,3,3)) return;
        analog.diag[j]=R_ADC_B->ADEXDR[0];
        analog.diag[3+j]=R_ADC_B->ADEXDR[1];
    }
    R_ADC_B->ADCHCR5=0;
    R_ADC_B->ADCHCR6=0;
    R_ADC_B->ADDOPCRC7=R_ADC_B0_ADDOPCRC0_SIGNSEL_Msk;
    if (!internal_loop()) return;
    R_ADC_B->ADREFCR=1;
    R_ADC_B->ADCHCR7=0x6501; /* 0.8 V nominal, 5 us sample (minimum 4.15 us) */
    R_ADC_B->ADDOPCRC7=R_ADC_B0_ADDOPCRC0_SIGNSEL_Msk;
    vTaskDelay(1);
    analog.stage=4;
}
void analog_sample(void)
{
    if (analog.stage!=4) return;
    R_ADC_B->ADOVFERSCR=3;
    R_ADC_B->ADOVFCHSCR0=0x73;
    R_ADC_B->ADSCANENDSCR=3;
    R_ADC_B->ADSYSTR=3;
    if (!wait_for(&R_ADC_B->ADSCANENDSR,3,3)) { ++analog.errors; analog.invalid=UINT32_MAX; analog.rail_mv=0;
        for(unsigned i=0;i<3;++i) analog.current_ma[i]=-1;
        return; }
    uint32_t invalid=0;
    for (unsigned i=0;i<5;++i) {
        uint32_t value=R_ADC_B->ADDR[inputs[i]];
        if (value&0x80000000UL) invalid|=1U<<inputs[i];
        analog.raw[i]=value&0xffffU;
    }
    uint32_t ref=R_ADC_B->ADEXDR[5];
    analog.reference=ref&0xffffU;
    /* ADC0 internal reference is a consistency check, not used as ADC1's VREF. */
    if ((ref>>31) || analog.reference<13600 || analog.reference>20500) invalid|=0x80000000U;
    analog.rail_mv=(invalid&64U)?0:(analog.raw[4]*(2U*ADC_VREF_MV)+32768U)/65536U;
    for (unsigned i=0;i<3;++i) {
        /* INA180A1, 20 V/V. Motor shunts 25 mOhm, bus 10 mOhm. */
        analog.current_ma[i]=(invalid&(1U<<inputs[i]))?-1:
            (int32_t)((analog.raw[i]*ADC_VREF_MV*(i==2?5U:2U)+32768U)/65536U);
    }
    analog.invalid=invalid;
    ++analog.scans;
}

/* Route DAC0 to the internal comparator path only, DA0 remains high impedance. */
static bool internal_loop(void)
{
    static const uint16_t codes[]={256,512,1024,1536,2048,2560,3072,3584,3840};
    R_SYSTEM->PRCR=0xa503;
    R_MSTP->MSTPCRD&=~(1UL<<20);
    (void)R_MSTP->MSTPCRD;
    R_SYSTEM->PRCR=0xa500;
    R_DAC_B0->DACR0=0x80000000UL;
    R_DAC_B0->DADR=2048;
    R_DAC_B0->DACR0=0x80000001UL;
    bool ok=true;
    for (unsigned i=0;i<2 && ok;++i) {
        R_ADC_B->ADCHCR7=0x6801+i;
        for (unsigned k=0;k<9;++k) {
            R_DAC_B0->DADR=codes[k];
            vTaskDelay(1);
            R_ADC_B->ADSCANENDSCR=3;
            R_ADC_B->ADSYSTR=1U<<i;
            ok=wait_for(&R_ADC_B->ADSCANENDSR,1U<<i,1U<<i);
            if (!ok) break;
            dac_loop[i][k]=R_ADC_B->ADEXDR[8];
        }
    }
    R_DAC_B0->DACR0=0x80000000UL;
    return ok;
}
