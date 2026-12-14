#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>

static R_CANFD_Type *const ctrl[]={R_CANFD0,R_CANFD1};
static bool wait_reg(volatile const uint32_t *reg, uint32_t mask, uint32_t value)
{
    TickType_t start=xTaskGetTickCount();
    while ((*reg&mask)!=value)
        if (xTaskGetTickCount()-start>=20) return false;
    return true;
}
static bool init_channel(unsigned ch)
{
    R_CANFD_Type *c=ctrl[ch];
    buses.can_step[ch]=1;
    if (!wait_reg(&c->CFDGSTS,8,0)) return false;
    c->CFDGCTR=1;
    buses.can_step[ch]=2;
    if (!wait_reg(&c->CFDGSTS,7,1)) return false;
    c->CFDGCFG=0; /* CANFDCLK */
    c->CFDGAFLCFG0=1UL<<16;
    c->CFDGFDCFG=0;
    c->CFDRFCC[0]=0x170; /* four entries, 64 B */
    c->CFDGAFLECTR=0x100;
    c->CFDGAFL[0].ID=0;
    c->CFDGAFL[0].M=0;
    c->CFDGAFL[0].P0=0;
    c->CFDGAFL[0].P1=1;
    c->CFDGAFLECTR=0;
    c->CFDC[0].CTR=1;
    buses.can_step[ch]=3;
    if (!wait_reg(&c->CFDC[0].STS,7,1)) return false;
    /* 40 MHz / (2 * (1+31+8)) -> 500 kbit/s, sample at 80%.
     * 40 MHz / (1 * (1+15+4)) -> 2 Mbit/s, sample at 80%. */
    c->CFDC[0].NCFG=1U|(3U<<10)|(30U<<17)|(7U<<25);
    c->CFDC2[0].DCFG=(14U<<8)|(3U<<16)|(3U<<24);
    c->CFDC2[0].FDCFG=R_CANFD_CFDC2_FDCFG_ESIC_Msk|1U;
    c->CFDGCTR=0;
    buses.can_step[ch]=4;
    if (!wait_reg(&c->CFDGSTS,7,0)) return false;
    c->CFDRFCC[0]|=1;
    buses.can_step[ch]=5;
    return true;
}
static bool mode(unsigned ch, unsigned test)
{
    R_CANFD_Type *c=ctrl[ch];
    c->CFDC[0].CTR=(c->CFDC[0].CTR&~7U)|2;
    buses.can_step[ch]=6;
    if (!wait_reg(&c->CFDC[0].STS,7,2)) return false;
    c->CFDC[0].CTR=(test<<24)|2U;
    if (((c->CFDC[0].CTR>>24)&7)!=test) return false;
    c->CFDC[0].ERFL=0;
    c->CFDC[0].CTR=test<<24;
    buses.can_step[ch]=7;
    if (!wait_reg(&c->CFDC[0].STS,7,0)) return false;
    for (unsigned n=0; n<4 && !(c->CFDRFSTS[0]&1); ++n) c->CFDRFPCTR[0]=0xff;
    buses.can_step[ch]=8;
    return true;
}
static bool exchange(unsigned src,unsigned dst,uint32_t id,const uint8_t *bytes,unsigned size,uint8_t *out)
{
    R_CANFD_Type *tx=ctrl[src],*rx=ctrl[dst];
    bool fd=size==64;
    if (size>8 && !fd) return false;
    uint32_t dlc=fd?15:size;
    if (tx->CFDTMSTS[0]&8) return false;
    tx->CFDTMSTS[0]=0;
    tx->CFDTM[0].ID=id;
    tx->CFDTM[0].PTR=dlc<<28;
    tx->CFDTM[0].FDCTR=fd?6:0;
    for (unsigned i=0;i<size;++i) tx->CFDTM[0].DF[i]=bytes[i];
    buses.can_step[src]=9;
    tx->CFDTMC[0]=5; /* one-shot */
    TickType_t start=xTaskGetTickCount();
    while (!(tx->CFDTMSTS[0]&6)) {
        if (xTaskGetTickCount()-start>20) { tx->CFDTMC[0]=2; return false; }
    }
    if ((tx->CFDTMSTS[0]&6)!=4) return false;
    buses.can_step[src]=10;
    if (!wait_reg(&rx->CFDRFSTS[0],1,0)) return false;
    buses.can_step[src]=11;
    bool good=(rx->CFDRF[0].ID==id && (rx->CFDRF[0].PTR>>28)==dlc &&
               (rx->CFDRF[0].FDSTS&6)==(fd?6U:0U) && !(rx->CFDRFSTS[0]&4));
    for (unsigned i=0;i<size;++i) out[i]=rx->CFDRF[0].DF[i];
    rx->CFDRFPCTR[0]=0xff;
    if (!good || memcmp(bytes,out,size)) return false;
    buses.can_step[src]=12;
    return true;
}
static unsigned pattern_test(unsigned src,unsigned dst)
{
    uint8_t data[64],received[64];
    unsigned mask=0;
    for (unsigned k=0;k<2;++k) {
        for (unsigned n=0;n<16;++n) {
            for (unsigned j=0;j<64;++j) data[j]=n+j*37+src*51;
            if (!exchange(src,dst,0x450+src+k*2,data,k?64:8,received)) return mask;
        }
        mask|=1U<<k;
    }
    return mask;
}
/* Isolated two-port CiA 301 bench. CAN0 is the manager, CAN1 is node 2.
 * Small expedited object dictionary. No actuators are mapped into PDOs. */
