#pragma once
#include "online_feed.h"
#include "cJSON.h"
#include "nvs.h"

void online_start(nvs_handle_t store);
void online_status(cJSON *obj, bool online);
const char *online_request(const char *command, const char *file_id);
const uint8_t *online_target(void);
bool local_connected(void);
const char *local_ota_begin(void);
const char *ota_install_remote(const OnlineOffer *offer, uint32_t offset,
                               bool (*read)(void *, uint8_t *, size_t), void *ctx);
