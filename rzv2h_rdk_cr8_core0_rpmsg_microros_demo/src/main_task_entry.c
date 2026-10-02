/*
* Copyright (c) 2020 - 2026 Renesas Electronics Corporation
* SPDX-License-Identifier: BSD-3-Clause
*/

#include "main_task.h"

#include "openamp/open_amp.h"
#include "platform_info.h"
#include "rsc_table.h"

#include <microros_allocators.h>
#include "microros_transports.h"

#include <rmw_microros/rmw_microros.h>
#include <rcl/rcl.h>
#include <rcl/error_handling.h>
#include <rclc/rclc.h>

#include <std_msgs/msg/int32.h>

#include <string.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdarg.h>

/* UART (log) */
void uart_callback (uart_callback_args_t * p_args);

#define UART_BUFFER_SIZE 256
#define UART_TX_TIMEOUT_MS 100

/* Static buffer: R_SCI_B_UART_Write() is non-blocking and transmits from this
 * buffer in the ISR, so it must stay valid until UART_EVENT_TX_COMPLETE. */
static char uart_tx_buffer[UART_BUFFER_SIZE];
static volatile bool uart_tx_busy = false;

static void uart_send_string(const char *format, ...)
{
    /* Wait for previous transmission to finish before reusing the buffer */
    uint32_t wait_ms = 0;
    while (uart_tx_busy && (wait_ms < UART_TX_TIMEOUT_MS))
    {
        vTaskDelay(pdMS_TO_TICKS(1));
        wait_ms++;
    }

    va_list args;
    va_start(args, format);
    int len = vsnprintf(uart_tx_buffer, sizeof(uart_tx_buffer), format, args);
    va_end(args);

    if (len <= 0)
    {
        return;
    }
    if (len >= (int)sizeof(uart_tx_buffer) - 1)
    {
        len = (int)sizeof(uart_tx_buffer) - 2;
    }

    /* Convert trailing "\n" to "\r\n" so the terminal returns to column 0 */
    if ((uart_tx_buffer[len - 1] == '\n') && ((len < 2) || (uart_tx_buffer[len - 2] != '\r')))
    {
        uart_tx_buffer[len - 1] = '\r';
        uart_tx_buffer[len]     = '\n';
        len++;
    }

    uart_tx_busy = true;
    if (FSP_SUCCESS != R_SCI_B_UART_Write(&g_uart0_ctrl, (uint8_t *)uart_tx_buffer, (uint32_t)len))
    {
        uart_tx_busy = false;
    }
}

/* Delay helper */
#define sleep_ms(X) R_BSP_SoftwareDelay((X), BSP_DELAY_UNITS_MILLISECONDS)

/* --------- RPMsg/OpenAMP --------- */
volatile int evt_svc_unbind = 0;

void *platform = NULL;
struct rpmsg_endpoint rpmsg_ept;
struct rpmsg_device *rpdev = NULL;

/* --------- micro-ROS globals --------- */
static rcl_node_t node;
static rclc_support_t support;
static rcl_allocator_t allocator;

static rcl_publisher_t hb_publisher;
static std_msgs__msg__Int32 hb_msg;

/* ---- Helpers ---- */
static inline uint32_t get_time_since_boot_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

