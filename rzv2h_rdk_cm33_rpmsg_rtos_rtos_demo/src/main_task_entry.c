#include "main_task.h"
/* Main Task entry function */
/* pvParameters contains TaskHandle_t */
#include "openamp/open_amp.h"
#include "platform_info.h"
#include "rsc_table.h"

#define RECONNECT_FLG    (1)           /* 1:reconnect after exit, 0:disconnect after exit */
#define RECONNECT_DLY    (10000u)

extern void rpmsg_service_bind(struct rpmsg_device *rdev, const char *name, uint32_t dest);
extern int app (struct rpmsg_device * rdev, void * platform, unsigned long svcno);
extern int init_system (void);
void CA55_rpmsg_task(void *arg);
void rpmsg_task(void *arg);

TaskHandle_t CA55_task_id;
#ifdef BSP_SUPPORT_CORE_CM33
TaskHandle_t CR8_task_id;
#else
TaskHandle_t CM33_task_id;
#endif
TaskHandle_t *task_id;

typedef enum e_role_type
{
    MASTER = VIRTIO_DEV_DRIVER,
    SLAVE = VIRTIO_DEV_DEVICE,
} role_type_t;

struct rpmsg_task_arg{
    role_type_t role;
    rpmsg_target_t target;
    unsigned long rsc_id;
};

void rpmsg_task(void *arg)
{
    struct rpmsg_device * rpdev;
    void                * platform;
    struct rpmsg_task_arg * rpmsg_arg = arg;
    unsigned long         proc_id = rpmsg_arg->rsc_id;
    unsigned long         rsc_id  = rpmsg_arg->rsc_id;

    int ret;

    ret = platform_init(proc_id, rsc_id, rpmsg_arg->target, &platform);
    if (ret)
    {
        LPERROR("Failed to create remoteproc device.\n");
    }
    else
    {

        do
       {
            /* RTOS is Master, but this setting must remote in this release. */
            if(rpmsg_arg->role == VIRTIO_DEV_DEVICE){
                rpdev = platform_create_rpmsg_vdev(platform, 0x0U, VIRTIO_DEV_DEVICE, NULL, NULL);
            }
            else{
                rpdev = platform_create_rpmsg_vdev(platform, 0x0U, VIRTIO_DEV_DRIVER, NULL, rpmsg_service_bind);
            }

            if (!rpdev)
            {
                LPERROR("Fail, platform_create_rpmsg_vdev.\n");
                metal_log(METAL_LOG_INFO, "Fail, platform_create_rpmsg_vdev.");
                break;
            }

            /* Kick the application */
            (void) app(rpdev, platform, proc_id);

            LPRINTF("De-initializating remoteproc\n");
            platform_release_rpmsg_vdev(platform, rpdev);

            vTaskDelay(RECONNECT_DLY);
       } while (RECONNECT_FLG);

        platform_cleanup(platform);
    }

    vTaskDelete(NULL);
}

void main_task_entry(void *pvParameters)
{
    FSP_PARAMETER_NOT_USED(pvParameters);
    int ret;
    BaseType_t xReturned;
#ifdef TO_CA55
    struct rpmsg_task_arg CA55_arg;
#endif
    struct rpmsg_task_arg arg;
#ifdef BSP_SUPPORT_CORE_CM33
    char *task_name = "CR8 rpmsg task";
#else
    char *task_name = "CM33 rpmsg task";
#endif

    ret = init_system();
    if (ret)
    {
        LPERROR("Failed to init remoteproc device.\n");
        goto err1;
    }

#ifdef TO_CA55
    CA55_arg.role = SLAVE;
    CA55_arg.target = CA55_MASTER;
    task_id = &CA55_task_id;
    CA55_arg.rsc_id = 0;

    xReturned =
            xTaskCreate(rpmsg_task,
                        "CA55 rpmsg task",
                        0x200U,
                        &CA55_arg,
                        (tskIDLE_PRIORITY + 4),
                        &CA55_task_id);
    FSP_PARAMETER_NOT_USED(xReturned);
#endif

#ifdef BSP_SUPPORT_CORE_CM33
    arg.role = MASTER;
#if (TO_CR8_CORE == 0)
    arg.target = CR8_SLAVE_0;
#else
    arg.target = CR8_SLAVE_1;
#endif
    task_id = &CR8_task_id;
#else
    arg.role = SLAVE;
    arg.target = CM33_MASTER;
    task_id = &CM33_task_id;
#endif
    arg.rsc_id = 1;
    xReturned =
            xTaskCreate(rpmsg_task,
                        task_name,
                        0x200U,
                        &arg,
                        (tskIDLE_PRIORITY + 4),
                        task_id);
    FSP_PARAMETER_NOT_USED(xReturned);


    while(1){
        vTaskDelay(RECONNECT_DLY);
    }

err1:
    vTaskDelete(NULL);
}
