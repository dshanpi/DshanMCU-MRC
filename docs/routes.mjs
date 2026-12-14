export const site = 'https://dshanpi.github.io';
export const base = '/DshanMCU-MRC';
export const repository = 'https://github.com/dshanpi/DshanMCU-MRC';
export const sidebar = [
  { label: '上手指南', items: [
    { slug: 'index', label: '开始使用 DShanMCU-MRC' },
    { slug: 'quickstart', label: '接线与首次上电' },
    { slug: 'uf2', label: '用 UF2 拖拽烧录' },
    { slug: 'daplink', label: '用 DAPLink 安装引导器' },
  ] },
  { label: '系统与示例', items: [
    { slug: 'freertos', label: 'FreeRTOS 外设诊断' },
    { slug: 'micro-ros', label: 'micro-ROS 与 ROS 2 Jazzy' },
    { slug: 'dual-core', label: '1 GHz 异构双核' },
    { slug: 'zephyr', label: 'Zephyr 板级移植' },
    { slug: 'px4', label: 'PX4 六轴传感器台架' },
  ] },
  { label: '硬件与接口', items: [
    { slug: 'pinout', label: '接口定位与引脚查询' },
    { slug: 'sensors', label: '六轴、存储与 OLED' },
    { slug: 'power', label: '电源、电机与编码器' },
    { slug: 'fieldbus', label: 'RS485、CAN FD 与 CANopen' },
    { slug: 'ethercat', label: 'EtherCAT 双口联调' },
  ] },
  { label: '下载与维护', items: [
    { slug: 'downloads', label: '固件、图纸与资料下载' },
    { slug: 'diagnostics', label: '实测结果与故障排查' },
    { slug: 'build', label: '从源码编译与打包' },
  ] },
];
