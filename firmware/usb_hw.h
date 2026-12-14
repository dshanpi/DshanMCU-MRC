#pragma once
static bool usb_clock(void)
{
    if (SystemCoreClock!=100000000U || !(R_SYSTEM->PLL2CR&1)) return false;
    /* PLL2 VCO=24*40 MHz, PLL2Q=240 MHz, USBCLK=48 MHz. */
    R_SYSTEM->PLL2CCR=39UL<<8;
    R_SYSTEM->PLL2CCR2=0x333;
    R_SYSTEM->PLL2CR=0;
    unsigned n=0;
    while (!(R_SYSTEM->OSCSF&0x40)) if (++n>200000) return false;
    usb_result.stage=2;
    R_SYSTEM->USBCKCR|=0x40;
    n=0;
    while (!(R_SYSTEM->USBCKCR&128)) if (++n>100000) return false;
    R_SYSTEM->USBCKDIVCR=6;
    R_SYSTEM->USBCKCR=0xc9;
    R_SYSTEM->USBCKCR=9;
    n=0;
    while ((R_SYSTEM->USBCKCR&0x8f)!=9) if (++n>100000) return false;
    R_MSTP->MSTPCRB &= ~(1UL<<11);
    (void)R_MSTP->MSTPCRB;
    return true;
}
static void usb_select_pins(void)
{
    uint32_t mux=(19UL<<24)|R_PFS_PORT_PIN_PmnPFS_PMR_Msk;
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x40;
    R_PFS->PORT[4].PIN[7].PmnPFS=mux;
    R_PFS->PORT[8].PIN[14].PmnPFS=mux;
    R_PFS->PORT[8].PIN[15].PmnPFS=mux;
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x80;
}
