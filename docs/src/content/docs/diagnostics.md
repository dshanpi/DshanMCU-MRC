---
title: 实测结果与故障排查
description: 根据枚举、串口、六轴和工业总线的现象排查问题，核对已验证的功能与待测项。
---

## 从现象开始

| 看到的现象 | 先检查什么 |
| --- | --- |
| 只有 RA USB Boot | 松开核心板 MD，短按 RST。空片按 [首次安装](/DshanMCU-MRC/daplink/) 处理 |
| 没有 MRCBOOT 盘 | 确认接底板 USB1 数据口，检查是否安装引导器，再按 [重入方法](/DshanMCU-MRC/uf2/) 操作 |
| 复制后 U 盘消失 | 自动重启时正常。看 UART2 是否出现校验成功和对应程序的启动信息 |
| 串口被占用、乱码或无输出 | 关闭其他串口助手，核对 115200 8N1、GND 和交叉接线。发送过 r 则复位退出 ROS 模式 |
| ROS 话题为空 | 先用 [七话题版](/DshanMCU-MRC/micro-ros/)，检查 Agent 所用 UART、域编号、best effort 和消息类型 |
| `IMU offline` | 检查共用 I²C 的 OLED 排线与 SDA、SCL。试用带 [总线恢复](/DshanMCU-MRC/zephyr/) 的版本 |
| `OLED=00` | 未焊屏时属预期。已装屏时检查供电、复位和地址 |
| `CAN-int=3,3` 但跨口失败 | 内部通道和线缆需分开验证，按 [J1 分步检查](/DshanMCU-MRC/fieldbus/) 排查 |
| `PHY-link=1,1` 但主站搜不到 | 核对正式 SII、ESI 和主站连接，参考 [EtherCAT 状态](/DshanMCU-MRC/ethercat/) |
| `I=-1`、电流为 NaN | 读取 [有效性位](/DshanMCU-MRC/power/)，不能将其视为已校准的零值 |

## 首板实测边界

以下记录对应单块 V1.0、USB 单独供电、无电机和舵机的开发台架。每份 UF2 都做了自动复位和全量回读。分支间功能不同。

| 实测项目 | 结果 | 证据 |
| --- | --- | --- |
| USB 拖拽 | 5 个应用回读匹配，实体 SW4 组合未实测 | [逐版本长度与 CRC](https://github.com/dshanpi/DshanMCU-MRC/blob/uf2/docs/results/uf2-variants.md) |
| IMU / SDRAM / RS485 | 自检 3F、32 MiB 零错、双向各 160 帧 | [台架记录](https://github.com/dshanpi/DshanMCU-MRC/blob/uf2/docs/results/uf2-fixture.txt) |
| SPI NOR | 实测 16 MiB，末扇区验证并恢复 | [NOR 日志](https://github.com/dshanpi/DshanMCU-MRC/blob/main/docs/results/nor-test.txt) |
| USB CDC | 96 条、21,048 字节回显一致 | [首板记录](https://github.com/dshanpi/DshanMCU-MRC/blob/main/docs/bringup.md) |
| ROS 2 | 七个话题和 Agent 重启恢复 | [订阅日志](https://github.com/dshanpi/DshanMCU-MRC/blob/uf2/docs/results/uf2-ros.txt) |
| 双核 | M85 和 M33 分别约 1 GHz 和 250 MHz | [时钟记录](https://github.com/dshanpi/DshanMCU-MRC/blob/dual-core/docs/results/dual.txt) |

仍待实测的项目包括 OLED 显示、J1 的稳定跨口通信、正式 EtherCAT 主站、电源计量标定、带载电机与编码器、W800 和超声测距。PX4 仅限桌面传感器台架。

## 提交问题

记录板卡版本、固件文件名与 SHA-256、供电方式、接线、复位后的完整启动日志和可重复步骤。移除串口序列号、账号和密钥后，可在 [GitHub Issues](https://github.com/dshanpi/DshanMCU-MRC/issues) 提交。
