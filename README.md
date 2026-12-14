# RA8T2 异构双核实测

本分支的默认固件是独立双核例程。CPU0 在 FreeRTOS 上采集板载六轴数据，CPU1 裸机计算三轴加速度模的平方。CPU0 复算并逐帧检查结果和应答序号。两核缓存配置保持数据缓存关闭。电机保持禁能。完整低速外设诊断与 ROS 节点位于 [main](https://github.com/dshanpi/DshanMCU-MRC/tree/main)，本例没有启动那些任务。

## 构建

在 Ubuntu 24.04 上用 Arm GNU Toolchain 13.2.1 验证。脚本固定 CMSIS 6、Renesas FSP、FreeRTOS Kernel、micro_ros_arduino 和 TinyUSB 的 Git 提交。依赖按各自上游许可使用，下载需能访问 GitHub。

```sh
sudo apt install git make gcc-arm-none-eabi libnewlib-arm-none-eabi python3-venv
bash tools/bootstrap.sh
make -C firmware -j4
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r tools/requirements.txt
python tools/bench.py check-image
```


使用独立构建目录或干净检出，按 [主分支说明](https://github.com/dshanpi/DshanMCU-MRC/tree/main) 连接 J13 和安装 DFP。确认器件为 R7KA8T2LFLCAC 后执行

```sh
python tools/bench.py flash --target r7ka8t2lf
python tools/verify_dual.py COM81 --samples 15
```

| 资源 | 配置 |
|---|---|
| CPU0 | M85 1 GHz，0x02000000 向量，0x22080000 栈顶 |
| CPU1 | M33 250 MHz，0x02040000 向量，0x22100000 栈顶 |
| 共享区 | 0x22080000 起，单生产者、单消费者，DMB 和序号同步 |
| 时钟树 | 24 MHz / 3 × 250，PLL1P /2，ICLK、MRICLK 各 250 MHz，MRPCLK 125 MHz。切换前显式开启 SRAM 等待周期 |
| 测量 | 两路 DWT 周期计数器与主机单调时钟比较。M33 由 SysTick 每毫秒采样一次。主机 SWD 往返带来少量误差 |

[首板日志](docs/results/dual.txt) 包含约 15.85 秒的主机测量，CPU0 为 1000.023 MHz，CPU1 为 250.011 MHz。17 次序号和校验连续通过。此结果仅覆盖 USB 供电空载下的短时运行。长时温升、供电余量及全外设并发尚待验证。
