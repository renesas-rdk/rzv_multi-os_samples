#ifndef MICROROS_TRANSPORTS__H
#define MICROROS_TRANSPORTS__H

#include <uxr/client/profile/transport/custom/custom_transport.h>
#include <uxr/client/transport.h>
#include "hal_data.h"

extern void *platform;
extern struct rpmsg_endpoint rpmsg_ept;
extern struct rpmsg_device *rpdev;
extern volatile int evt_svc_unbind;

int rpmsg_recv_callback(struct rpmsg_endpoint *ept, void *data, size_t len, uint32_t src, void *priv);
void rpmsg_service_unbind(struct rpmsg_endpoint * ept);
bool custom_transport_open(struct uxrCustomTransport * transport);
bool custom_transport_close(struct uxrCustomTransport * transport);
size_t custom_transport_write(struct uxrCustomTransport* transport, const uint8_t * buf, size_t len, uint8_t * error);
size_t custom_transport_read(struct uxrCustomTransport* transport, uint8_t* buf, size_t len, int timeout, uint8_t* err);

#endif  // MICROROS_TRANSPORTS__H
