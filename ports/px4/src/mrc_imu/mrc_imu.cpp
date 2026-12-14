/* POSIX bench receiver. No actuator or command channel. */
#include <px4_platform_common/px4_config.h>
#include <px4_platform_common/log.h>
#include <drivers/drv_hrt.h>
#include <uORB/uORB.h>
#include <uORB/topics/sensor_accel.h>
#include <uORB/topics/sensor_gyro.h>
#include <uORB/topics/vehicle_imu.h>
#include <cmath>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

static uint16_t crc16(const uint8_t *p, size_t n)
{
    uint16_t crc = 0xffff;
    while (n--) {
        crc ^= (uint16_t)*p++ << 8;
        for (unsigned i=0; i<8; ++i) {
            crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
        }
    }
    return crc;
}

static uint32_t word(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}

static int16_t half(const uint8_t *p)
{
    return (int16_t)(p[0] | (p[1]<<8));
}

extern "C" __EXPORT int mrc_imu_main(int argc, char *argv[]);
int mrc_imu_main(int argc, char *argv[])
{
    if (argc != 3) {
        PX4_ERR("usage: mrc_imu /dev/ttyUSB0 frames");
        return 1;
    }

    long requested = strtol(argv[2], nullptr, 10);
    if (requested < 1 || requested > 60000) {
        return 1;
    }

    int fd = open(argv[1], O_RDONLY | O_NOCTTY | O_NONBLOCK);
    struct termios saved {};
    if (fd < 0 || tcgetattr(fd, &saved) != 0) {
        if (fd >= 0) { close(fd); }
        PX4_ERR("serial open failed");
        return 1;
    }

    struct termios attr = saved;
    cfmakeraw(&attr);
    attr.c_cflag |= CLOCAL | CREAD;
    attr.c_cflag &= ~(CSTOPB | CRTSCTS);
    cfsetspeed(&attr, B115200);
    if (tcsetattr(fd, TCSANOW, &attr) != 0) {
        close(fd);
        return 1;
    }

    tcflush(fd, TCIFLUSH);
    uint8_t packet[60] {};
    unsigned have=0, count=0, corrupt=0, lost=0, prev=0, first_ms=0, last_ms=0;
    orb_advert_t ah=nullptr, gh=nullptr, vh=nullptr;
    int ai=0, gi=0, vi=0;
    struct pollfd input {fd, POLLIN, 0};
    unsigned budget=0;
    while (count<(unsigned)requested && budget<4096 && poll(&input,1,2000)>0) {
        if (!(input.revents&POLLIN)) { break; }
        uint8_t buffer[512];
        ssize_t len=read(fd,buffer,sizeof(buffer));
        if (len<0 && errno==EAGAIN) { continue; }
        if (len<=0) { break; }
        for (ssize_t i=0; i<len && count<(unsigned)requested; i++) {
            packet[have++]=buffer[i];
            ++budget;
            while (have && memcmp(packet,"M8I2",have<4?have:4)!=0) {
                --have;
                memmove(packet,packet+1,have);
            }
            if (have<sizeof(packet)) { continue; }
            if (crc16(packet,58)!=(uint16_t)(packet[58] | packet[59]<<8)) {
                ++corrupt;
                --have;
                memmove(packet,packet+1,have);
                continue;
            }
            have=0;
            const uint32_t seq=word(packet+4);
            const uint32_t ms=word(packet+8);
            if (count && ((seq-prev)==0 || seq-prev>0x7fffffffU || ms-last_ms>0x7fffffffU)) {
                continue;
            }
            if (count) { lost+=seq-prev-1; } else { first_ms=ms; }
            prev=seq;
            last_ms=ms;
            sensor_accel_s a {};
            sensor_gyro_s g {};
            a.timestamp_sample=g.timestamp_sample=hrt_absolute_time();
            // Bench convention, +X forward, +Y left, +Z up at the sensor.
            constexpr float acc=0.00980665f;
            constexpr float gyro=0.00001745329252f;
            a.x=half(packet+12)*acc;
            a.y=half(packet+14)*(-acc);
            a.z=half(packet+16)*(-acc);
            g.x=(int32_t)word(packet+18)*gyro;
            g.y=(int32_t)word(packet+22)*(-gyro);
            g.z=(int32_t)word(packet+26)*(-gyro);
            a.temperature=g.temperature=half(packet+30)*0.01f;
            a.samples=g.samples=1;
            a.error_count=g.error_count=lost;
            // Local test device ID, serial 2, address 0x6a.
            a.device_id=g.device_id=0xfe6a15;
            a.timestamp=g.timestamp=hrt_absolute_time();
            vehicle_imu_s v {};
            v.timestamp=a.timestamp;
            v.timestamp_sample=a.timestamp_sample;
            v.accel_device_id=v.gyro_device_id=a.device_id;
            v.delta_velocity_dt=v.delta_angle_dt=(uint16_t)half(packet+32);
            if (v.delta_angle_dt<1000 || v.delta_angle_dt>50000) { goto done; }
            memcpy(v.delta_angle,packet+34,12);
            memcpy(v.delta_velocity,packet+46,12);
            for (unsigned k=0;k<3;k++) {
                if (!std::isfinite(v.delta_angle[k]) || !std::isfinite(v.delta_velocity[k])) { goto done; }
            }
            if (orb_publish_auto(ORB_ID(vehicle_imu), &vh, &v, &vi) ||
                orb_publish_auto(ORB_ID(sensor_accel), &ah, &a, &ai) ||
                orb_publish_auto(ORB_ID(sensor_gyro), &gh, &g, &gi)) {
                goto done;
            }
            ++count;
            budget=0;
        }
    }
done:
    if (ah) { orb_unadvertise(ah); }
    if (gh) { orb_unadvertise(gh); }
    if (vh) { orb_unadvertise(vh); }
    tcsetattr(fd,TCSANOW,&saved);
    close(fd);
    PX4_INFO("published=%u span_ms=%u crc_errors=%u sequence_gaps=%u accel=%d gyro=%d vehicle_imu=%d",
             count,last_ms-first_ms,corrupt,lost,ai,gi,vi);
    return count==(unsigned)requested && !corrupt && !lost ? 0 : 1;
}
