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
    /* 24 MHz X2 / 3 x 250 = 2000 MHz. P /2=1000, Q /6, R /5=400 MHz. */
    if ((R_SYSTEM->PLLCR & 1U) == 0) return;
    R_SYSTEM->PLLCCR=(249U<<8)|2U;
    R_SYSTEM->PLLCCR2=0x451;
    R_SYSTEM->PLLCR=0;
    if (!ready(&R_SYSTEM->OSCSF,0x20,0x20)) return;
    board_status.clock_stage=3;
    /* SYSRESETREQ may retain the flash algorithm's SRAM wait configuration. */
    R_SRAM->SRAMPRCR=0xa501;
    __DMB();
    R_SRAM->SRAMWTSC=1;
    __DMB();
    R_SRAM->SRAMPRCR=0xa500;
    if ((R_SRAM->SRAMWTSC&1U)==0) return;
    R_MRMS->MRCPFB=0;
    (void)R_MRMS->MRCPFB; (void)R_MRMS->MRCPFB; (void)R_MRMS->MRCPFB;
    R_MRMS->MREFREQ=0xe100007dU;
    R_MRMS->MRCFREQ=0x1e0000faU;
    if (R_MRMS->MRCFREQ!=250 || R_MRMS->MREFREQ!=125) return;
    uint8_t tr=R_SYSTEM->TRCKCR;
    R_SYSTEM->TRCKCR=tr&0x7f;
    R_SYSTEM->TRCKCR=3;
    R_SYSTEM->TRCKCR=(tr&128)|3;
    /* ICLK, MRICLK, CPU1, PCLKE/D 250. PCLKA/C, BCLK, MRPCLK 125. PCLKB 62.5. */
    R_SYSTEM->SCKDIVCR=0x32233432UL;
    R_SYSTEM->SCKDIVCR2=0x2220;
    if (R_SYSTEM->SCKDIVCR!=0x32233432UL || R_SYSTEM->SCKDIVCR2!=0x2220) return;
    R_SYSTEM->SCKSCR=5;
    for (volatile unsigned i=0;i<30000;++i) __NOP();
    if (R_SYSTEM->SCKSCR_b.CKSEL!=5) return;
    SystemCoreClock=1000000000U;
    R_MRMS->MRCPFB=1;
    board_status.clock_stage=4;
}
