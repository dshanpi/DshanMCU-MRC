#include "board.h"
#include "boot.h"
#include "tusb.h"
#include "device/dcd.h"
#include <string.h>

extern uint32_t _stack_top, _sdata, _edata, _sidata, _sbss, _ebss;
volatile board_status_t board_status;
uint32_t SystemCoreClock;
volatile struct { uint32_t stage, received, expected, error, written; } usb_result;
#include "usb_hw.h"

void Reset_Handler(void);
void board_panic(uint32_t line)
{
    board_status.fault_line=line;
    board_status.cfsr=SCB->CFSR;
    board_status.hfsr=SCB->HFSR;
    for (;;) __NOP();
}
static void fault(void) { board_panic(__get_IPSR()); }
__attribute__((used,section(".vectors"),aligned(512)))
const uintptr_t vectors[112]={
    [0]=(uintptr_t)&_stack_top,[1]=(uintptr_t)Reset_Handler,[2 ... 111]=(uintptr_t)fault
};

static uint32_t ticks, previous;
uint32_t tusb_time_millis_api(void)
{
    uint32_t elapsed=(DWT->CYCCNT-previous)/100000U;
    previous+=elapsed*100000U;
    ticks+=elapsed;
    return ticks;
}
static void message(const char *s)
{
    if (!board_status.uart_ok) return;
    while (*s) {
        while (R_SCI_B2->FTSR_b.T>=16) __NOP();
        R_SCI_B2->TDR=(uint8_t)*s++;
    }
}
typedef struct { uint32_t magic,base,len,crc; } trailer_t;
#define META (APP-32U)
static uint8_t image[CAPACITY] __attribute__((aligned(32)));
static uint8_t seen[CAPACITY/256];
static uint32_t last_write;
static uint32_t crc32(const uint8_t *p,uint32_t n)
{
    uint32_t crc=UINT32_MAX;
    while (n--) {
        crc^=*p++;
        for (unsigned j=0;j<8;j++) crc=(crc>>1)^((crc&1)?0xedb88320U:0);
    }
    return ~crc;
}
static bool valid(const uint8_t *p, const trailer_t *tag)
{
    if (tag->magic!=0x3143524dU || tag->base!=APP ||
        tag->len<8 || tag->len>CAPACITY-sizeof(*tag)) return false;
    uint32_t vector[2];
    memcpy(vector,p,8);
    return !(vector[0]&7U) && vector[0]>0x22000000 && vector[0]<=0x22080000 &&
        (vector[1]&1) && vector[1]>APP && vector[1]-1<APP+tag->len &&
        crc32(p,tag->len)==tag->crc;
}
static bool app_ok(void)
{
    return valid((const uint8_t *)APP,(const trailer_t *)META);
}
static void jump(void)
{
    SCB->VTOR=APP;
    __DSB(); __ISB();
    __asm volatile("msr msp, %0\n bx %1"::"r"(*(uint32_t *)APP),"r"(*(uint32_t *)(APP+4)):"memory");
    __builtin_unreachable();
}

/* R01UH1067, 58. Normal programming, aligned complete lines, secure alias.
 * Execute with interrupts masked from SRAM. No option or lock data is written. */
