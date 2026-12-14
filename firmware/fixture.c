#include "board.h"
#include "FreeRTOS.h"
#include "task.h"

/* Write one request through GDB with the relevant fixture fitted. */
enum fixture_test {
    FIXTURE_IDLE, FIXTURE_BUZZER, FIXTURE_SERVO, FIXTURE_ULTRASOUND,
    FIXTURE_MOTOR1, FIXTURE_MOTOR2, FIXTURE_MOTOR3, FIXTURE_MOTOR4
};
volatile enum fixture_test fixture_request;
void fixture_beep(void)
{
    if (fixture_request == FIXTURE_IDLE) fixture_request = FIXTURE_BUZZER;
}
struct fixture_result {
    uint32_t request, complete, echo_us, error;
    uint32_t period[2], high[2], direction[2];
};
volatile struct fixture_result fixture_result;

typedef struct { uint8_t port, pin; } pin_t;
typedef struct { pin_t pwm, in1, in2, standby; } motor_t;
static const motor_t motors[] = {
    {{5,12},{4,0},{4,11},{2,3}},      /* J11 */
    {{1,2},{5,15},{4,13},{2,3}},      /* J10 */
    {{2,5},{3,3},{13,7},{13,4}},      /* J9  */
    {{9,15},{2,4},{13,3},{13,4}}      /* J12 */
};
static void drive(pin_t pin, bool high) { gpio_write(pin.port,pin.pin,high); }
static void output_low(pin_t pin)
{
    R_PFS->PORT[pin.port].PIN[pin.pin].PmnPFS = R_PFS_PORT_PIN_PmnPFS_PDR_Msk;
}
static void unlock_pins(bool enable)
{
    R_PMISC->PWPRS = 0;
    R_PMISC->PWPRS = enable ? 0x40 : 0x80;
}
static void pulse(pin_t pin, uint32_t usec)
{
    uint32_t cycles = (SystemCoreClock / 1000U) * usec / 1000U;
    drive(pin,true);
    const uint32_t start = DWT->CYCCNT;
    while ((uint32_t)(DWT->CYCCNT-start) < cycles) __NOP();
    drive(pin,false);
}
static bool timer_ready(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    uint32_t start = DWT->CYCCNT;
    for (unsigned i=0; i<64; ++i) __NOP();
    return DWT->CYCCNT != start;
}
static bool wait_echo(bool high, uint32_t *stamp)
{
    uint32_t start = DWT->CYCCNT;
    while (gpio_read(6,5) != high) {
        if ((uint32_t)(DWT->CYCCNT-start) >= (SystemCoreClock/100U)*3U) return false;
    }
    *stamp = DWT->CYCCNT;
    return true;
}
static void ultrasonic(void)
{
    pin_t trig = {6,4};
    unlock_pins(true);
    output_low(trig);
    R_PFS->PORT[6].PIN[5].PmnPFS = 0;
    unlock_pins(false);
    if (gpio_read(6,5)) { fixture_result.error=2; return; }
    pulse(trig,12);
    uint32_t rise,fall;
    if (!wait_echo(true,&rise) || !wait_echo(false,&fall)) { fixture_result.error=3; return; }
    fixture_result.echo_us = (uint32_t)(((uint64_t)(fall-rise)*1000000U)/SystemCoreClock);
}
static R_GPT0_Type *const encoders[]={R_GPT13,R_GPT3,R_GPT10,R_GPT11};
static R_GPT0_Type *const timers[]={R_GPT0,R_GPT2,R_GPT4,R_GPT5,R_GPT6};
static const pin_t encpins[]={{8,4},{5,13},{9,12},{9,11},{1,9},{1,8},{9,3},{9,4}};
volatile uint32_t encoder_count[4], gpt_ready;
static void mux_gpt(pin_t pin)
{
    R_PFS->PORT[pin.port].PIN[pin.pin].PmnPFS=(3UL<<24)|R_PFS_PORT_PIN_PmnPFS_PMR_Msk;
}
void fixture_init(void)
{
    if (SystemCoreClock!=100000000U) return;
    R_SYSTEM->PRCR=0xa503;
    R_GPT_GTCLK->GTCLKCR=0;
    R_SYSTEM->GPTCKCR|=0x40;
    for (unsigned i=0;i<50000 && !(R_SYSTEM->GPTCKCR&128);++i) __NOP();
    if (!(R_SYSTEM->GPTCKCR&128)) goto done;
    R_SYSTEM->GPTCKDIVCR=0;
    R_SYSTEM->GPTCKCR=0xc5;
    R_SYSTEM->GPTCKCR=5;
    for (unsigned i=0;i<50000 && (R_SYSTEM->GPTCKCR&128);++i) __NOP();
    if (R_SYSTEM->GPTCKCR!=5) goto done;
    R_MSTP->MSTPCRE&=~0xb8340000UL;
    (void)R_MSTP->MSTPCRE;
    unlock_pins(true);
    for (unsigned i=0;i<4;++i) {
        output_low(motors[i].pwm);
        output_low(motors[i].in1);
        output_low(motors[i].in2);
        mux_gpt(encpins[i*2]);
        mux_gpt(encpins[i*2+1]);
        R_GPT0_Type *g=encoders[i];
        g->GTWP=0xa500;
        g->GTCR=0;
        g->GTPR=UINT32_MAX;
        g->GTUPSR=0x6900;
        g->GTDNSR=0x9600;
        g->GTCNT=0;
        g->GTCR=1;
        if (g->GTUPSR==0x6900 && g->GTDNSR==0x9600 && (g->GTCR&1)) gpt_ready|=1U<<i;
    }
    unlock_pins(false);
done:
    R_SYSTEM->PRCR=0xa500;
}
static bool edge(pin_t pin,bool high,uint32_t *stamp)
{
    uint32_t start=DWT->CYCCNT;
    while (gpio_read(pin.port,pin.pin)!=high) {
        if (DWT->CYCCNT-start>3000000U) return false;
    }
    *stamp=DWT->CYCCNT;
    return true;
}
/* Dry run only. Neither bridge is enabled, even during the direction test. */
static void check_pwm(unsigned index)
{
    if (gpt_ready!=15) { fixture_result.error=5; return; }
    bool servo=index==4;
    const motor_t *m=servo?NULL:&motors[index];
    pin_t pin=servo?(pin_t){6,1}:m->pwm;
    unsigned b=index==1;
    R_GPT0_Type *g=timers[index];
    uint32_t period=servo?2000000:5000;
    for (unsigned dir=0;dir<(servo?1U:2U);++dir) {
        uint32_t high=servo?150000:(dir?2500:1250);
        if (m) {
            drive(m->standby,false);
            drive(dir?m->in2:m->in1,true);
        }
        g->GTWP=0xa500;
        g->GTCR=0;
        g->GTUDDTYC=3;
        g->GTUDDTYC=1;
        g->GTCNT=0;
        g->GTPR=period-1;
        g->GTCCR[b]=high-1;
        g->GTIOR=0x119U<<(16*b);
        unlock_pins(true);
        mux_gpt(pin);
        unlock_pins(false);
        g->GTCR=1;
        if (m) {
            fixture_result.direction[dir]=gpio_read(m->in1.port,m->in1.pin)|
                (gpio_read(m->in2.port,m->in2.pin)<<1)|(gpio_read(m->standby.port,m->standby.pin)<<2);
            if (fixture_result.direction[dir]!=(1U<<dir)) fixture_result.error=6;
        }
        bool ok=false;
        for (unsigned attempt=0;attempt<6 && !ok;++attempt) {
            uint32_t a,c,d;
            if (!edge(pin,false,&a)||!edge(pin,true,&a)||!edge(pin,false,&c)||!edge(pin,true,&d)) break;
            fixture_result.period[dir]=d-a;
            fixture_result.high[dir]=c-a;
            uint32_t tol=servo?4000:250;
            ok=d-a+tol-period<=2*tol && c-a+tol-high<=2*tol;
        }
        g->GTCR=0;
        g->GTIOR=0;
        unlock_pins(true);
        output_low(pin);
        unlock_pins(false);
        if (m) { drive(m->in1,false); drive(m->in2,false); }
        if (!ok) fixture_result.error=7;
    }
}
void fixture_poll(void)
{
    if (gpt_ready==15) for (unsigned i=0;i<4;++i) encoder_count[i]=encoders[i]->GTCNT;
    enum fixture_test request = fixture_request;
    if (request == FIXTURE_IDLE) return;
    fixture_request = FIXTURE_IDLE;
    fixture_result = (struct fixture_result){.request=request};
    if (!timer_ready()) fixture_result.error = 1;
    else if (request >= FIXTURE_MOTOR1 && request <= FIXTURE_MOTOR4)
        check_pwm(request-FIXTURE_MOTOR1);
    else if (request == FIXTURE_ULTRASOUND) ultrasonic();
    else if (request == FIXTURE_SERVO) check_pwm(4);
    else if (request == FIXTURE_BUZZER) {
        pin_t buzzer={10,7};
        for (unsigned i=0; i<100; ++i) {
            pulse(buzzer,250);
            uint32_t start=DWT->CYCCNT;
            while ((uint32_t)(DWT->CYCCNT-start) < SystemCoreClock/4000U) __NOP();
        }
    } else fixture_result.error=4;
    fixture_result.complete=1;
}
