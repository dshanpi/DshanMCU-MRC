# RA8T2 原生 USB 拖拽下载

本分支为 MRC V1.0 的 USB FS 设备引导程序。首次通过 SWD 安装，之后可直接向板端 USB1 复制 UF2。开发用 VID/PID 为 CAFE:4002。底部通用说明里的常规固件烧录命令会覆盖引导器，使用本分支时按本节操作。

1. 使用单独的构建目录或全新检出本分支，安装下文编译器与 DFP。执行 `bash tools/bootstrap.sh` 和 `make -C uf2 -j4`。引导器输出在 build/ra8t2.hex，应用在 build/MRC.UF2。
2. 备份原程序。通过 J13 执行 `python tools/bench.py flash --target r7ka8t2lf`。首次无有效应用时会停留在引导器。以后按住底板 SW4（P707），短按核心板 RST，等 MRCBOOT 出现后松开 SW4。MD 保持松开。
3. 复制 MRC.UF2 到 MRCBOOT。程序会校验、写入并复位。用 UART2 115200 8N1 观察结果。若红灯快闪或传输中断，复位重试。盘是临时 FAT16 设备，只用于接收下载，不能用作普通存储。
4. 自有应用的链接地址为 0x02010000，初始栈位于 0x22000000 至 0x22080000，最大长度 384 KiB 减 16 B。用 `python uf2/pack.py app.bin app.uf2` 打包。不能直接转换链接到 0x02000000 的固件。运行 `python uf2/test_pack.py` 检查打包规则。

## 传输与恢复

固定 256 B 载荷，512 B UF2 块，尾部为 MRC1、链接基址、长度和 CRC32。支持乱序与相同块重复，拒绝地址越界、冲突块、错误向量或校验失败。接收完整镜像后才会修改应用区，先清除 0x0200FFE0 处的标记，再从 SRAM 执行 32 B 对齐写入并回读，最后提交标记。每次启动都检查应用 CRC。若写入期间断电，重新进入下载模式再传。此设计没有自动回滚，也没有签名认证，限可信开发固件。

首板实测 Windows 枚举 4 MiB FAT16 可移动盘，复制 469 块共 240128 B，自动复位。SWD 读到 VTOR=0x02010000，120020 B 全部与 app.bin 一致，CRC32 为 c1397c05。再次软件复位，UART2 打印 FreeRTOS 启动信息和六轴自检 ST=3F。按键重入和断电恢复尚未做物理验证。

---

# DShanMCU-MRC · Micro ROS Center RA8T2

适用于 DShanMCU-MRC V1.0 主板和 R7KA8T2LFLCAC 核心板。主分支提供 Cortex-M85 上的 FreeRTOS 板级诊断固件、micro-ROS 串口节点和 USBToolBox V2 / DAPLink 工具。首板验证以 USB 单独供电、无电机和舵机为条件。

[两块板的原理图和位号图](hardware/v1.0/) · [板间连接表](docs/connector-pins.csv) · [实测结果和限制](docs/bringup.md) · [接口与接线](docs/interfaces.md) · [串口与测试日志](docs/results/)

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
