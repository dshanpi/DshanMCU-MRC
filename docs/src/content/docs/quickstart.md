---
title: 接线与首次上电
description: 检查底板和核心板，连接 USBToolBox V2，在 UART2 上查看 FreeRTOS 启动信息。
---

## 上电前

将底板的 USB1 朝向自己，四个电机座在远端。断开 CN4、电机、舵机和外部总线。使用一根支持数据的 USB 线连接电脑与底板 USB1。调试器只连信号和公共地，避免同时向主板送电。

## 连接 UART2

底板 J13 在 SW4 左边。按丝印识别引脚，使用 **3.3 V TTL** 电平。TX 和 RX 从板端命名，连接对端时交叉。不要连接 RS232 电平。

| 底板 J13 | 信号 | 接 USBToolBox V2 |
| --- | --- | --- |
| 2 | GND | GND |
| 4 | TXD2 / P801 | 串口 RX |
| 6 | RXD2 / P802 | 串口 TX |
| 3、5 | SWDIO、SWCLK | 仅用 [DAPLink 调试](/DshanMCU-MRC/daplink/) 时连接 |

串口助手选工具箱对应的串口，设置 **115200、8 数据位、无校验、1 停止位、无流控**。如果出现多个端口，可先查看设备管理器，插拔工具箱确认。板载 USB CDC、工具箱 RS485 和 UART2 是三个不同入口。

## 观察复位后的第一行

保持 MD 松开，短按核心板 RST。运行 main 或 micro-ros 诊断固件时，串口会显示类似下面的内容。

```text
DShanMCU RA8T2 V1.0 | CPU0 FreeRTOS | UART2 115200 8N1
tick=31505 beat=121 keys=0 enc=FF IMU=6A OLED=00 ack=0 JEDEC=EF4018
A[mg]=-102,170,995 G[mdps]=3552,-5906,-2170 ST=3F n=121 err=0 CPU=100MHz CLK=5
```

等待两个打印周期，确认 `beat` 和 `n` 在增加。以文本模式单独发送小写 `b`，板载蜂鸣器应短鸣。发送 `r` 会切换为二进制 ROS 通信，按 RST 回到文字模式。

## 电脑识别到了什么

| 现象 | 下一步 |
| --- | --- |
| 出现 MRCBOOT 盘 | [复制一个 UF2 应用](/DshanMCU-MRC/uf2/) |
| UART2 有启动日志 | 查看 [诊断字段](/DshanMCU-MRC/freertos/) 或 [更换系统](/DshanMCU-MRC/downloads/) |
| 只出现 RA USB Boot | 松开 MD 后复位。空片或没有引导器时按 [首次安装](/DshanMCU-MRC/daplink/) 操作 |
| 串口没有输出 | 依次核对电源、公共地、TX/RX 和串口占用，参看 [故障排查](/DshanMCU-MRC/diagnostics/) |
