#pragma once

#include <stdint.h>

void ddb_stub_reset (void);
void ddb_stub_set_cache_dir (const char *dir);
void ddb_stub_set_item_flags (uint32_t flags);
void ddb_stub_set_tracknum (int tracknum);
