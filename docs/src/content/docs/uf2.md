---
title: 用 UF2 拖拽烧录
description: 识别 SW4、MD 和 RST，进入 MRCBOOT，复制 UF2 并确认自动重启。
---

## 准备应用文件

先从 [下载中心](/DshanMCU-MRC/downloads/) 保存一个 `.uf2` 文件到电脑。初次体验推荐 [micro-ros.uf2](/DshanMCU-MRC/files/micro-ros.uf2)。如果是空片或刚用普通 HEX 直烧过应用，先 [安装引导器](/DshanMCU-MRC/daplink/)。

## 找到两个按键

[底板正面图](/DshanMCU-MRC/pinout/) 上，J13 右边上下两枚按键中，**靠下的是 SW4**。下图是独立的核心板，顶边左侧为 MD，右侧为 RST。两块板的位号分开编号。

![核心板正面位号图，左上角 MD，右上角 RST](/DshanMCU-MRC/coreboard.png)

## 进入 MRCBOOT

1. 用 USB 数据线把底板 **USB1** 接到电脑，让核心板 **MD 保持松开**。
2. 按住底板 **SW4**，短按并松开核心板 **RST**，继续按住 SW4。
3. 等文件管理器出现 **MRCBOOT** 盘后松开 SW4。Windows 分配盘符可能需要数十秒。
4. 打开盘内 `INFO_UF2.TXT`，确认含有 `Board-ID: MRC-RA8T2-V10`。

实板已用调试器模拟 SW4 按下完成重入测试。实体按键组合仍待验证。出现 RA USB Boot 时，请检查是否按住了 MD。若电脑要求格式化，取消操作并核对盘名。

## 拖入并确认启动

只把选好的一个 `.uf2` 文件复制到 MRCBOOT 根目录，保持供电。引导器收齐数据后检查地址、向量和 CRC，写入片内 MRAM 并回读，随后自动复位。盘符消失属于正常现象。

```text
MRC UF2 loader v1
UF2 MRAM verified, reboot
```

打开 [UART2](/DshanMCU-MRC/quickstart/) 验证对应应用的第一行。换回原程序时，重新进入 MRCBOOT，复制原来的 UF2 即可。应用区域只存一份程序。

## 下载失败怎么办

- 出现 `UF2 error` 或红灯快闪时，确认文件是本板的 MRC 格式，再复位重试。下载文件可对照 [SHA256SUMS](/DshanMCU-MRC/files/SHA256SUMS)。
- U 盘是临时接收区，不能把它当备份盘。请勿复制 ZIP、ELF、HEX 或其他板卡的 UF2。
- 标准应用从 `0x02010000` 链接，最大有效长度为 384 KiB 减 16 字节。普通 `0x02000000` 镜像会覆盖引导器，不能直接改扩展名。
- 此开发引导器校验完整性，未提供签名校验和自动回滚。只使用可信固件。断电恢复尚未实测。