__attribute__((section(".ramfunc.program"),noinline))
static bool program(uint32_t address,const uint8_t *src,uint32_t length)
{
    if (address<META || address>=APP+CAPACITY || length>APP+CAPACITY-address ||
        (address&31) || (length&31)) return false;
    R_MRMS->MRCPC1=0x6801;
    bool ok=(R_MRMS->MRCPC1&1)!=0;
    while (ok && length) {
        volatile uint32_t *dst=(volatile uint32_t *)address;
        const uint32_t *data=(const uint32_t *)src;
        if ((R_MRMS->MRCPS&0xe3)!=0x20) { ok=false; break; }
        for (unsigned i=0;i<8;i++) dst[i]=data[i];
        __DMB(); __DSB(); __ISB();
        unsigned spins=1000000;
        while ((R_MRMS->MRCPS&0xe0)!=0x20 && --spins) __NOP();
        if (!spins || (R_MRMS->MRCPS&3)) ok=false;
        for (unsigned i=0;i<8;i++) if (dst[i]!=data[i]) ok=false;
        address+=32;
        src+=32;
        length-=32;
        if (ok) usb_result.written+=32;
    }
    R_MRMS->MRCPC1=0x6800;
    __DSB(); __ISB();
    return ok;
}
static bool install(void)
{
    uint32_t bytes=usb_result.expected*256U;
    uint32_t meta[8]={0};
    trailer_t tag;
    memcpy(&tag,image+bytes-sizeof(tag),sizeof(tag));
    if (tag.len>bytes-sizeof(tag) || tag.len+sizeof(tag)+255<bytes || !valid(image,&tag)) {
        usb_result.error=3;
        return false;
    }
    usb_result.stage=6;
    R_MRMS->MRCPFB=0;
    (void)R_MRMS->MRCPFB; (void)R_MRMS->MRCPFB; (void)R_MRMS->MRCPFB;
    if (!program(META,(uint8_t *)meta,32) || !program(APP,image,bytes)) {
        usb_result.error=4;
        return false;
    }
    memcpy(meta,&tag,sizeof(tag));
    if (!program(META,(uint8_t *)meta,32) || !app_ok()) {
        usb_result.error=5;
        return false;
    }
    return true;
}
void receive_block(const uint8_t *p)
{
    uint32_t h[8],end;
    memcpy(h,p,32);
    memcpy(&end,p+508,4);
    if (h[0]!=0x0a324655 || h[1]!=0x9e5d5157 || end!=0x0ab16f30) return;
    if (usb_result.error || usb_result.stage>5) return;
    if (h[2] || h[4]!=256 || h[6]>sizeof(seen) || h[5]>=h[6] ||
        h[3]!=APP+h[5]*256 || h[7]!=h[6]*256 ||
        (usb_result.expected && usb_result.expected!=h[6])) {
        usb_result.error=1;
        return;
    }
    uint8_t *dst=image+h[5]*256;
    usb_result.expected=h[6];
    if (seen[h[5]]) {
        if (memcmp(dst,p+32,256)) usb_result.error=2;
        return;
    }
    memcpy(dst,p+32,256);
    seen[h[5]]=1;
    ++usb_result.received;
    usb_result.stage=5;
    last_write=tusb_time_millis_api();
}
void Reset_Handler(void)
{
    __disable_irq();
    SCB->VTOR=(uintptr_t)vectors;
    const uint32_t *src=&_sidata;
    for (uint32_t *p=&_sdata;p<&_edata;) *p++=*src++;
    for (uint32_t *p=&_sbss;p<&_ebss;) *p++=0;
    board_status.boot_stage=1;
    board_status.cpuid=SCB->CPUID;
    if (gpio_read(7,7) && app_ok()) jump();
    board_init();
    message("MRC UF2 loader v1\r\n");
    CoreDebug->DEMCR|=CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL|=DWT_CTRL_CYCCNTENA_Msk;
    previous=DWT->CYCCNT;
    disk_init();
    R_SYSTEM->PRCR=0xa503;
    bool ready=usb_clock();
    R_SYSTEM->PRCR=0xa500;
    if (!ready) board_panic(__LINE__);
    usb_select_pins();
    tusb_rhport_init_t init={.role=TUSB_ROLE_DEVICE,.speed=TUSB_SPEED_FULL};
    if (!tusb_init(0,&init)) board_panic(__LINE__);
    board_status.boot_stage=usb_result.stage=4;
    for (;;) {
        dcd_int_handler(0);
        tud_task_ext(0,false);
        uint32_t now=tusb_time_millis_api();
        gpio_write(9,10,(now/(usb_result.error?90:450))&1);
        if (!usb_result.error && usb_result.expected && usb_result.received==usb_result.expected &&
            now-last_write>650) {
            if (install()) {
                usb_result.stage=7;
                message("UF2 MRAM verified, reboot\r\n");
                tud_disconnect();
                uint32_t t=tusb_time_millis_api();
                while (tusb_time_millis_api()-t<200) __NOP();
                NVIC_SystemReset();
            }
        }
        if (usb_result.error && usb_result.stage!=8) {
            usb_result.stage=8;
            message("UF2 error, reset to retry\r\n");
        }
    }
}
