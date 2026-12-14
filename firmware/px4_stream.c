#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>
#include <stdio.h>

/* M8I2 payload description in ports/px4. Numbers are little endian. */
extern bool px4_delta(const int32_t *,const int32_t *,uint32_t,float *);
static uint16_t checksum(const uint8_t *p,unsigned n)
{
    uint16_t crc=0xffff;
    while (n--) {
        crc^=(uint16_t)*p++<<8;
        for (unsigned i=0;i<8;i++) crc=(crc&0x8000)?(crc<<1)^0x1021:crc<<1;
    }
    return crc;
}
void px4_stream(void)
{
    uint8_t buf[60]={'M','8','I','2'};
    board_status.boot_stage=4;
    if (!board_status.imu_ok || board_status.imu_selftest!=0x3f || !board_status.uart_ok) {
        static const uint8_t error[]="MRC IMU or UART self-test failed\r\n";
        if (board_status.uart_ok) uart_write(error,sizeof error-1);
        for (;;) vTaskDelay(1000);
    }
    CoreDebug->DEMCR|=CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL|=DWT_CTRL_CYCCNTENA_Msk;
    uint32_t unsent=0,previous=0;
    bool first=true;
    for (;;) {
        uint32_t before=board_status.imu_samples;
        sample_imu();
        if (before==board_status.imu_samples) { vTaskDelay(2); continue; }
        uint32_t stamp=DWT->CYCCNT;
        uint32_t elapsed=first?0:((stamp-previous)/100U);
        previous=stamp;
        first=false;
        int32_t a[3],g[3];
        float delta[6];
        for (unsigned i=0;i<3;++i) {
            a[i]=board_status.accel_mg[i];
            g[i]=board_status.gyro_mdps[i];
            int16_t mg=(int16_t)a[i];
            memcpy(buf+12+2*i,&mg,2);
            memcpy(buf+18+4*i,g+i,4);
        }
        if (!px4_delta(a,g,elapsed,delta)) continue;
        uint32_t seq=++board_status.heartbeat,ms=xTaskGetTickCount();
        memcpy(buf+4,&seq,4);
        memcpy(buf+8,&ms,4);
        int16_t temp=(int16_t)board_status.imu_temp_centi;
        memcpy(buf+30,&temp,2);
        uint16_t us=(uint16_t)elapsed;
        memcpy(buf+32,&us,2);
        memcpy(buf+34,delta,sizeof delta);
        uint16_t crc=checksum(buf,58);
        memcpy(buf+58,&crc,2);
        if (!usb_send_imu(buf)) ++unsent;
        if ((seq%200U)==1) {
            char line[120];
            int n=snprintf(line,sizeof line,"MRC PX4 USB seq=%lu ms=%lu ST=%02lX imu_errors=%lu unsent=%lu\r\n",
                (unsigned long)seq,(unsigned long)ms,(unsigned long)board_status.imu_selftest,
                (unsigned long)board_status.imu_errors,(unsigned long)unsent);
            if (n>0 && (size_t)n<sizeof line) uart_write((uint8_t *)line,n);
        }
        gpio_write(9,10,(seq&32U)!=0);
        vTaskDelay(1);
    }
}
