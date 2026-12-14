#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/sys/printk.h>
#include <cmsis_core.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/sys/byteorder.h>
#define IMU_ADDR 0x6a
static int imu_init(const struct device *bus)
{
    uint8_t id;
    if (!device_is_ready(bus) || i2c_reg_read_byte(bus,IMU_ADDR,0x0f,&id) || id!=0x6a) return -ENODEV;
    printk("IIC0 LSM6DS3TR-C WHO_AM_I=%02x\n",id);
    if (i2c_reg_write_byte(bus,IMU_ADDR,0x12,0x44) || i2c_reg_write_byte(bus,IMU_ADDR,0x14,0) ||
        i2c_reg_write_byte(bus,IMU_ADDR,0x10,0x40) || i2c_reg_write_byte(bus,IMU_ADDR,0x11,0x40)) return -EIO;
    k_msleep(100);
    return 0;
}

static const struct gpio_dt_spec red=GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);
static const struct gpio_dt_spec green=GPIO_DT_SPEC_GET(DT_ALIAS(led1), gpios);
static const struct gpio_dt_spec key=GPIO_DT_SPEC_GET(DT_ALIAS(sw0), gpios);
int main(void)
{
    const struct device *a=DEVICE_DT_GET(DT_NODELABEL(ioport2));
    const struct device *b=DEVICE_DT_GET(DT_NODELABEL(ioportd));
    if (!device_is_ready(a) || !device_is_ready(b) ||
        gpio_pin_configure(a,3,GPIO_OUTPUT_LOW) || gpio_pin_configure(b,4,GPIO_OUTPUT_LOW) ||
        gpio_pin_configure_dt(&red,GPIO_OUTPUT_INACTIVE) || gpio_pin_configure_dt(&green,GPIO_OUTPUT_INACTIVE) ||
        gpio_pin_configure_dt(&key,GPIO_INPUT)) return -EIO;
    printk("DShanMCU MRC Zephyr UART2 CPUID=%08x clock=%u Hz\n",SCB->CPUID,sys_clock_hw_cycles_per_sec());
    const struct device *bus=DEVICE_DT_GET(DT_NODELABEL(iic0));
    int err=imu_init(bus);
    for (unsigned n=0;;++n) {
        int pressed=gpio_pin_get_dt(&key);
        gpio_pin_toggle_dt(&red);
        gpio_pin_set_dt(&green,pressed>0);
        printk("MRC beat=%u ms=%u SW4=%d\n",n,k_uptime_get_32(),pressed);
        uint8_t raw[12];
        if (!err && !i2c_burst_read(bus,IMU_ADDR,0x22,raw,sizeof raw)) {
            int x[6];
            for (int i=0;i<6;i++) x[i]=(int16_t)sys_get_le16(raw+2*i);
            printk("gyro[mdps]=%d,%d,%d accel[mg]=%d,%d,%d\n",x[0]*875/100,x[1]*875/100,
                   x[2]*875/100,x[3]*61/1000,x[4]*61/1000,x[5]*61/1000);
        } else {
            printk("IMU offline, retrying\n");
            err=imu_init(bus);
        }
        k_msleep(1000);
    }
}
