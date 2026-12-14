---
title: FreeRTOS 外设诊断
description: 读懂启动日志、串口指令和 USB CDC 回显，区分上电自检与主动测试。
---

[下载 main.uf2](/DshanMCU-MRC/files/main.uf2) 或 [micro-ros.uf2](/DshanMCU-MRC/files/micro-ros.uf2)，按 [烧录流程](/DshanMCU-MRC/uf2/) 更新。两者都在 Cortex-M85 上运行 FreeRTOS V11.2.0，默认 100 MHz。

## 读懂启动日志

| 字段 | 如何判断 |
| --- | --- |
| `tick`、`beat` | 系统节拍和板级心跳持续增长，诊断任务正在运行 |
| `IMU=6A`、`ST=3F` | 识别到六轴，六项激励自检通过。`n` 为样本数，`err` 为读取错误 |
| `OLED=00 ack=0` | 没收到屏幕应答，未安装时符合预期 |
| `JEDEC=EF4018` | 首板 SPI NOR 实测容量为 16 MiB |
| `PHY-link=1,1` | 两个 PHY 已建链。复位后可能要等数秒 |
| `RS485-int`、`CAN-int` | 控制器内部回环状态 |
| `RS485-wire`、`CAN-wire`、`DRAM` | 主动测试结果，复位初值 0 只表示尚未执行 |
| `invalid=0x80000013` | 内部参考检查异常，三路电流无效。见 [电源读数](/DshanMCU-MRC/power/) |

## UART2 指令

每次发一个小写字母。`b` 让蜂鸣器短鸣，`r` 启动 micro-ROS 串口传输。后者会停止文本输出，请先关闭其他占用端口的软件，再启动 Agent。要回到文本模式，松开 MD 后短按 RST。

## 检查 USB1 回显

电脑经 USB1 与板子直连。应用启动后，电脑应识别 CDC 虚拟串口。进入 [main 源码目录](/DshanMCU-MRC/build/)，安装 `tools/requirements.txt` 后执行下面的脚本。运行时关闭占用板载 USB CDC 的程序。

```bash
python tools/usb_echo.py
```

实测 96 条回显、21,048 字节全部匹配。PX4 版的同一端口发送二进制传感器帧，不支持此回显测试。

## 主动测试外设

查看 [匹配 ELF 的方法](/DshanMCU-MRC/build/) 后，再执行 [总线回环](/DshanMCU-MRC/fieldbus/) 或 [空载 PWM](/DshanMCU-MRC/power/) 测试。普通上电不会自动覆盖 SDRAM、擦写 NOR 或改写 EtherCAT EEPROM。
