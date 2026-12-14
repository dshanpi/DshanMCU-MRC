#include "board.h"
#include "FreeRTOS.h"
#include "task.h"
#include <errno.h>
#include <ctype.h>
#include <unistd.h>
#include <rcl/rcl.h>
#include <rclc/rclc.h>
#include <rmw_microros/rmw_microros.h>
#include <std_msgs/msg/u_int32.h>
#include <sensor_msgs/msg/imu.h>
#include <std_msgs/msg/float32.h>
#include <math.h>
#include <uxr/client/profile/transport/custom/custom_transport.h>

/* The pinned Jazzy archive uses newlib's earlier C-locale table pointer ABI. */
const char *const __ctype_ptr__ = _ctype_;

static bool open_link(struct uxrCustomTransport *link) { (void)link; return board_status.uart_ok; }
static bool close_link(struct uxrCustomTransport *link) { (void)link; return true; }
static size_t send_link(struct uxrCustomTransport *link, const uint8_t *data, size_t len, uint8_t *error)
{
    (void)link;
    size_t n = uart_write(data,len);
    *error = n != len;
    return n;
}
static size_t recv_link(struct uxrCustomTransport *link, uint8_t *data, size_t len, int timeout, uint8_t *error)
{
    (void)link;
    *error = 0;
    return uart_read(data,len,timeout);
}

/* This archive was built against a 32-bit time_t. Current newlib's
 * struct timespec is larger than the 8 bytes allocated by XRCE callers. */
struct uros_time32 { int32_t seconds, nanoseconds; };
int uros_clock_gettime32(int id, struct uros_time32 *ts)
{
    (void)id;
    TimeOut_t sample;
    vTaskSetTimeOutState(&sample);
    uint64_t ms = ((uint64_t)(uint32_t)sample.xOverflowCount << 32) | sample.xTimeOnEntering;
    ts->seconds = (int32_t)(ms/1000);
    ts->nanoseconds = (int32_t)((ms%1000)*1000000);
    return 0;
}
int usleep(useconds_t us)
{
    if (us) vTaskDelay((us-1U)/1000U + 1U);
    return 0;
}
/* newlib allocator used by rcl. A fixed arena stays separate from FreeRTOS and exception stacks. */
void *_sbrk(ptrdiff_t increment)
{
    static uint8_t arena[96*1024] __attribute__((aligned(8)));
    static ptrdiff_t used;
    if (increment < -used || increment > (ptrdiff_t)sizeof(arena)-used) {
        errno = ENOMEM;
        return (void *)-1;
    }
    void *old = arena + used;
    used += increment;
    return old;
}

