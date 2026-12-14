# DShanMCU-MRC · Micro ROS Center RA8T2

**[中文使用手册](https://dshanpi.github.io/DshanMCU-MRC/)**　[首次上电](https://dshanpi.github.io/DshanMCU-MRC/quickstart/) · [UF2 烧录](https://dshanpi.github.io/DshanMCU-MRC/uf2/) · [固件与图纸下载](https://dshanpi.github.io/DshanMCU-MRC/downloads/) · [接口与引脚查询](https://dshanpi.github.io/DshanMCU-MRC/pinout/)

适用于 DShanMCU-MRC V1.0 主板和 R7KA8T2LFLCAC 核心板。主分支提供 Cortex-M85 上的 FreeRTOS 板级诊断固件、micro-ROS 串口节点和 USBToolBox V2 / DAPLink 工具。首板验证以 USB 单独供电、无电机和舵机为条件。

[两块板的原理图和位号图](hardware/v1.0/) · [板间连接表](docs/connector-pins.csv) · [实测结果和限制](docs/bringup.md) · [接口与接线](docs/interfaces.md) · [串口与测试日志](docs/results/)

## 选择固件

| 分支 | 用途 | V1.0 首板结果 |
|---|---|---|
| [main](https://github.com/dshanpi/DshanMCU-MRC/tree/main) | 100 MHz FreeRTOS 外设诊断 | UART2、USB CDC、六轴、SPI NOR、SDRAM、RS485、空载 PWM、ADC 原始数据 |
| [uf2](https://github.com/dshanpi/DshanMCU-MRC/tree/uf2) | 板载 USB1 拖拽更新、五个应用的打包工具 | MRCBOOT 盘复制、程序校验、自动复位、DAPLink 全量回读，[五个版本实测](https://github.com/dshanpi/DshanMCU-MRC/blob/uf2/docs/results/uf2-variants.md) |
| [micro-ros](https://github.com/dshanpi/DshanMCU-MRC/tree/micro-ros) | 保留诊断控制台，发 r 切换到 ROS 2 Jazzy | 心跳、IMU、5 V 名义值、三路电流及有效性共七个话题，Agent 重连通过 |
| [dual-core](https://github.com/dshanpi/DshanMCU-MRC/tree/dual-core) | M85 FreeRTOS + M33 裸机 | 独立时钟实测约 1 GHz 和 250 MHz，六轴运算、共享内存应答及复核 |
| [zephyr](https://github.com/dshanpi/DshanMCU-MRC/tree/zephyr) | Zephyr v4.4.0 板级移植 | 1 GHz M85、UART2、GPIO、硬件 IIC0、六轴及热复位后总线恢复 |
| [px4](https://github.com/dshanpi/DshanMCU-MRC/tree/px4) | PX4 v1.16.0 传感器台架 | M85 运行惯性积分，USB CDC 向 Linux PX4 uORB 送数。板载完整飞控未移植，不能飞行 |

**保留拖拽功能时**，首次按 [uf2 分支说明](https://github.com/dshanpi/DshanMCU-MRC/tree/uf2) 用 DAPLink 安装引导器。此后保持 MD 松开，按住底板 SW4 并短按核心板 RST，待 MRCBOOT 出现后复制一个按 0x02010000 链接的 MRC UF2 文件。实测通过调试器模拟 SW4 状态重入，实体按键流程待验证。日常调试建议选 micro-ros.uf2。

**直接烧录时**，以下命令针对 main 分支，入口 0x02000000，会覆盖 UF2 引导器。切换分支须使用独立构建目录，避免复用上一个版本的对象或镜像。Zephyr 直接烧录必须使用其专用工具排除选项区和 OTP，禁止直接写入上游 zephyr.hex。各分支为独立应用，1 GHz 双核例程没有同时运行全部外设。

**首板待复核**　U5 实测 EF4018、16 MiB，与图纸 W25Q256 不同。电源读数未校准，USB 供电时三路电流无效。J1 跨口 CAN、CAN FD 和 CANopen 子集曾通过，复测仍有通信错误。EtherCAT 仅验证双 PHY、临时 SII 加载和 ESC 过程 RAM，U17 已恢复空白。尚缺主站 OP/PDO、OLED 实物和电机带载验收。详见 [首板记录](docs/bringup.md)。

## 构建

在 Ubuntu 24.04 上用 Arm GNU Toolchain 13.2.1 验证。脚本固定 CMSIS 6、Renesas FSP、FreeRTOS Kernel、micro_ros_arduino 和 TinyUSB 的 Git 提交。依赖按各自上游许可使用，下载需能访问 GitHub。

```sh
sudo apt install git make gcc-arm-none-eabi libnewlib-arm-none-eabi python3-venv
bash tools/bootstrap.sh
make -C firmware -j4
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r tools/requirements.txt
python tools/bench.py check-image
```

产物为 `build/ra8t2.elf` 和 `build/ra8t2.hex`，校验工具会交叉核对两者的地址、每段数据和复位向量。主分支使用内部 MRAM 的前 512 KiB，入口 0x02000000。外部 SDRAM 和 SPI NOR 不参与启动。

## 烧录与查看

1. 断开负载和外部总线，USB1 供电。底板 J13 的 2、3、5 分别连接 GND、SWDIO、SWCLK。J13.4 是板端 TXD2，接工具箱 RX。J13.6 是板端 RXD2，接工具箱 TX。UART2 为 3.3 V、115200 8N1。不要并接两个电源。
2. 在连接探针的主机上安装 Python 依赖，并从 [Arm Keil Renesas RA_DFP](https://www.keil.arm.com/packs/ra_dfp-renesas/) 取得 `tools/Renesas.RA_DFP.6.7.0.pack`，SHA256 为 `f25f50a1534e98afda0595f46241c701c701577fca0c52d6f44cdd67642efc49`。若编译在虚拟机内进行，复制同一批 ELF、HEX 到该主机的 build 目录。
3. 核对丝印，松开 MD 再复位。烧录会覆盖已有应用。脚本禁用自动解锁，按扇区编程并逐段回读。J13 没有复位线，使用 SYSRESETREQ。

```sh
python tools/bench.py identify
python tools/bench.py flash --target r7ka8t2lf
python tools/verify_board.py --console COM81 --breakpoint
python tools/usb_echo.py
```

COM81 换成实际串口，执行前关闭串口助手。调试可使用 `pyocd gdbserver --pack tools/Renesas.RA_DFP.6.7.0.pack -t r7ka8t2lf -f 2000000 -O auto_unlock=false -O reset_type=sysresetreq`，再用 `gdb-multiarch build/ra8t2.elf` 连接 `target remote localhost:3333`。可观察 board_status、analog、buses、dram、nor 和 encoder_count。

**空片首烧**时若只枚举 RA USB Boot，使用 MCU 原生 USB 口进入 ROM 模式。在确认是空片后执行 `python tools/usb_boot.py --fresh --install`。仅支持 Type 6 的 R7KA8T2LFLCAC，拒绝覆盖不同的已有数据。先写主体，再写向量，全部回读。释放 MD、按 RST 后再用 SWD。

## 串口命令与 ROS 2

上电打印检测结果。发送单个小写 `b` 短鸣，发送 `r` 后切到 micro-ROS 二进制模式，复位恢复文本。Linux 可直接先向 UART2 发送 r，再运行 `bash tools/agent.sh /dev/ttyUSB0`。默认使用 Docker 镜像 microros/micro-ros-agent:jazzy，可通过 AGENT_IMAGE 覆盖。ROS 2 Jazzy 端执行

```sh
ros2 topic echo --qos-reliability best_effort /ra8t2/heartbeat
ros2 topic echo --qos-reliability best_effort /ra8t2/imu/data_raw
```

传感器坐标为 imu_link。角速度和加速度分别用 rad/s 和 m/s²，未做姿态融合或静态标定。串口诊断为低速轮询。USB CDC 使用 TinyUSB 示例 VID/PID，仅供开发测试。

## 隔离台架

各测试均需单独指定。J1 和 J2 分别在各自插座内 1↔3、2↔4，禁止与在线总线并接。PWM 测试时拔掉电机和舵机，保持仅 USB 供电。SDRAM 测试会覆盖整个外部 RAM。

```sh
python tools/verify_board.py --reset --rs485 --repeat 10
python tools/verify_board.py --reset --can-phy --can-wiring
python tools/verify_board.py --reset --can --repeat 10
python tools/verify_board.py --reset --pwm --sdram
```

更多引脚、测试命令和故障边界见 [实测记录](docs/bringup.md)。
