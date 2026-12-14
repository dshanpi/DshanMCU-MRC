#include "board.h"
#include "FreeRTOS.h"
#include "task.h"

/* Probe the fitted parts before setting up OSPI or the EtherCAT controller. */
static uint8_t spi_byte(uint8_t tx)
{
    uint8_t rx = 0;
    for (unsigned i = 0; i < 8; ++i, tx <<= 1) {
        gpio_write(1,0,(tx & 0x80U) != 0);
        gpio_write(8,8,true);
        rx = (uint8_t)((rx << 1) | gpio_read(8,3));
        gpio_write(8,8,false);
    }
    return rx;
}
/* W25Q128 bench driver. Only the final 4 KiB of a positively identified blank
 * test sector may be exercised. No status-register writes or global erases. */
volatile struct {
    uint32_t signature, density, stage, status, tests, mismatch, restored;
} nor;
static void select_nor(bool active) { gpio_write(1,4,!active); }
static void nor_begin(uint8_t op,uint32_t a)
{
    select_nor(true);
    spi_byte(op);
    spi_byte(a>>16);spi_byte(a>>8);spi_byte(a);
}
static uint32_t read_word(void)
{
    uint32_t word=0;
    for (unsigned i=0;i<4;++i) word|=(uint32_t)spi_byte(0xff)<<(8*i);
    return word;
}
static uint32_t sfdp(uint32_t addr)
{
    nor_begin(0x5a,addr);spi_byte(0);
    uint32_t word=read_word();
    select_nor(false);
    return word;
}
static unsigned read_status(void)
{
    select_nor(true);spi_byte(5);
    unsigned s=spi_byte(0xff);
    select_nor(false);
    nor.status=s;
    return s;
}
static bool nor_wait(unsigned timeout)
{
    TickType_t t=xTaskGetTickCount();
    while (read_status()&1) {
        if (xTaskGetTickCount()-t>=timeout) return false;
        vTaskDelay(1);
    }
    return true;
}
static bool wren(void)
{
    if (read_status()&0x7d) return false;
    select_nor(true);spi_byte(6);select_nor(false);
    return (read_status()&3)==2;
}
static bool blank_sector(uint32_t a)
{
    nor_begin(3,a);
    bool empty=true;
    for (unsigned i=0;i<1024;++i) if (read_word()!=UINT32_MAX) empty=false;
    select_nor(false);
    return empty;
}
static void identify_nor(void)
{
    nor.signature=sfdp(0);
    uint32_t table=sfdp(12)&0xffffffU;
    if (nor.signature==0x50444653 && table<0xfffffc) {
        uint32_t bits=sfdp(table+4);
        if (bits<0x80000000UL) nor.density=(bits+1)/8;
    }
    read_status();
}
void nor_test(void)
{
    const uint32_t a=0xfff000;
    if (board_status.nor_jedec!=0xef4018 || nor.density!=0x1000000 || !nor_wait(20)) return;
    nor.stage=1;
    if (!blank_sector(a)) return;
    nor.stage=2;
    nor.restored=nor.tests=nor.mismatch=0;
    for (unsigned p=0;p<16;++p) {
        if (!wren()) break;
        nor_begin(0x02,a+p*256);
        for (unsigned i=0;i<256;++i) spi_byte((uint8_t)(i*73+p*29));
        select_nor(false);
        if (!nor_wait(20)) break;
        nor_begin(3,a+p*256);
        for (unsigned i=0;i<256;++i) {
            if (spi_byte(0xff)!=(uint8_t)(i*73+p*29)) ++nor.mismatch;
            ++nor.tests;
        }
        select_nor(false);
    }
    nor.stage=3;
    if (!nor_wait(1000) || !wren()) return;
    nor_begin(0x20,a);select_nor(false);
    if (!nor_wait(1500)) return;
    nor.restored=blank_sector(a);
    if (nor.restored && nor.tests==4096 && !nor.mismatch) nor.stage=4;
}
static void mdio_wait(void)
{
    for (volatile unsigned i=0; i<12; ++i) __NOP();
}
static void mdio_out(uint32_t value, unsigned bits)
{
    while (bits) {
        --bits;
        gpio_write(7,9,((value >> bits) & 1U) != 0);
        mdio_wait();
        gpio_write(7,8,true);
        mdio_wait();
        gpio_write(7,8,false);
    }
}
static bool mdio_bit(void)
{
    /* Sample at the end of MDC low, before the PHY shifts to the next bit. */
    mdio_wait();
    bool bit = gpio_read(7,9);
    gpio_write(7,8,true);
    mdio_wait();
    gpio_write(7,8,false);
    return bit;
}
static bool phy_read(unsigned phy, unsigned reg, uint16_t *value);
void phy_link_sample(void)
{
    for (unsigned i=0;i<2;++i) {
        uint16_t bmsr;
        if (board_status.phy_id[i] && phy_read(i+1,1,&bmsr) && phy_read(i+1,1,&bmsr))
            board_status.phy_bmsr[i]=bmsr;
    }
}
static bool phy_read(unsigned phy, unsigned reg, uint16_t *value)
{
    mdio_out(UINT32_MAX,32);   /* Clause 22 preamble */
    mdio_out(0x6,4);           /* ST=01, OP=10 */
    mdio_out(phy,5);
    mdio_out(reg,5);
    gpio_write(7,9,true);     /* release open-drain MDIO */
    (void)mdio_bit();
    bool ack = !mdio_bit();
    uint16_t data = 0;
    for (unsigned i=0; i<16; ++i) data = (uint16_t)((data<<1) | mdio_bit());
    (void)mdio_bit();
    *value = data;
    return ack;
}
void probe_memory_phy(void)
{
    const uint32_t out = R_PFS_PORT_PIN_PmnPFS_PDR_Msk;
    R_PMISC->PWPRS = 0;
    R_PMISC->PWPRS = 0x40;
    R_PFS->PORT[1].PIN[4].PmnPFS = out | 1U; /* Flash nCS */
    R_PFS->PORT[1].PIN[1].PmnPFS = out | 1U; /* nHOLD */
    R_PFS->PORT[1].PIN[3].PmnPFS = out | 1U; /* nWP */
    R_PFS->PORT[8].PIN[8].PmnPFS = out;      /* SCLK */
    R_PFS->PORT[1].PIN[0].PmnPFS = out;      /* DI */
    R_PFS->PORT[8].PIN[3].PmnPFS = 0;        /* DO */
    R_PFS->PORT[7].PIN[11].PmnPFS = out;     /* both PHY resets asserted */
    R_PFS->PORT[7].PIN[8].PmnPFS = out;
    R_PFS->PORT[7].PIN[9].PmnPFS = out | R_PFS_PORT_PIN_PmnPFS_NCODR_Msk | 1U;
    R_PMISC->PWPRS = 0;
    R_PMISC->PWPRS = 0x80;
    gpio_write(1,4,false);
    (void)spi_byte(0x9f);                    /* JEDEC ID only */
    uint32_t id = 0;
    for (unsigned i=0; i<3; ++i) id = (id<<8) | spi_byte(0xff);
    gpio_write(1,4,true);
    board_status.nor_jedec = id;
    identify_nor();
    vTaskDelay(pdMS_TO_TICKS(20));
    gpio_write(7,11,true);
    vTaskDelay(pdMS_TO_TICKS(100));
    for (unsigned phy=0; phy<32; ++phy) {
        uint16_t high,low,bmsr;
        if (!phy_read(phy,2,&high) || !phy_read(phy,3,&low) ||
            (high==0 && low==0) || (high==0xffff && low==0xffff)) continue;
        board_status.phy_responders |= 1UL << phy;
        if (phy==1 || phy==2) {
            board_status.phy_id[phy-1] = ((uint32_t)high << 16) | low;
            if (phy_read(phy,1,&bmsr) && phy_read(phy,1,&bmsr))
                board_status.phy_bmsr[phy-1] = bmsr;
        }
    }
}
