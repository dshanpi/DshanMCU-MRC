---
title: PX4 六轴传感器台架
description: 使用板载 IMU 在 M85 上运行 PX4 积分代码，经 USB CDC 发送数据并在 Linux PX4 中监听 uORB。
---

## 适用范围

这是 **桌面传感器台架，禁止用于飞行**。板端运行 FreeRTOS 和 PX4 v1.16.0 的惯性积分，Linux 主机运行 PX4 POSIX、uORB 和系统服务。该版 PX4 指定的 NuttX 缺少 RA8T2 支持。尚未完成整套飞控、姿态估计、执行器和故障保护验证。

## 连接两条数据路径

| 接口 | 数据与用途 |
| --- | --- |
| J13 UART2 | 115200 诊断文字。检查 IMU 自检、序号和未发送计数 |
| USB1 CDC | 每帧 60 字节的 M8I2 数据，约 100 Hz。主机验证和 PX4 模块一次只能运行一个 |

烧入 [px4.uf2](/DshanMCU-MRC/files/px4.uf2)。M85 用 DWT 计算采样间隔，执行 `Integrator`、`IntegratorConing`，输出角增量和速度增量。高频二进制流采用板载 USB CDC，避免已观察到的 UART2 连续传输丢字节。

## 先独立检查数值

在连接 USB1 的电脑上，从 [px4 分支](https://github.com/dshanpi/DshanMCU-MRC/tree/px4) 根目录运行以下命令。

```bash
python -m pip install pyserial
python ports/px4/validate.py --frames 1000
```

UF2 复测中 1,000 帧用时 9,920 ms，CRC 和序号无错。主机双精度复算的角增量最大绝对差为 1.773 × 10⁻¹⁰ rad，速度增量为 1.743 × 10⁻⁸ m/s。数值一致性不能代替零偏、比例和方向标定。

## 监听 uORB

按 [PX4 构建说明](https://github.com/dshanpi/DshanMCU-MRC/tree/px4#构建和运行-px4-端) 编译 Linux 台架程序。退出上一步验证脚本后，在 PX4 上游工程根目录运行，替换设备路径。

```bash
bash "$MRC/ports/px4/bench.sh" build/mrcio/bin /dev/ttyACM0
```

检查 `sensor_accel`、`sensor_gyro` 和 `vehicle_imu` 的数据更新。[查看实板订阅日志](https://github.com/dshanpi/DshanMCU-MRC/blob/px4/docs/results/px4.txt)

当前按传感器 +X 前、+Y 左、+Z 上转换到 FRD。时间戳取主机接收时刻，未同步两端时钟。