/* ---- micro-ROS init & heartbeat publisher ---- */
static void init_micro_ros_and_run_heartbeat(void)
{
    /* 1) Transport (custom RPMsg) for micro-ROS */
    rmw_uros_set_custom_transport(
        false,
        (void *) NULL,
        custom_transport_open,
        custom_transport_close,
        custom_transport_write,
        custom_transport_read
    );

    /* 2) Custom allocator for embedded */
    rcl_allocator_t custom_allocator = rcutils_get_zero_initialized_allocator();
    custom_allocator.allocate      = microros_allocate;
    custom_allocator.deallocate    = microros_deallocate;
    custom_allocator.reallocate    = microros_reallocate;
    custom_allocator.zero_allocate = microros_zero_allocate;

    if (!rcutils_set_default_allocator(&custom_allocator))
    {
        uart_send_string("[CR8] rcutils_set_default_allocator failed\n");
        return;
    }

    allocator = rcl_get_default_allocator();

    /* Wait for micro-ROS agent on Linux side before creating the session */
    uart_send_string("[CR8] Waiting for micro-ROS agent...\n");
    while (RMW_RET_OK != rmw_uros_ping_agent(1000, 1))
    {
        if (evt_svc_unbind)
        {
            return;
        }
        uart_send_string("[CR8] Agent not responding, retry\n");
    }
    uart_send_string("[CR8] Agent found\n");

    /* 3) rclc support + node */
    rcl_ret_t rc = rclc_support_init(&support, 0, NULL, &allocator);
    if (rc != RCL_RET_OK)
    {
        uart_send_string("[CR8] rclc_support_init failed: %d\n", rc);
        return;
    }
    uart_send_string("[CR8] rclc_support_init OK\n");

    rc = rclc_node_init_default(&node, "cr8_node", "", &support);
    if (rc != RCL_RET_OK)
    {
        uart_send_string("[CR8] rclc_node_init_default failed: %d\n", rc);
        rclc_support_fini(&support);
        return;
    }
    uart_send_string("[CR8] Node cr8_node created\n");

    /* 4) Publisher: /cr8/heartbeat (std_msgs/Int32) */
    rc = rclc_publisher_init_default(
            &hb_publisher,
            &node,
            ROSIDL_GET_MSG_TYPE_SUPPORT(std_msgs, msg, Int32),
            "/cr8/heartbeat");
    if (rc != RCL_RET_OK)
    {
        uart_send_string("[CR8] init publisher failed: %d\n", rc);
        rcl_node_fini(&node);
        rclc_support_fini(&support);
        return;
    }

    std_msgs__msg__Int32__init(&hb_msg);
    hb_msg.data = 0;

    uart_send_string("[CR8] Heartbeat publisher ready on /cr8/heartbeat\n");

    /* 5) Loop publish 10 Hz */
    const TickType_t period_ticks = pdMS_TO_TICKS(100); /* 100 ms -> 10 Hz */
    TickType_t last_wake = xTaskGetTickCount();

    while (true)
    {
        hb_msg.data++;

        if (evt_svc_unbind)
        {
            /* we got a shutdown request, exit */
            uart_send_string("[CR8] Stop the CR8 application\n");
            break;
        }

        rc = rcl_publish(&hb_publisher, &hb_msg, NULL);
        if (rc != RCL_RET_OK)
        {
            uart_send_string("[CR8] Publish heartbeat failed: %d\n", rc);
        }
        else if ((hb_msg.data % 50) == 0)
        {
            uart_send_string("[CR8] Heartbeat #%ld (uptime=%lu ms)\n",
                             (long)hb_msg.data,
                             (unsigned long)get_time_since_boot_ms());
        }

        vTaskDelayUntil(&last_wake, period_ticks);
    }

    (void)rcl_publisher_fini(&hb_publisher, &node);
    (void)rcl_node_fini(&node);
    (void)rclc_support_fini(&support);
}

/* ---- FreeRTOS hook ---- */
void vApplicationStackOverflowHook(TaskHandle_t xTask, char *pcTaskName)
{
    (void)xTask;
    (void)pcTaskName;
    taskDISABLE_INTERRUPTS();
    for (;;);
}

/* ---- UART callback  ---- */
void uart_callback (uart_callback_args_t * p_args)
{
    if ((NULL != p_args) && (UART_EVENT_TX_COMPLETE == p_args->event))
    {
        uart_tx_busy = false;
    }
}

/* ---- Main Task Entry (CR8) ---- */
void main_task_entry(void *pvParameters)
{
    /* Give this task an FPU context: FreeRTOS CR8 port saves VFP registers on
     * context switch only for tasks that call this (configUSE_TASK_FPU_SUPPORT == 1).
     * micro-ROS/newlib use VFP registers (double math, register spills). */
    portTASK_USES_FLOATING_POINT();

    unsigned long proc_id = *((unsigned long*)pvParameters);
    unsigned long rsc_id  = *((unsigned long*)pvParameters);

    /* sleep 30 second for waiting A55 init clock done */
//    vTaskDelay(pdMS_TO_TICKS(30000));

    R_SCI_B_UART_Open(&g_uart0_ctrl, &g_uart0_cfg);
    vTaskDelay(pdMS_TO_TICKS(1000));

    uart_send_string("[CR8] Start main_task_entry\n");

    /* Init OpenAMP/RPMsg for custom transport */
    if (init_system() || platform_init(proc_id, rsc_id, &platform))
    {
        uart_send_string("[CR8] platform_init failed\n");
        goto err;
    }

    rpdev = platform_create_rpmsg_vdev(platform, 0x0U, VIRTIO_DEV_DEVICE, NULL, NULL);
    if (!rpdev)
    {
        uart_send_string("[CR8] create_vdev failed\n");
        goto err_cleanup_platform;
    }

    if (rpmsg_create_ept(&rpmsg_ept,
                         rpdev,
                         CFG_RPMSG_SVC_NAME0,
                         0x0U,
                         0x0U,
                         rpmsg_recv_callback,
                         rpmsg_service_unbind))
    {
        uart_send_string("[CR8] rpmsg_create_ept failed\n");
        goto err_cleanup_platform;
    }

    while (!is_rpmsg_ept_ready(&rpmsg_ept))
    {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    uart_send_string("[CR8] RPMsg endpoint ready\n");

    init_micro_ros_and_run_heartbeat();

    /* Release RPMsg resources (not done in custom_transport_close) */
    rpmsg_destroy_ept(&rpmsg_ept);
    platform_release_rpmsg_vdev(platform, rpdev);

err_cleanup_platform:
    platform_cleanup(platform);
err:
    vTaskDelete(NULL);
}

/* Fix __dso_handle / __fini when link C++ */
void *__dso_handle __attribute__((weak)) = 0;
void _init(void) __attribute__((weak));
void _init(void) {}
void _fini(void) __attribute__((weak));
void _fini(void) {}
