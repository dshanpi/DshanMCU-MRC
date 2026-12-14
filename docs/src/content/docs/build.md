---
title: 从源码编译与打包
description: 获取六个源码分支，在 Ubuntu 上编译普通镜像、生成 UF2 并使用匹配的 ELF 调试。
---

## 准备开发环境

建议 Ubuntu 24.04、Arm GNU Toolchain 13.2.1 和 Python 3.12。以下操作需要访问 GitHub。只想运行示例可直接 [下载已验证的 UF2](/DshanMCU-MRC/downloads/)。

```bash
sudo apt install git make gcc-arm-none-eabi libnewlib-arm-none-eabi python3-venv
git clone https://github.com/dshanpi/DshanMCU-MRC.git mrc
cd mrc
git branch -a
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r tools/requirements.txt
bash tools/bootstrap.sh
```

[main](https://github.com/dshanpi/DshanMCU-MRC/tree/main) 是基础诊断，[micro-ros](https://github.com/dshanpi/DshanMCU-MRC/tree/micro-ros) 增加电源话题，[dual-core](https://github.com/dshanpi/DshanMCU-MRC/tree/dual-core) 是双核例程。另有 [uf2](https://github.com/dshanpi/DshanMCU-MRC/tree/uf2)、[zephyr](https://github.com/dshanpi/DshanMCU-MRC/tree/zephyr)、[px4](https://github.com/dshanpi/DshanMCU-MRC/tree/px4)。不同分支使用独立构建目录，避免复用旧对象。

## 生成普通直烧镜像

在 main 工程中执行。`check-image` 比较 ELF 和 HEX、链接地址及复位向量，不写入板子。

```bash
make -C firmware -j4
python tools/bench.py check-image
```

生成的 `build/ra8t2.hex` 从 `0x02000000` 启动。直接烧录会覆盖引导器。如果要保留拖拽功能，请用下一节的方法。

## 生成可拖拽的应用

在仓库上级目录另开终端。完整克隆保留其他分支的 Git 对象，`variants.py` 从指定提交中提取源码并在临时目录重新链接。

```bash
git clone -b uf2 https://github.com/dshanpi/DshanMCU-MRC.git mrc-uf2
cd mrc-uf2
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r tools/requirements.txt
bash tools/bootstrap.sh
python uf2/test_pack.py
python uf2/variants.py main
python uf2/variants.py micro-ros
python uf2/variants.py dual-core
```

输出在 `build/variants/`。复制 `.uf2` 到 MRCBOOT，保留同名 `.elf` 供调试、`.bin` 供回读。工具按 [REVISIONS 中固定的提交](https://github.com/dshanpi/DshanMCU-MRC/blob/uf2/uf2/variants.py) 打包。自定义改动先提交到本地 Git，再更新对应提交号，未提交文件不会进入包。

Zephyr 的输入是 [重新链接的 ELF](/DshanMCU-MRC/zephyr/)。PX4 还需要 Arm C++ 头文件和 PX4 v1.16.0 源码，见 [打包说明](https://github.com/dshanpi/DshanMCU-MRC/tree/uf2)。

## 用匹配的 ELF 调试

将 [DAPLink 和器件包](/DshanMCU-MRC/daplink/) 准备好，在 uf2 分支执行。下面以已装 micro-ros.uf2 的板子为例。工具先核对应用标记、CRC、全量读回和向量表，再读取诊断变量。

```bash
python tools/verify_board.py --uf2-elf build/variants/micro-ros.elf --breakpoint
```

仅 main、micro-ros 诊断版支持这套探针命令。若提示镜像不匹配，先核对编译器、分支和实际烧入的版本。不要使用引导器的 ELF 读取应用状态。

## 维护手册

文档源码位于 main 的 [docs 目录](https://github.com/dshanpi/DshanMCU-MRC/tree/main/docs)。使用 Node.js 24 执行以下命令。构建脚本校验固件摘要和 UF2 内容，复制四份硬件图纸和引脚 CSV，并检查站内链接。主分支文档更新后由 GitHub Actions 部署。

```bash
cd docs
npm ci
npm run build
npm run preview
```
