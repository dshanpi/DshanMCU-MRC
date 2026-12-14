#include "board.h"
#include "FreeRTOS.h"
#include "task.h"

/* Open-drain I2C for first power-up. Both a missing device and a held line
 * have bounded failure paths so the SWD heartbeat remains observable. */
static void pause_bus(void) { for (volatile unsigned i=0; i<80; ++i) __NOP(); }
static void sda(bool high) { gpio_write(4,9,high); pause_bus(); }
static bool scl(bool high)
{
    gpio_write(4,10,high);
    if (high) {
        unsigned i = 0;
        while (!gpio_read(4,10)) if (++i == 1000) return false;
    }
    pause_bus();
    return true;
}
static bool start(void)
{
    sda(true);
    if (!scl(true) || !gpio_read(4,9)) return false;
    sda(false);
    return scl(false);
}
static bool stop(void)
{
    sda(false);
    bool ok = scl(true);
    sda(true);
    return ok && gpio_read(4,9);
}
static bool send_byte(uint8_t byte)
{
    for (unsigned i=0; i<8; ++i, byte<<=1) {
        sda((byte & 0x80U) != 0);
        if (!scl(true)) return false;
        scl(false);
    }
    sda(true);
    if (!scl(true)) return false;
    bool ack = !gpio_read(4,9);
    scl(false);
    return ack;
}
static bool write_to(uint8_t addr, uint8_t control, const uint8_t *buf, size_t len)
{
    bool ok = start() && send_byte(addr << 1) && send_byte(control);
    for (size_t i=0; ok && i<len; ++i) ok = send_byte(buf[i]);
    return stop() && ok;
}
static bool read_regs(uint8_t reg, uint8_t *dest, unsigned length)
{
    bool ok = start() && send_byte(0x6a << 1) && send_byte(reg) &&
              start() && send_byte((0x6a << 1) | 1U);
    for (unsigned n=0; ok && n<length; ++n) {
        uint8_t value = 0;
        sda(true);
        for (unsigned i=0; ok && i<8; ++i) {
            ok = scl(true);
            value = (uint8_t)((value << 1) | gpio_read(4,9));
            scl(false);
        }
        dest[n] = value;
        sda(n+1 == length); /* ACK except final read */
        if (ok) ok = scl(true);
        scl(false);
    }
    return stop() && ok;
}
static bool imu_write(uint8_t reg, uint8_t value)
{
    return write_to(0x6a,reg,&value,1);
}
static int32_t le16(const uint8_t *buf)
{
    return (int16_t)(buf[0] | ((uint16_t)buf[1] << 8));
}
static bool read_axes(int32_t axes[6], bool test)
{
    uint8_t ready = 0, buf[14];
    for (unsigned i=0; i<40; ++i) {
        if (!read_regs(0x1e,&ready,1)) return false;
        if ((ready&3U)==3U) break;
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    if ((ready&3U)!=3U) return false;
    board_status.imu_int = gpio_read(12,15);
    if (!read_regs(0x20,buf,sizeof buf)) return false;
    board_status.imu_temp_centi = 2500 + le16(buf)*100/256;
    for (unsigned i=0; i<3; ++i) {
        axes[i] = le16(buf+8+2*i)*61/1000; /* +/-2g */
        axes[3+i] = le16(buf+2+2*i)*(test ? 280 : 35)/4;
    }
    return true;
}
static bool average_axes(int32_t result[6])
{
    int32_t sample[6];
    vTaskDelay(pdMS_TO_TICKS(160));
    for (unsigned n=0; n<6; ++n) {
        if (!read_axes(sample,true)) return false;
        if (n) for (unsigned i=0; i<6; ++i) result[i]+=sample[i];
    }
    return true;
}
static void imu_init(void)
{
    /* ST LSM6DS3TR-C. BDU and auto-increment. 52 Hz XL, 208 Hz 2000 dps gyro. */
    int32_t normal[6]={0}, stimulated[6]={0};
    if (imu_write(0x12,0x44) && imu_write(0x14,0) && imu_write(0x10,0x30) &&
        imu_write(0x11,0x5c) && average_axes(normal) &&
        imu_write(0x14,0x05) && average_axes(stimulated)) {
        for (unsigned i=0; i<6; ++i) {
            int32_t d = (stimulated[i]-normal[i])/5;
            if (d<0) d=-d;
            board_status.st_delta[i] = d;
            if (i<3 ? (d>=90 && d<=1700) : (d>=150000 && d<=700000))
                board_status.imu_selftest |= 1U<<i;
        }
    }
    /* Restore normal operation even after a failed self-test. 104 Hz, 245 dps. */
    board_status.imu_ok = imu_write(0x14,0) && imu_write(0x12,0x44) &&
        imu_write(0x10,0x40) && imu_write(0x11,0x40) && imu_write(0x0d,3);
    vTaskDelay(pdMS_TO_TICKS(120));
    int32_t discard[6];
    if (!read_axes(discard,false)) ++board_status.imu_errors;
}
void sample_imu(void)
{
    int32_t data[6];
    if (!read_axes(data,false)) { ++board_status.imu_errors; return; }
    for (unsigned i=0; i<3; ++i) {
        board_status.accel_mg[i] = data[i];
        board_status.gyro_mdps[i] = data[3+i];
    }
    ++board_status.imu_samples;
}
static bool draw_oled(uint8_t addr)
{
    /* Trial profile for the E091XG-W-C14-05: SSD1306-compatible, 128 x 32. */
    const uint8_t init[] = {0xae,0xd5,0x80,0xa8,31,0xd3,0,0x40,0x8d,0x14,0x20,0,
                            0xa1,0xc8,0xda,2,0x81,0x60,0xd9,0xf1,0xdb,0x40,0xa4,0xa6,
                            0x21,0,127,0x22,0,3};
    if (!write_to(addr,0,init,sizeof(init))) return false;
    /* Page-major framebuffer. Border and alternating bars make orientation visible. */
    uint8_t page[128];
    for (unsigned p=0; p<4; ++p) {
        for (unsigned x=0; x<128; ++x)
            page[x] = (x==0 || x==127) ? 0xff :
                       ((p==0 ? 1U : 0U) | (p==3 ? 0x80U : 0U) |
                        ((p==1 || p==2) && (x/8)%2 ? 0x7eU : 0U));
        if (!write_to(addr,0x40,page,sizeof(page))) return false;
    }
    const uint8_t on = 0xaf;
    return write_to(addr,0,&on,1);
}
/* A CPU reset can interrupt a read without resetting the sensor. Allow the
 * target to finish shifting its byte, then generate STOP with SDA released.
 * This board has a single I2C controller and external pull-ups on both lines. */
static void clear_imu_bus(void)
{
    if (gpio_read(4,9) || !gpio_read(4,10)) return;
    sda(true);
    for (unsigned i=0; i<9 && !gpio_read(4,9); ++i) {
        scl(false);
        if (!scl(true)) return;
    }
    scl(false);
    (void)stop();
}

void peripherals_probe(void)
{
    clear_imu_bus();
    uint8_t imu_id = 0;
    bool ack = read_regs(0x0f,&imu_id,1);
    board_status.imu_id = imu_id;
    board_status.imu_ok = ack && imu_id == 0x6a;
    if (board_status.imu_ok) imu_init();
    for (uint8_t a = 0x3c; a <= 0x3d; ++a) {
        bool present = start() && send_byte(a << 1);
        bool idle = stop();
        if (present && idle) {
            board_status.oled_addr = a;
            board_status.oled_ok = draw_oled(a);
            break;
        }
    }
}
