---
title: Zephyr 板级移植
description: 运行 Zephyr v4.4.0 的 MRC 板级示例，验证 SCI2 控制台、GPIO、硬件 IIC0 和启动恢复。
---

## 启动并读取六轴

用 [zephyr.uf2](/DshanMCU-MRC/files/zephyr.uf2) 更新，打开 UART2，观察启动版本、时钟和 WHO_AM_I。

```text
*** Booting Zephyr OS build v4.4.0 ***
DShanMCU MRC Zephyr UART2 CPUID=411fd231 clock=1000000000 Hz
IIC0 LSM6DS3TR-C WHO_AM_I=6a
MRC beat=0 ms=116 SW4=0
gyro[mdps]=3622,-5950,-2082 accel[mg]=-103,169,994
```

示例启用 M85，M33 未启动。IIC0 使用 P410 和 P409，速率 100 kHz。传感器配置 104 Hz，示例每秒打印一次。SW4 的读值和心跳一同输出。

## 找到板级文件

板级目标为 `mrc_ra8t2/r7ka8t2lflcac/cm85`。[设备树和默认配置](https://github.com/dshanpi/DshanMCU-MRC/tree/zephyr/ports/zephyr/boards/dshan/mrc_ra8t2) 定义晶振、串口、按键、LED 和 IIC0。[应用入口](https://github.com/dshanpi/DshanMCU-MRC/blob/zephyr/ports/zephyr/main.c) 在硬件 IIC0 接管前检查 SDA。

如果复位恰好打断传感器读操作，SDA 可能持续为低。新版本仅在 SCL 已释放且 SDA 为低时发出最多九个开漏时钟，再产生 STOP。实板一次故障用一个脉冲恢复，日志中出现 `IIC0 bus clear clocks=1`。正常启动时没有这行也正常。

## 构建 UF2 版本

先按 [Zephyr 分支说明](https://github.com/dshanpi/DshanMCU-MRC/tree/zephyr) 准备 west 工作区、GNU Arm 工具链和模块。以下命令在 west 工作区执行，`MRC` 指向 zephyr 分支根目录，`BOOT` 指向另一个 uf2 分支检出目录。

```bash
west build -p always -b mrc_ra8t2/r7ka8t2lflcac/cm85 -d mrc-uf2 \
  "$MRC/ports/zephyr" -- -DCONFIG_FLASH_LOAD_OFFSET=0x10000
python "$BOOT/uf2/variants.py" zephyr --zephyr-elf mrc-uf2/zephyr/zephyr.elf
```

**不要直接烧录上游 zephyr.hex。** 其中包括选项区和 OTP 段。直接烧录使用分支提供的 `tools/zephyr_flash.py` 过滤，UF2 则使用以上打包器过滤。
