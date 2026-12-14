---
title: 1 GHz 异构双核
description: 在 Cortex-M85 上运行 FreeRTOS，让 Cortex-M33 计算加速度模平方，核对应答和双核频率。
---

## 三分钟验证双核

1. 下载 [dual-core.uf2](/DshanMCU-MRC/files/dual-core.uf2)，通过 [MRCBOOT](/DshanMCU-MRC/uf2/) 更新。
2. 打开 [UART2](/DshanMCU-MRC/quickstart/)，用 115200 8N1 接收文本，观察至少三行。
3. 轻轻改变板子姿态，检查序号持续递增、每一行 `seq` 与 `ack` 一致。静止时 `mg2` 接近一百万，平缓转动并不一定显著改变模长。

```text
MRC M85=1000MHz cycles=1000000000 ms=30757 M33=410FD214 ms=30763 IMU=6A ST=3F mg2=1022897 seq=31 ack=31 errors=0 fault=0
```

`M33=410FD214` 是 CPU 标识。两个 `ms` 分别来自两核节拍。`errors` 记录应答超时或计算不一致，`fault` 记录从核异常。

## 两个核心如何分工

| 资源 | 使用方式 |
| --- | --- |
| CPU0 / M85 | FreeRTOS，1 GHz。读取三轴加速度，提交序号并复算结果 |
| CPU1 / M33 | 裸机，250 MHz。读取 x、y、z，计算 x² + y² + z²，返回结果和应答序号 |
| 共享 SRAM | `0x22080000` 起，单生产者与单消费者，内存屏障保证写入顺序 |
| 启动向量 | UF2 的 CPU0 在 `0x02010000`，CPU1 固定在 `0x02040000` |

## 如何测得主频

24 MHz 晶振经 PLL 分频和倍频，M85 目标为 1 GHz。提频前先配置 SRAM 等待周期。将两个 DWT 周期计数器与主机单调时钟比较，约 15.85 秒测得 **1000.023 MHz 和 250.011 MHz**。

该结果对应 USB 供电、空载、数据缓存关闭的独立示例。主控诊断版保持 100 MHz。尚未验证长时温升和全部外设并发。

[双核源码与直烧测频方法](https://github.com/dshanpi/DshanMCU-MRC/tree/dual-core)　 [原始测频记录](https://github.com/dshanpi/DshanMCU-MRC/blob/dual-core/docs/results/dual.txt)