typedef struct {
    uint8_t state;
    uint32_t loop_value;
    uint16_t heartbeat_ms;
} node_t;

static void put32(uint8_t *p,uint32_t v)
{
    for (unsigned i=0;i<4;++i) p[i]=(uint8_t)(v>>(8*i));
}
static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static void sdo(node_t *node,const uint8_t request[8],uint8_t response[8])
{
    uint16_t idx=request[1]|((uint16_t)request[2]<<8);
    uint32_t abort=0;
    memset(response,0,8);
    memcpy(response+1,request+1,3);
    if (request[3]!=0) abort=0x06090011;
    else if (request[0]==0x40) {
        switch (idx) {
        case 0x1000: response[0]=0x43;break; /* generic device */
        case 0x1001: response[0]=0x4f;break; /* error register */
        case 0x1017: response[0]=0x4b;put32(response+4,node->heartbeat_ms);break;
        case 0x2000: response[0]=0x43;put32(response+4,node->loop_value);break;
        default:abort=0x06020000;
        }
    } else if (request[0]==0x23 || request[0]==0x2b) {
        response[0]=0x60;
        if (idx==0x2000 && request[0]==0x23) node->loop_value=get32(request+4);
        else if (idx==0x1017 && request[0]==0x2b) node->heartbeat_ms=(uint16_t)get32(request+4);
        else if (idx==0x1000 || idx==0x1001) abort=0x06010002;
        else if (idx==0x1017 || idx==0x2000) abort=0x06070010;
        else abort=0x06020000;
    } else abort=0x05040001;
    if (abort) { response[0]=0x80;put32(response+4,abort); }
}
static bool nmt(node_t *node,uint8_t cmd)
{
    uint8_t request[]={cmd,2},msg[2],beat;
    if (!exchange(0,1,0,request,2,msg) || msg[1]!=2) return false;
    switch (msg[0]) {
    case 1:node->state=5;break;
    case 2:node->state=4;break;
    case 128:node->state=127;break;
    default:return false;
    }
    if (node->heartbeat_ms==0) return false;
    vTaskDelay(pdMS_TO_TICKS(node->heartbeat_ms));
    return exchange(1,0,0x702,&node->state,1,&beat) && beat==node->state;
}
static bool sdo_test(node_t *node, uint8_t op, uint16_t idx, uint32_t value, uint8_t expected)
{
    uint8_t tx[8]={op,idx&255U,idx>>8,0},req[8],reply[8],rx[8];
    if (op!=0x40) put32(tx+4,value);
    if (node->state==4 || !exchange(0,1,0x602,tx,8,req)) return false;
    sdo(node,req,reply);
    return exchange(1,0,0x582,reply,8,rx) && rx[0]==expected && !memcmp(rx+1,tx+1,3)
        && (expected==0x60 || get32(rx+4)==value);
}
static unsigned canopen_test(void)
{
    node_t node={.heartbeat_ms=25};
    uint8_t msg[8],rx[8];
    if (!exchange(1,0,0x702,&node.state,1,rx) || rx[0]!=0) return 0;
    if (!nmt(&node,128) || node.state!=127) return 1;
    if (!sdo_test(&node,0x40,0x1000,0,0x43) || !sdo_test(&node,0x40,0x1001,0,0x4f) ||
        !sdo_test(&node,0x2b,0x1017,20,0x60) || !sdo_test(&node,0x40,0x1017,20,0x4b) ||
        !sdo_test(&node,0x23,0x2000,0x8a55aaaa,0x60) ||
        !sdo_test(&node,0x40,0x2000,0x8a55aaaa,0x43) ||
        !sdo_test(&node,0x40,0x2222,0x06020000,0x80)) return 3;
    if (!nmt(&node,1) || node.state!=5) return 7;
    put32(msg,0xcafefeed);
    if (!exchange(0,1,0x202,msg,4,rx)) return 15;
    node.loop_value=get32(rx);
    put32(msg,node.loop_value);
    if (!exchange(1,0,0x182,msg,4,rx) || get32(rx)!=0xcafefeed) return 15;
    if (!nmt(&node,2) || node.state!=4 || !nmt(&node,128) || node.state!=127) return 31;
    return 63;
}
static void record(void)
{
    for (unsigned i=0;i<2;++i) {
        buses.can_error[i]=ctrl[i]->CFDC[0].ERFL&0xffff;
        buses.can_status[i]=ctrl[i]->CFDC[0].STS;
    }
}
/* Isolated J1 fixture only. Check both transceivers' receive pins with short
 * dominant pulses before enabling normal mode. Restore pin mux on exit. */
