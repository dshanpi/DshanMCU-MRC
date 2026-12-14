#include "ipc.h"
#define REG(x) (*(volatile uint32_t *)(x))
static void tick(void)
{
    ++IPC->ticks;
    IPC->cycles=REG(0xe0001004);
}
static void fault(void)
{
    IPC->error=REG(0xe000ed28)|0x80000000U;
    for (;;) __asm volatile("nop");
}
void secondary(void)
{
    REG(0xe000ed08)=0x02040000;
    IPC->id=REG(0xe000ed00);
    REG(0xe000edfc)|=1U<<24;
    REG(0xe0001000)|=1;
    REG(0xe000e014)=250000-1;
    REG(0xe000e018)=0;
    REG(0xe000e010)=7;
    __asm volatile("cpsie i");
    for (;;) {
        uint32_t seq=IPC->request;
        if (IPC->ack!=seq) {
            __asm volatile("dmb":::"memory");
            uint32_t sum=0;
            for (unsigned i=0;i<3;++i) {
                int32_t x=IPC->mg[i];
                sum+=(uint32_t)(x*x);
            }
            IPC->magnitude2=sum;
            __asm volatile("dmb":::"memory");
            IPC->ack=seq;
        }
        __asm volatile("wfi");
    }
}
__attribute__((section(".vectors"),used))
const uintptr_t table[16]={
    0x22100000,(uintptr_t)secondary,[2 ... 14]=(uintptr_t)fault,[15]=(uintptr_t)tick
};
