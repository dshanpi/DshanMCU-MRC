#include "board.h"

/* R01UH1067EJ0130 sections 9.2, 9.11.1, 36.19. CPU0 stays on MOCO if X2 fails. */
static bool ready(volatile const uint8_t *reg, uint8_t mask, uint8_t wanted)
{
    for (unsigned i=0; i<150000; ++i)
        if ((*reg & mask) == wanted) return true;
    return false;
}
void board_clocks(void)
{
    board_status.clock_stage = 1;
    if (R_SYSTEM->MOSCCR & 1U) {
        R_SYSTEM->MOMCR = 0x1a;
        R_SYSTEM->MOSCWTCR = 8;
        R_SYSTEM->MOSCCR = 0;
        if (!ready(&R_SYSTEM->MOSCCR,1,0)) return;
    }
    if (!ready(&R_SYSTEM->OSCSF,8,8)) return;
    board_status.clock_stage = 2;
    /* 24 MHz X2 / 3 x 200 = 1600 MHz. P /16=100, Q /4=400, R /5=320 MHz. */
    if ((R_SYSTEM->PLLCR & 1U) == 0) return;
    R_SYSTEM->PLLCCR = (199U << 8) | 2U;
    R_SYSTEM->PLLCCR2 = 0x43f;
    R_SYSTEM->PLLCR = 0;
    if (!ready(&R_SYSTEM->OSCSF,0x20,0x20)) return;
    board_status.clock_stage = 3;
    R_MRMS->MREFREQ = 0xe1000032U;
    R_MRMS->MRCFREQ = 0x1e000064U;
    if (R_MRMS->MRCFREQ != 100 || R_MRMS->MREFREQ != 50) return;
    /* ICLK, CPU0/1, MRICLK, PCLKE/D 100, PCLKA/C, BCLK, MRPCLK 50, PCLKB 25. */
    R_SYSTEM->SCKDIVCR = 0x10011210UL;
    R_SYSTEM->SCKDIVCR2 = 0;
    if (R_SYSTEM->SCKDIVCR != 0x10011210UL || R_SYSTEM->SCKDIVCR2) return;
    R_SYSTEM->SCKSCR = 5;
    for (volatile unsigned i=0; i<3200; ++i) __NOP();
    if (R_SYSTEM->SCKSCR_b.CKSEL != 5) return;
    SystemCoreClock = 100000000U;
    board_status.clock_stage = 4;
    /* Q / 16 drives both PHY XTAL_IN pins through R143 and R152. */
    R_SYSTEM->ETHPCKCR |= 0x40;
    if (!ready(&R_SYSTEM->ETHPCKCR,128,128)) return;
    R_SYSTEM->ETHPCKDIVCR = 8;
    R_SYSTEM->ETHPCKCR = 0xc7;
    R_SYSTEM->ETHPCKCR = 7;
    if (!ready(&R_SYSTEM->ETHPCKCR,0x8f,7)) return;
    R_MSTP->MSTPCRC &= ~(1UL << 28);
    (void)R_MSTP->MSTPCRC;
    R_PMISC->PWPRS = 0;
    R_PMISC->PWPRS = 0x40;
    R_PFS->PORT[7].PIN[6].PmnPFS = (9UL << 24) | (3U << 10) | R_PFS_PORT_PIN_PmnPFS_PMR_Msk;
    R_PMISC->PWPRS = 0;
    R_PMISC->PWPRS = 0x80;
    board_status.clock_stage = 5;
}
