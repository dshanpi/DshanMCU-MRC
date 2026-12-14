---
title: micro-ROS 与 ROS 2 Jazzy
description: 连接 UART2 和 Jazzy Agent，订阅七个话题，确认传感器单位、读数有效性与断线重连。
---

## 从控制台切换到 ROS 2

烧入 [micro-ros.uf2](/DshanMCU-MRC/files/micro-ros.uf2)，按 [接线说明](/DshanMCU-MRC/quickstart/) 将 J13 的 UART2 接到主机。保持 115200 8N1。在串口助手中发送小写 `r`，看到 `micro-ROS serial mode` 后释放串口。普通 main 版只发布心跳和 IMU。

## 启动 Agent

以下示例假定 UART2 直接接在安装 Docker 的 Linux 主机上。在 [micro-ros 分支](https://github.com/dshanpi/DshanMCU-MRC/tree/micro-ros) 工程根目录执行，用实际设备名替换示例。建议用 `/dev/serial/by-id/` 里的稳定路径。

```bash
ls -l /dev/serial/by-id/
bash tools/agent.sh /dev/ttyUSB0
```

脚本使用 `microros/micro-ros-agent:jazzy`。已有本地镜像时可以设置 `AGENT_IMAGE`。另开一个配置好 ROS 2 Jazzy 的终端，使用相同的 ROS_DOMAIN_ID，按 best effort 订阅。

```bash
source /opt/ros/jazzy/setup.bash
ros2 topic list
ros2 topic echo --once --qos-reliability best_effort /ra8t2/heartbeat
ros2 topic echo --once --qos-reliability best_effort /ra8t2/imu/data_raw
ros2 topic echo --once --qos-reliability best_effort /ra8t2/power/invalid
```

## 七个话题

| 话题（均以 `/ra8t2/` 开头） | 类型 | 读法 |
| --- | --- | --- |
| heartbeat | UInt32 | 约每秒上报一次，数值随板级心跳递增 |
| imu/data_raw | Imu | `imu_link`，m/s² 与 rad/s，未融合姿态 |
| power/rail5_v_nominal | Float32 | 名义 5 V 换算值，单位 V |
| power/motor12_a | Float32 | 1、2 路电机电流，单位 A |
| power/motor34_a | Float32 | 3、4 路电机电流，单位 A |
| power/bus_a | Float32 | 母线电流，单位 A |
| power/invalid | UInt32 | 有效性位图，置位含义见 [电源采集](/DshanMCU-MRC/power/) |

USB 单独供电时三路电流实测均为 `NaN`，接收端要同时检查有限值和有效性位。请勿把缺失值写成零电流。

## 验证自动重连

保持板子运行，停止 Agent 再启动，重新订阅。实测重启前心跳 434、438、442，重启后 477、481、486，IMU 时间戳继续递增。[查看两轮原始记录](https://github.com/dshanpi/DshanMCU-MRC/blob/uf2/docs/results/uf2-ros.txt)

如果 UART2 接在 Windows、Agent 位于 Linux 虚拟机，可按 [跨主机验证脚本说明](https://github.com/dshanpi/DshanMCU-MRC/tree/micro-ros) 使用 SSH 与 PTY 转发。脚本会自行发送 `r`，运行前先复位到文本模式。
