"""Run a serial micro-ROS hardware test from Windows using the build VM's Jazzy Agent."""
import argparse
import getpass
import re
import shlex
import os
from pathlib import Path
import time
import threading
import paramiko
import serial
from serial.tools.list_ports import comports

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('port')
parser.add_argument('--host', required=True)
parser.add_argument('--user', required=True)
parser.add_argument('--reconnect', action='store_true')
args = parser.parse_args()
if not re.fullmatch('[A-Za-z0-9_-]+',args.user):
    parser.error('Invalid SSH login name')
image = shlex.quote(os.environ.get('AGENT_IMAGE','microros/micro-ros-agent:jazzy'))
if not any(p.device == args.port and p.vid == 0x34b7 for p in comports()):
    raise SystemExit('USBToolBox port not found')
client = paramiko.SSHClient()
client.load_host_keys(os.path.expanduser('~/.ssh/known_hosts'))
client.connect(args.host, username=args.user, password=os.environ.get('RA8_VM_PASSWORD') or getpass.getpass(),
               allow_agent=False, look_for_keys=False, timeout=8)

def command(cmd):
    _, out, err = client.exec_command(cmd, timeout=35)
    answer = out.read().decode().strip()
    errors = err.read().decode().strip()
    if out.channel.recv_exit_status():
        raise RuntimeError(answer + errors)
    return answer

link = f'/home/{args.user}/ra8t2/build/uart-{os.getpid()}.pty'
chan = client.get_transport().open_session()
chan.exec_command('exec socat - PTY,link=' + link + ',rawer,echo=0')
done = threading.Event()
container = None
def bridge():
    while not done.is_set():
        if chan.recv_ready():
            uart.write(chan.recv(2048))
        data = uart.read(max(1,uart.in_waiting))
        if data:
            chan.sendall(data)

def subscribe():
    return command(f"""sudo -n docker exec {container} bash -c 'set -o pipefail
. /opt/ros/jazzy/setup.sh
timeout 18 python3 -c "
import rclpy
from rclpy.qos import qos_profile_sensor_data
from std_msgs.msg import UInt32,Float32
from sensor_msgs.msg import Imu
rclpy.init()
n=rclpy.create_node(\\\"ra8t2_test\\\")
samples=[]
imu=[]
power=[[] for _ in range(5)]
keys=[\\\"invalid\\\",\\\"rail5_v_nominal\\\",\\\"motor12_a\\\",\\\"motor34_a\\\",\\\"bus_a\\\"]
rails=[n.create_subscription(Float32 if i else UInt32,\\\"/ra8t2/power/\\\"+key,power[i].append,qos_profile_sensor_data) for i,key in enumerate(keys)]
sub=n.create_subscription(UInt32,\\\"/ra8t2/heartbeat\\\",lambda msg: samples.append(msg.data),qos_profile_sensor_data)
imu_sub=n.create_subscription(Imu,\\\"/ra8t2/imu/data_raw\\\",imu.append,qos_profile_sensor_data)
while len(samples)<3 or len(imu)<2 or not all(power): rclpy.spin_once(n,timeout_sec=1)
for v in samples: print(\\\"data:\\\",v)
for i,key in enumerate(keys): print(key,power[i][-1].data)
assert power[1][-1].data>0
for m in imu[:2]:
    print(m.header.frame_id,m.header.stamp,m.linear_acceleration,m.angular_velocity)
    assert m.header.frame_id==\\\"imu_link\\\" and m.orientation_covariance[0]==-1
    assert m.header.stamp.sec>0
assert imu[0].header.stamp!=imu[1].header.stamp
n.destroy_node()
rclpy.shutdown()
"'""")

try:
    tty = command(f'for i in {{1..30}}; do test -c {link} && readlink -f {link} && exit 0; sleep 0.1; done; exit 1')
    if not re.fullmatch(r'/dev/pts/[0-9]+',tty):
        raise RuntimeError(tty)
    container = command(f'sudo -n docker run -d --network none --mount type=bind,src={tty},dst=/tmp/board-tty '
                        f'{image} serial -D /tmp/board-tty -b 115200 -v 4')
    with serial.Serial(args.port,115200,timeout=0.003,write_timeout=1) as uart:
        uart.reset_input_buffer()
        uart.timeout = 2.7
        if b'beat=' not in uart.read_until(b'beat='):
            raise RuntimeError('Reset to UART2 console first')
        uart.write(b'r')
        if not uart.read_until(b'micro-ROS serial mode\r\n').endswith(b'micro-ROS serial mode\r\n'):
            raise RuntimeError('No mode acknowledgement')
        uart.timeout = 0.003
        worker = threading.Thread(target=bridge, daemon=True)
        worker.start()
        try:
            report = ''
            for attempt in range(1 + int(args.reconnect)):
                if attempt:
                    command(f'sudo -n docker stop -t 1 {container}')
                    time.sleep(3)
                    command(f'sudo -n docker start {container}')
                time.sleep(2)
                topic = subscribe()
                report += f'Agent session {attempt+1}\n{topic}\n'
                print(topic, flush=True)
                values = [int(line.split()[1]) for line in topic.splitlines() if line.startswith('data: ')]
                if len(values)<3 or not all(a<b for a,b in zip(values, values[1:])):
                    raise RuntimeError('Expected three increasing values')
                Path('build/ros-hardware.log').write_text(report)
        finally:
            done.set()
            worker.join(1)
finally:
    if container:
        logs = command(f'sudo -n docker logs --tail 30 {container} 2>&1')
        print(logs[-1500:])
        command(f'sudo -n docker rm -f {container}')
    chan.close()
    client.close()