volatile uint32_t can_levels[6];
static void check_levels(void)
{
    const unsigned pins[]={1,2,14,15};
    uint32_t saved[4];
    taskENTER_CRITICAL();
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x40;
    for (unsigned i=0;i<4;++i) {
        saved[i]=R_PFS->PORT[4].PIN[pins[i]].PmnPFS&~2U;
        R_PFS->PORT[4].PIN[pins[i]].PmnPFS=(i==0 || i==3)?5U:0;
    }
    for (unsigned i=0;i<2;++i) {
        unsigned pin=i?15:1;
        for (volatile unsigned j=0;j<120;++j) __NOP();
        can_levels[3*i]=R_PORT4->PCNTR2&0xc006;
        gpio_write(4,pin,false);
        for (volatile unsigned j=0;j<30;++j) __NOP();
        can_levels[3*i+1]=R_PORT4->PCNTR2&0xc006;
        gpio_write(4,pin,true);
        for (volatile unsigned j=0;j<30;++j) __NOP();
        can_levels[3*i+2]=R_PORT4->PCNTR2&0xc006;
    }
    for (unsigned i=0;i<4;++i) R_PFS->PORT[4].PIN[pins[i]].PmnPFS=saved[i];
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x80;
    taskEXIT_CRITICAL();
}
void can_test(unsigned cmd)
{
    if (cmd==7) {check_levels();return;}
    if (cmd==2) {
        buses.canopen=0;
        buses.can_wire=0;
        if (!mode(0,0) || !mode(1,0)) { record(); return; }
        vTaskDelay(2);
        buses.can_wire=pattern_test(0,1);
        if (buses.can_wire==3) buses.can_wire|=pattern_test(1,0)<<2;
        if (buses.can_wire==15) buses.canopen=canopen_test();
    } else {
        for (unsigned i=0;i<2;++i) {
            unsigned other=i^1U;
            ctrl[other]->CFDC[0].CTR=(ctrl[other]->CFDC[0].CTR&~7U)|2U;
            buses.can_phy[i]=0;
            if (!wait_reg(&ctrl[other]->CFDC[0].STS,7,2) || !mode(i,5)) break;
            vTaskDelay(2);
            buses.can_phy[i]=pattern_test(i,i);
        }
    }
    record();
    for (unsigned i=0;i<2;++i)
        ctrl[i]->CFDC[0].CTR=(ctrl[i]->CFDC[0].CTR&~7U)|2U;
}
void can_init_test(void)
{
    R_SYSTEM->PRCR=0xa503;
    R_SYSTEM->CANFDCKCR|=0x40;
    unsigned n=0;
    while (!(R_SYSTEM->CANFDCKCR&128)) if (++n>100000) goto out;
    R_SYSTEM->CANFDCKDIVCR=4; /* PLL1R / 8 */
    R_SYSTEM->CANFDCKCR=0xc8;
    R_SYSTEM->CANFDCKCR=8;
    n=0;
    while ((R_SYSTEM->CANFDCKCR&0x8f)!=8) if (++n>100000) goto out;
    R_MSTP->MSTPCRC&=~(3UL<<26);
    (void)R_MSTP->MSTPCRC;
    R_SYSTEM->PRCR=0xa500;
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x40;
    const unsigned pins[]={1,2,14,15};
    for (unsigned i=0;i<4;++i)
        R_PFS->PORT[4].PIN[pins[i]].PmnPFS=(16UL<<24)|R_PFS_PORT_PIN_PmnPFS_PMR_Msk;
    R_PMISC->PWPRS=0;
    R_PMISC->PWPRS=0x80;
    for (unsigned i=0;i<2;++i) {
        if (init_channel(i) && mode(i,7)) {
            vTaskDelay(2);
            buses.can_loop[i]=pattern_test(i,i);
        }
    }
    record();
out:
    R_SYSTEM->PRCR=0xa500;
}
