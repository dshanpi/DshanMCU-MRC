# DShanMCU MRC · PX4 传感器台架

[板端代码](firmware/px4_delta.cpp) 在 RA8T2 M85 和 FreeRTOS 上运行 PX4 v1.16.0 的 sensors::Integrator、IntegratorConing 和 Matrix。LSM6DS3TR-C 通过自检后，板端用 DWT 计算采样间隔，输出原始六轴数据、温度、速度增量和带圆锥误差补偿的角增量。USB1 CDC 传二进制帧，UART2 保留 115200 诊断。电机驱动保持待机。

[PX4 外部模块](ports/px4/src/mrc_imu/) 在 Linux 的 PX4 POSIX 进程中发布 sensor_accel、sensor_gyro 和 vehicle_imu。首板实测 1000 帧用时 9920 ms，CRC 错误及序号缺口均为 0。[PX4 listener 记录](docs/results/px4.txt) · [独立数值复核](docs/results/delta.txt)

**适配范围**　PX4 v1.16.0 指定的 NuttX 提交 886acbbdb4f061e5c0ce1a76afbcfa7cb7df9849 缺少 RA8T2 芯片和板级支持。PX4 的 uORB、调度和系统服务目前运行在 Linux。完整的板载 PX4、执行器、姿态估计、飞行模式及故障保护均未验证。本例用于桌面传感器验证，不能作为可飞固件。

## 构建板端

使用全新检出，按 [主分支](https://github.com/dshanpi/DshanMCU-MRC/tree/main) 安装 Arm GCC 13.2.1、newlib、Python 依赖与 RA_DFP，另需 Arm C++ 头文件。PX4 v1.16.0 的提交为 6ea3539157ca358c70a515878b77077af7d4611d。

```sh
sudo apt install libstdc++-arm-none-eabi-dev
bash tools/bootstrap.sh
git clone --depth 1 --branch v1.16.0 https://github.com/PX4/PX4-Autopilot.git vendor/PX4-Autopilot
make -C firmware -j4
python tools/bench.py flash --target r7ka8t2lf
python ports/px4/validate.py --frames 1000
```

最后一条命令独占板载 USB CDC，使用主机双精度计算检查增量。另一次测试中 1000 帧零丢失，角增量和速度增量最大绝对差分别为 1.71e-10 rad 和 1.87e-8 m/s 以内。该结果仅比较数值算法，传感器本身未作计量标定。

## 构建和运行 PX4 端

使用 Ubuntu 24.04、CMake、Ninja、G++ 及 Python 虚拟环境。从本仓库根目录执行。使用单独的上游检出目录，配置仅启动传感器和监听器。replay=1 使台架使用非锁步时钟。

```sh
export MRC=$PWD
export PX4="$MRC/vendor/PX4-Autopilot"
cd "$PX4"
git submodule update --init src/lib/events/libevents src/lib/heatshrink/heatshrink
pip install 'empy==3.3.4' kconfiglib jinja2 pyyaml jsonschema packaging toml pyserial setuptools numpy future pyros-genmsg pyulog requests six lxml pymavlink psutil
cp "$MRC/ports/px4/dshandefault.px4board" boards/px4/sitl/
export replay=1
cmake -B build/mrcio -GNinja -DCONFIG=px4_sitl_dshandefault -DEXTERNAL_MODULES_LOCATION="$MRC/ports/px4"
cmake --build build/mrcio -j4
bash "$MRC/ports/px4/bench.sh" build/mrcio/bin /dev/ttyACM0
```

设备名替换为 USB1 的 CDC 端口，不能使用 J13 UART2。实测 Windows 将此 CDC 字节流通过 SSH 转发给虚拟机 PTY。Linux 直连时直接传 CDC 设备。测试帧固定 60 B，小端。按顺序为 M8I2、序号 u32、板端 ms u32、加速度 mg 三个 i16、角速度 mdps 三个 i32、温度 0.01 °C i16、积分间隔 µs u16、角增量 rad 三个 f32、速度增量 m/s 三个 f32 及 CRC16/CCITT-FALSE。模块在主机接收时打时间戳，未实现跨设备时钟同步。暂按传感器 +X 前、+Y 左、+Z 上转换到 FRD，装机前需重新核实方向。0xFE 为台架设备类型，未申请正式编号。
