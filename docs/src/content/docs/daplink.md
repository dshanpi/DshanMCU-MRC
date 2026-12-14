---
title: 用 DAPLink 安装引导器
description: 通过 USBToolBox V2 和 SWD 安装或修复引导程序，识别 ROM 模式和常见探针故障。
---

电脑中已经出现 MRCBOOT 时，直接 [拖入应用](/DshanMCU-MRC/uf2/) 即可。本页用于首次安装、引导器被覆盖或需要硬件调试的情况。

## 接好 SWD

断开负载，用 USB1 给主板供电。核对芯片型号和方向。底板 J13 的 **2 接 GND、3 接 SWDIO、5 接 SWCLK**。用 4、6 脚 [观察串口](/DshanMCU-MRC/quickstart/)。J13 没有硬复位线，脚本采用 SYSRESETREQ。松开 MD 后短按 RST。

## 生成配套的 HEX 和 ELF

在 Ubuntu 24.04 安装 [编译依赖](/DshanMCU-MRC/build/)，使用独立的 uf2 分支检出目录。以下命令只构建，不写板子。

```bash
git clone -b uf2 https://github.com/dshanpi/DshanMCU-MRC.git mrc-boot
cd mrc-boot
bash tools/bootstrap.sh
make -C uf2 -j4
```

`build/ra8t2.hex` 和 `build/ra8t2.elf` 是引导器。`build/MRC.UF2` 是一个可拖拽的基础应用。使用不同主机编译和烧录时，把同批产物放到探针所在主机相同的工程目录内。

## 核对芯片再写入

在探针所在电脑的工程根目录安装依赖。Windows 下也可以使用 Python 虚拟环境。另从 [Arm Keil 器件包](https://www.keil.arm.com/packs/ra_dfp-renesas/) 获取 `Renesas.RA_DFP.6.7.0.pack`，放入 `tools`。

```bash
python -m pip install -r tools/requirements.txt
python tools/bench.py identify
python tools/bench.py check-image
```

确认 CPU0 为 Cortex-M85，准备好原固件备份。下载中心提供的引导器有效长度为 **14,084 B**。如果长度接近 120 KiB，请停下检查当前分支和构建目录。下面的命令覆盖启动区。

```bash
python tools/bench.py flash --target r7ka8t2lf
```

等待 `MRAM read-back verified`，确认软件复位。没有有效应用时会停在 MRCBOOT。已有有效应用则按 [SW4 + RST](/DshanMCU-MRC/uf2/) 重入。只要引导器仍在，日常更新就不必重复 SWD 烧录。

## 仅枚举 RA USB Boot

先松开 MD 并短按 RST，检查共地和 SWD 接线。如果确认是全新空片且 ROM 已枚举，可按 [仓库空片首烧说明](https://github.com/dshanpi/DshanMCU-MRC/tree/uf2#烧录与查看) 使用 Type 6 工具。它只适用于已核对的 R7KA8T2LFLCAC。不要对未知数据执行空片安装或整片擦除。

若提示 SVD 缺失或 AP#2 WAIT，继续核对 CPU0、实际回读和启动日志。遇到 No ACK 或写入不一致时先停下排查。
