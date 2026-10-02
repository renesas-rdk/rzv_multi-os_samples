#include "openamp/open_amp.h"
#include "platform_info.h"
#include <microros_allocators.h>
#include "rsc_table.h"

/* New micro-ROS and Transport Includes */
#include <rmw_microros/rmw_microros.h>
#include <rcl/rcl.h>
#include <std_msgs/msg/string.h>
#include <rclc/rclc.h>
#include <rclc/executor.h>

#include <microros_transports.h>

#include <stdio.h>
#include <string.h>
#include <stdbool.h>

#include <hal_data.h>

#include <uxr/client/transport.h>
#include <uxr/client/util/time.h>
#include <rmw_microxrcedds_c/config.h>

/* Define buffer sizes */
#define RX_BUFFER_SIZE 4096
#define TX_BUFFER_SIZE 4096

#define SHUTDOWN_MSG     (0xEF56A55A)

/* RPMsg endpoint and buffers */
static uint8_t rx_buffer[RX_BUFFER_SIZE];
static size_t rx_length = 0;
static volatile bool message_received = false;

/* Callback function for receiving data via RPMsg */
int rpmsg_recv_callback(struct rpmsg_endpoint *ept, void *data, size_t len, uint32_t src, void *priv)
{
    if (len > RX_BUFFER_SIZE) {
        len = RX_BUFFER_SIZE;  // Handle buffer overflow
    }

    /* On reception of a shutdown we signal the application to terminate */
    if ((*(unsigned int *) data) == SHUTDOWN_MSG) {
        evt_svc_unbind = 1;
        return RPMSG_SUCCESS;
    }



    memcpy(rx_buffer, data, len);
    rx_length = len;
    message_received = true;  // Signal that a message has been received
    return RPMSG_SUCCESS;
}

/* Callback Function: rpmsg_service_unbind */
void rpmsg_service_unbind(struct rpmsg_endpoint * ept)
{
    (void) ept;
    rpmsg_destroy_ept(&rpmsg_ept);
    memset(&rpmsg_ept, 0x0, sizeof(struct rpmsg_endpoint));
    evt_svc_unbind = 1;
}

/* Custom transport open function */
bool custom_transport_open(struct uxrCustomTransport * transport)
{
    return is_rpmsg_ept_ready(&rpmsg_ept);
}

/* Custom transport close function
 * NOTE: micro-ROS calls this after rmw_uros_ping_agent() and in rclc_support_fini(),
 * so it must NOT destroy the RPMsg endpoint/vdev. They are released in main_task_entry(). */
bool custom_transport_close(struct uxrCustomTransport * transport)
{
    (void) transport;
    message_received = false;
    return true;
}

/* Custom transport write function */
size_t custom_transport_write(struct uxrCustomTransport* transport, const uint8_t* buf, size_t len, uint8_t* err)
{
    int ret = rpmsg_send(&rpmsg_ept, (void *)buf, len);
    if (ret < 0) {
        *err = 1;
        return 0;
    }
    return len;
}

/* Custom transport read function */
size_t custom_transport_read(struct uxrCustomTransport* transport, uint8_t* buf, size_t len, int timeout, uint8_t* err)
{
    int64_t start_time = timeout * 1000;

    while (!message_received) {
        vTaskDelay(pdMS_TO_TICKS(10)); // Polling delay of 10 ms
        start_time -= 10000;
        if (start_time <= 0) {
            *err = 0;  // Timeout error
            return 0;
        }
    }

    size_t copy_len = (rx_length > len) ? len : rx_length;
    memcpy(buf, rx_buffer, copy_len);
    message_received = false;

    return copy_len;
}