static bool publish_imu(rcl_publisher_t *pub)
{
    static char frame[]="imu_link";
    sensor_msgs__msg__Imu imu={0};
    imu.header.frame_id.data=frame;
    imu.header.frame_id.size=sizeof frame-1;
    imu.header.frame_id.capacity=sizeof frame;
    imu.orientation_covariance[0]=-1; /* No attitude estimator. */
    int32_t a[3],g[3];
    taskENTER_CRITICAL();
    for (unsigned i=0;i<3;++i) {
        a[i]=board_status.accel_mg[i];
        g[i]=board_status.gyro_mdps[i];
    }
    taskEXIT_CRITICAL();
    if (rmw_uros_epoch_synchronized()) {
        int64_t ns=rmw_uros_epoch_nanos();
        imu.header.stamp.sec=(int32_t)(ns/1000000000LL);
        imu.header.stamp.nanosec=(uint32_t)(ns%1000000000LL);
    }
    const double scale=3.141592653589793/180000.0;
    imu.angular_velocity.x=g[0]*scale;
    imu.angular_velocity.y=g[1]*scale;
    imu.angular_velocity.z=g[2]*scale;
    imu.linear_acceleration.x=a[0]*0.00980665;
    imu.linear_acceleration.y=a[1]*0.00980665;
    imu.linear_acceleration.z=a[2]*0.00980665;
    return rcl_publish(pub,&imu,NULL)==RCL_RET_OK;
}
/* Invalid ADC samples are represented by NaN. This is not a battery monitor. */
static bool publish_power(rcl_publisher_t *pub)
{
    std_msgs__msg__UInt32 flags;
    std_msgs__msg__Float32 sample[4];
    taskENTER_CRITICAL();
    flags.data=analog.invalid;
    sample[0].data=(flags.data&64U)?NAN:analog.rail_mv*0.001f;
    for (unsigned i=0;i<3;i++) {
        int32_t current=analog.current_ma[i];
        sample[i+1].data=current<0?NAN:current*0.001f;
    }
    taskEXIT_CRITICAL();
    if (rcl_publish(pub,&flags,NULL)!=RCL_RET_OK) return false;
    for (unsigned i=0;i<4;++i)
        if (rcl_publish(pub+i+1,&sample[i],NULL)!=RCL_RET_OK) return false;
    return true;
}
static void connected_session(void)
{
    rcl_allocator_t allocator = rcl_get_default_allocator();
    rclc_support_t support = {0};
    if (rclc_support_init(&support,0,NULL,&allocator) != RCL_RET_OK) return;
    rmw_context_t *context = rcl_context_get_rmw_context(&support.context);
    if (context) (void)rmw_uros_set_context_entity_destroy_session_timeout(context,0);
    rcl_node_t node = rcl_get_zero_initialized_node();
    rcl_publisher_t pub = rcl_get_zero_initialized_publisher();
    if (rclc_node_init_default(&node,"ra8t2","",&support) == RCL_RET_OK) {
        if (rclc_publisher_init_best_effort(&pub,&node,ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs,msg,UInt32),
                                             "/ra8t2/heartbeat") == RCL_RET_OK) {
            rcl_publisher_t imu_pub=rcl_get_zero_initialized_publisher();
            bool has_imu=board_status.imu_ok && rclc_publisher_init_best_effort(&imu_pub,&node,
                ROSIDL_GET_MSG_TYPE_SUPPORT(sensor_msgs,msg,Imu),"/ra8t2/imu/data_raw")==RCL_RET_OK;
            static const char *const topics[]={
                "/ra8t2/power/invalid","/ra8t2/power/rail5_v_nominal",
                "/ra8t2/power/motor12_a","/ra8t2/power/motor34_a","/ra8t2/power/bus_a"
            };
            rcl_publisher_t power[5]={0};
            unsigned count=0;
            while (count<5) {
                const rosidl_message_type_support_t *type=count?
                    ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs,msg,Float32):
                    ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs,msg,UInt32);
                if (rclc_publisher_init_best_effort(&power[count],&node,type,topics[count])!=RCL_RET_OK)
                    break;
                count++;
            }
            (void)rmw_uros_sync_session(250);
            board_status.ros_online = 1;
            uint32_t last=0;
            do {
                std_msgs__msg__UInt32 msg = {.data = board_status.heartbeat};
                if (rcl_publish(&pub,&msg,NULL) != RCL_RET_OK) break;
                if (count==5 && !publish_power(power)) break;
                ++board_status.published;
                if (has_imu && board_status.imu_samples!=last) {
                    last=board_status.imu_samples;
                    if (!publish_imu(&imu_pub)) break;
                }
                vTaskDelay(pdMS_TO_TICKS(1000));
            } while (rmw_uros_ping_agent(150,1) == RMW_RET_OK);
            board_status.ros_online = 0;
            while (count) {
                rcl_ret_t rc=rcl_publisher_fini(&power[--count],&node);
                (void)rc;
            }
            if (has_imu) {
                rcl_ret_t rc=rcl_publisher_fini(&imu_pub,&node);
                (void)rc;
            }
            rcl_ret_t result = rcl_publisher_fini(&pub,&node);
            (void)result;
        }
        rcl_ret_t result = rcl_node_fini(&node);
        (void)result;
    }
    (void)rclc_support_fini(&support);
}
void ros_task(void *arg)
{
    (void)arg;
    rmw_uros_set_custom_transport(true,NULL,open_link,close_link,send_link,recv_link);
    for (;;) {
        if (rmw_uros_ping_agent(150,2) == RMW_RET_OK) connected_session();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
