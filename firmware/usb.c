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
    static const char *const strings[]={"","DShanMCU","RA8T2 V1.0 USB test","RA8T2-DEV-01","CDC echo"};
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
#include "usb_hw.h"
void usb_task(void *arg)
{
    (void)arg;
    usb_result.stage=1;
    R_SYSTEM->PRCR=0xa503;
    bool ready=usb_clock();
    R_SYSTEM->PRCR=0xa500;
    if (ready) {
        usb_select_pins();
        usb_result.stage=3;
        tusb_rhport_init_t init={.role=TUSB_ROLE_DEVICE,.speed=TUSB_SPEED_FULL};
        ready=tusb_init(0,&init);
    }
    if (!ready) for (;;) vTaskDelay(1000);
    usb_result.stage=4;
    for (;;) {
        dcd_int_handler(0);
        tud_task_ext(0,false);
        usb_result.mounted=tud_mounted();
        if (tud_cdc_available() && tud_cdc_write_available()>=64) {
            uint8_t packet[64];
            unsigned n=tud_cdc_read(packet,sizeof packet);
            unsigned sent=tud_cdc_write(packet,n);
            if (sent!=n) ++usb_result.short_writes;
            usb_result.echo_bytes+=sent;
            tud_cdc_write_flush();
        }
        vTaskDelay(1);
    }
}
