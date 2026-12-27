#ifndef S32_STEAM_SERVERS_H
#define S32_STEAM_SERVERS_H

#include <stdint.h>

/* The parts of Steam's server browser that hand out objects and pointers */
void *s32_steam_response(uint32_t guest, char kind);
uint32_t s32_steam_request(void *host);
void *s32_steam_request_host(uint32_t handle);
void s32_steam_request_released(uint32_t handle);
uint32_t s32_steam_server_details(const void *host, uint32_t handle, uint32_t index);

#endif
