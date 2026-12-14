# DShanMCU MRC · Zephyr 4.4.0

本分支的板级目录为 [ports/zephyr](ports/zephyr)。目标 mrc_ra8t2/r7ka8t2lflcac/cm85 使用 24 MHz 主晶振和 1 GHz M85。板端 UART2 115200 8N1、GPIO 和 IIC0 均通过实板启动验证，M33 未启用。P203 与 PD04 保持电机驱动待机。更多外设的 FreeRTOS 版本见 [主分支](https://github.com/dshanpi/DshanMCU-MRC)。

## 构建和下载

使用 Ubuntu 24.04、GNU Arm Embedded 13.2.1、Python 3.12、west 1.5.0、Ninja、CMake 及 dtc。在仓库根目录执行以下命令。Zephyr 的 west 工作区与本仓库分开。

```sh
sudo apt install git gcc-arm-none-eabi libnewlib-arm-none-eabi device-tree-compiler python3-venv
python3 -m venv .venv
. .venv/bin/activate
pip install west==1.5.0 cmake ninja -r tools/requirements.txt
export MRC=$PWD
west init -m https://github.com/zephyrproject-rtos/zephyr --mr v4.4.0 ../mrc-west
cd ../mrc-west
west update --narrow hal_renesas cmsis_6
pip install -r zephyr/scripts/requirements-base.txt
export ZEPHYR_BASE=$PWD/zephyr
export ZEPHYR_TOOLCHAIN_VARIANT=gnuarmemb GNUARMEMB_TOOLCHAIN_PATH=/usr
west build -p always -b mrc_ra8t2/r7ka8t2lflcac/cm85 -d mrc-build "$MRC/ports/zephyr"
python "$MRC/tools/zephyr_flash.py" mrc-build/zephyr/zephyr.elf --flash
```

下载步骤在接有 DAPLink 的主机执行，需要主分支说明中的 RA_DFP 6.7.0。仅适用于 R7KA8T2LFLCAC。烧录覆盖原应用及 UF2 引导器。上游 ELF 和 HEX 带选项区及 OTP 段。专用工具只提取 CPU0 代码 MRAM，校验向量和地址后输出 zephyr.app.hex。省略 --flash 可仅导出。请勿用未经筛选的 zephyr.hex 直接烧录。

[实测日志](docs/results/zephyr.txt) 中可见 M85 CPUID、时钟、SW4 状态、WHO_AM_I 0x6A 以及连续的六轴数据。P410/P409 由硬件 IIC0 以 100 kHz 访问 LSM6DS3TR-C。传感器配置为 104 Hz，示例约每秒取一组数据。SW4 按压、指示灯外观和其它外设仍需在对应场景验证。

## 热复位与 UF2

在连续读取六轴时复位后，实测有一次 P409 SDA 保持低电平、P410 SCL 高，程序正常打印但 IMU 持续离线。新增的启动步骤在 IIC0 初始化前检查总线，只在 SCL 已释放而 SDA 为低时送出最多九个开漏时钟并发出 STOP。本次故障现场用一个脉冲恢复，随后连续读到六轴数据。见 [实板记录](docs/results/zephyr-uf2.txt)。

使用 [UF2 引导器和打包工具](https://github.com/dshanpi/DshanMCU-MRC/tree/uf2) 时，以上 west 构建命令改用单独目录 `-d mrc-uf2`，末尾追加 `-- -DCONFIG_FLASH_LOAD_OFFSET=0x10000`。把生成的 ELF 交给 uf2/variants.py，不能用普通固件或直接复制 ELF。
