#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include "tusb.h"
#include "device/dcd.h"
#include <string.h>

volatile struct { uint32_t stage, mounted, echo_bytes, short_writes; } usb_result;

uint32_t tusb_time_millis_api(void) { return xTaskGetTickCount(); }
/* TinyUSB example VID/PID, for isolated development only. */
static const tusb_desc_device_t dev={
    .bLength=sizeof(tusb_desc_device_t),.bDescriptorType=TUSB_DESC_DEVICE,.bcdUSB=0x0200,
    .bDeviceClass=TUSB_CLASS_MISC,.bDeviceSubClass=MISC_SUBCLASS_COMMON,
    .bDeviceProtocol=MISC_PROTOCOL_IAD,.bMaxPacketSize0=64,
    .idVendor=0xcafe,.idProduct=0x4001,.bcdDevice=0x0100,
    .iManufacturer=1,.iProduct=2,.iSerialNumber=3,.bNumConfigurations=1
};
uint8_t const *tud_descriptor_device_cb(void) { return (uint8_t const *)&dev; }
static const uint8_t config[]={
    TUD_CONFIG_DESCRIPTOR(1,2,0,TUD_CONFIG_DESC_LEN+TUD_CDC_DESC_LEN,0,500),
    TUD_CDC_DESCRIPTOR(0,4,0x81,8,0x02,0x82,64)
};
uint8_t const *tud_descriptor_configuration_cb(uint8_t i) { return i?NULL:config; }
uint16_t const *tud_descriptor_string_cb(uint8_t i,uint16_t lang)
{
    (void)lang;
    static const char *const strings[]={"","DShanMCU","RA8T2 V1.0 USB test","RA8T2-DEV-01","MRC IMU"};
    static uint16_t text[33];
    if (i>=sizeof strings/sizeof strings[0]) return NULL;
    unsigned n=1;
    if (!i) text[1]=0x0409;
    else {
        n=strlen(strings[i]);
        if (n>32) return NULL;
        for (unsigned k=0;k<n;++k) text[k+1]=strings[i][k];
    }
    text[0]=(TUSB_DESC_STRING<<8)|(2*n+2);
    return text;
}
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
static uint8_t queue[16][60];
static volatile unsigned producer,consumer;
bool usb_send_imu(const uint8_t frame[60])
{
    if (!usb_result.mounted || producer-consumer>=16) return false;
    memcpy(queue[producer%16],frame,60);
    __DMB();
    ++producer;
    return true;
}
void usb_task(void *arg)
{
    (void)arg;
    usb_result.stage=1;
    R_SYSTEM->PRCR=0xa503;
    bool ready=usb_clock();
    R_SYSTEM->PRCR=0xa500;
    if (ready) {
        uint32_t mux=(19UL<<24)|R_PFS_PORT_PIN_PmnPFS_PMR_Msk;
        R_PMISC->PWPRS=0;
        R_PMISC->PWPRS=0x40;
        R_PFS->PORT[4].PIN[7].PmnPFS=mux;
        R_PFS->PORT[8].PIN[14].PmnPFS=mux;
        R_PFS->PORT[8].PIN[15].PmnPFS=mux;
        R_PMISC->PWPRS=0;
        R_PMISC->PWPRS=0x80;
        usb_result.stage=3;
        tusb_rhport_init_t init={.role=TUSB_ROLE_DEVICE,.speed=TUSB_SPEED_FULL};
        ready=tusb_init(0,&init);
    }
    if (!ready) for (;;) vTaskDelay(1000);
    usb_result.stage=4;
    for (;;) {
        dcd_int_handler(0);
        tud_task_ext(0,false);
        usb_result.mounted=tud_cdc_connected();
        if (!usb_result.mounted) consumer=producer;
        if (consumer!=producer && tud_cdc_write_available()>=60) {
            __DMB();
            unsigned sent=tud_cdc_write(queue[consumer%16],60);
            if (sent!=60) ++usb_result.short_writes;
            usb_result.echo_bytes+=sent;
            ++consumer;
            tud_cdc_write_flush();
        }
        vTaskDelay(1);
    }
}
