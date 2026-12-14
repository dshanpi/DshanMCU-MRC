---
title: RS485、CAN FD 与 CANopen
description: 使用隔离台架连接 J1 和 J2，检查串行收发、CRC、CAN FD 位速率以及 CANopen 子集。
---

## 先断开在线总线

以下操作只用于隔离台架。断电后接线，先核对插座丝印。两组回环各自在同一个插座内完成，**不要把 J1 与 J2 跨接**。接好后用 USB1 上电，连接 DAPLink，准备 [与应用匹配的 ELF](/DshanMCU-MRC/build/)。

| 插座 | 1 脚 | 2 脚 | 3 脚 | 4 脚 |
| --- | --- | --- | --- | --- |
| J1 CAN | CAN0_L | CAN0_H | CAN1_L | CAN1_H |
| J2 RS485 | A1 | B1 | A2 | B2 |

## J2 双向 RS485

在底板 J2 内，连接 **1 ↔ 3、2 ↔ 4**。两组 TX/RX/DE 分别为 P501/P500/P502 和 PC14/PC13/PC10。运行以下命令。

```bash
python tools/verify_board.py --uf2-elf build/variants/micro-ros.elf --rs485 --repeat 10
```

脚本使用 115200 8N1，轮流切换发送方向，核对序号及 CRC16。首板复测两个方向各通过 160 帧。这项结果验证物理收发链路，Modbus 设备互通还需单独联调。

## J1 经典 CAN 和 CAN FD

在底板 J1 内，分别将 L0 接 L1、H0 接 H1。两个控制器 TX/RX 为 P401/P402 和 P415/P414。先检查接触和端接，再运行收发器自检与跨口电平检查。

```bash
python tools/verify_board.py --uf2-elf build/variants/micro-ros.elf --can-phy --can-wiring
```

如果只能看到本地 RX 跟随，对端始终不变，先断电检查跳线导通、接插件和端接。确认两端信号都能跟随后再跑帧测试。

```bash
python tools/verify_board.py --uf2-elf build/variants/micro-ros.elf --can --repeat 10
```

## 如何判断结果

经典 CAN 使用 500 kbit/s，FD+BRS 使用 500 kbit/s 仲裁和 2 Mbit/s 数据段。CANopen 子集覆盖启动、NMT、心跳、快速 SDO、abort 和 PDO。

**首板跨口尚未稳定。** 早期双向帧与 CANopen 子集曾通过。后续出现位填充错误，最新复测两端各自回环通过，跨口电平不跟随。接线和板上连接均需继续排查。
