#include "board.h"
#include "boot.h"
#include "tusb.h"
#include <string.h>

static const tusb_desc_device_t device={
    .bLength=sizeof(tusb_desc_device_t),.bDescriptorType=TUSB_DESC_DEVICE,.bcdUSB=0x0200,
    .bMaxPacketSize0=64,.idVendor=0xcafe,.idProduct=0x4002,.bcdDevice=0x0100,
    .iManufacturer=1,.iProduct=2,.iSerialNumber=3,.bNumConfigurations=1
};
const uint8_t *tud_descriptor_device_cb(void) { return (const uint8_t *)&device; }
static const uint8_t config[]={
    TUD_CONFIG_DESCRIPTOR(1,1,0,TUD_CONFIG_DESC_LEN+TUD_MSC_DESC_LEN,0,500),
    TUD_MSC_DESCRIPTOR(0,0,0x01,0x81,64)
};
const uint8_t *tud_descriptor_configuration_cb(uint8_t i) { return i?NULL:config; }
const uint16_t *tud_descriptor_string_cb(uint8_t i,uint16_t lang)
{
    (void)lang;
    static const char *const names[]={"","DShanMCU","MRC UF2 loader","MRC-BOOT-01"};
    static uint16_t buf[32];
    if (i>3) return NULL;
    int n=i?(int)strlen(names[i]):1;
    if (!i) buf[1]=0x409;
    else for (int j=0;j<n;j++) buf[j+1]=names[i][j];
    buf[0]=(TUSB_DESC_STRING<<8)|(2+2*n);
    return buf;
}
/* FAT16 superfloppy. Only metadata and INFO_UF2.TXT are retained in memory. */
#define SECTORS 8192
#define ROOT 65
#define DATA 69
#define LABEL "MRCBOOT    "
static uint8_t disk[DATA+1][512] __attribute__((aligned(4)));
static const char info[]="UF2 Bootloader v1.0\r\nModel: DShanMCU MRC V1.0\r\nBoard-ID: MRC-RA8T2-V10\r\nUse uf2/pack.py and application address 0x02010000.\r\n";
void disk_init(void)
{
    uint8_t *b=disk[0];
    memcpy(b,"\xeb\x3c\x90MSDOS5.0",11);
    b[12]=2; b[13]=1; b[14]=1; b[16]=2; b[17]=64;
    b[20]=SECTORS>>8; b[21]=0xf8; b[22]=32; b[24]=32; b[26]=64;
    b[36]=0x80; b[38]=0x29;
    memcpy(b+39,"MRC1" LABEL "FAT16   ",23);
    b[510]=0x55; b[511]=0xaa;
    for (int i=1;i<=33;i+=32) memcpy(disk[i],"\xf8\xff\xff\xff\xff\xff",6);
    b=disk[ROOT];
    memcpy(b,LABEL,11);
    b[11]=8;
    b+=32;
    memcpy(b,"INFO_UF2TXT",11);
    b[11]=0x21; b[26]=2; b[28]=sizeof(info)-1;
    memcpy(disk[DATA],info,sizeof(info)-1);
}
void tud_msc_inquiry_cb(uint8_t lun,uint8_t v[8],uint8_t p[16],uint8_t r[4])
{
    (void)lun;
    memcpy(v,"DShanMCU",8); memcpy(p,"RA8T2 UF2       ",16); memcpy(r,"1.00",4);
}
bool tud_msc_test_unit_ready_cb(uint8_t lun) { return lun==0; }
void tud_msc_capacity_cb(uint8_t lun,uint32_t *count,uint16_t *size)
{
    (void)lun; *count=SECTORS; *size=512;
}
bool tud_msc_start_stop_cb(uint8_t lun,uint8_t power,bool start,bool eject)
{
    (void)lun; (void)power; (void)start; (void)eject; return true;
}
int32_t tud_msc_read10_cb(uint8_t lun,uint32_t lba,uint32_t off,void *buf,uint32_t n)
{
    if (lun || lba>=SECTORS || off>=512 || n>512-off) return -1;
    if (lba<=DATA) memcpy(buf,disk[lba]+off,n);
    else memset(buf,0,n);
    return (int32_t)n;
}
int32_t tud_msc_write10_cb(uint8_t lun,uint32_t lba,uint32_t off,uint8_t *buf,uint32_t n)
{
    if (lun || lba>=SECTORS || off>=512 || n>512-off) return -1;
    if (lba<DATA) memcpy(disk[lba]+off,buf,n);
    else if (n==512) receive_block(buf);
    else return -1;
    return (int32_t)n;
}
int32_t tud_msc_scsi_cb(uint8_t lun,uint8_t const cmd[16],void *buf,uint16_t n)
{
    (void)buf; (void)n;
    if (cmd[0]==0x35) return 0;
    tud_msc_set_sense(lun,SCSI_SENSE_ILLEGAL_REQUEST,0x20,0);
    return -1;
}
