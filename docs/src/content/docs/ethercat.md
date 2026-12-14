---
title: EtherCAT 双口联调
description: 区分 J3/J4 物理建链、ESC 初始化、过程 RAM 检查与真实主站的 OP 和 PDO 验证。
---

## 检查物理链路

仅在独立的首板台架上用网线将底板 J3、J4 直接互连。不要将两端同时接入同一生产网络。运行 [诊断固件](/DshanMCU-MRC/freertos/)，复位后等待几秒再读串口。

```text
PHY1=4F51E928 PHY2=4F51E928
PHY-link=1,1
```

两个 PHY 地址分别为 1 和 2，首板均建链到 100 Mbit/s 全双工。若只有一端为 1，先检查线缆和端口，再查看 PHY 状态寄存器。

## ESC 和 EEPROM 分别验证了什么

| 层次 | 首板结果 |
| --- | --- |
| 双 PHY | 已识别、建链 |
| U17 / AT24C16 | 初始 2048 字节全 FF，空配置下 ESC 报 0x1800 |
| 临时 SII | 加载测试配置后读到 TYPE A0、PDI 80，进入 INIT |
| 过程 RAM | 8 KiB 正反码写读，恢复原数据后零错误 |
| 主站联调 | 未验证 SAFE-OP、OP、周期 PDO 或分布式时钟 |

测试后已将 U17 恢复为全 FF，前后 SHA-256 相同。日常固件不会自动改写 U17。请勿把临时配置用于产品。

## 接入主站前

移除 J3/J4 互连线。准备与实际设备相符的厂商标识、产品码、版本、正式 SII 和对应 ESI。按设计确认端口方向，再连接独立主站。分步核对从站识别、状态迁移、PDO 映射和工作计数器，保留主站日志。

[ESC 实测日志](https://github.com/dshanpi/DshanMCU-MRC/blob/main/docs/results/esc-test.txt)　 [首板记录与恢复摘要](https://github.com/dshanpi/DshanMCU-MRC/blob/main/docs/bringup.md)
