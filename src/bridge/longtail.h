#ifndef S32_LONGTAIL_H
#define S32_LONGTAIL_H

#include <stddef.h>
#include <stdint.h>
#include <sys/socket.h>

int s32_network_disabled(void);
int s32_host_is_loopback(const char *host);
int s32_sockaddr_is_loopback(const struct sockaddr *address, socklen_t length);

void bridge_longtail_register(void);
void url_access_register(void);
void longtail_bridges_register(void);
void objc_longtail_init(void);
void objc_longtail_image_loaded(void);
void qt_capture_register(void);
void obsolete_register(void);
void mach_rest_register(void);
void ae_desc_register(void);
void dictionary_register(void);

#endif
