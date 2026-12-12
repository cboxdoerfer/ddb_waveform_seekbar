#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <deadbeef/deadbeef.h>
#include "ddb_stub.h"

#define MAX_CONF_ENTRIES 128

typedef struct {
    char key[128];
    int val;
} conf_entry_t;

static conf_entry_t conf_entries[MAX_CONF_ENTRIES];
static int conf_count = 0;
static char stub_cache_dir[512] = "";
static uint32_t stub_item_flags = 0;
static int stub_tracknum = 0;

void
ddb_stub_reset (void)
{
    conf_count = 0;
    stub_cache_dir[0] = '\0';
    stub_item_flags = 0;
    stub_tracknum = 0;
}

void
ddb_stub_set_cache_dir (const char *dir)
{
    if (dir) {
        strncpy (stub_cache_dir, dir, sizeof (stub_cache_dir) - 1);
        stub_cache_dir[sizeof (stub_cache_dir) - 1] = '\0';
    }
    else {
        stub_cache_dir[0] = '\0';
    }
}

void
ddb_stub_set_item_flags (uint32_t flags)
{
    stub_item_flags = flags;
}

void
ddb_stub_set_tracknum (int tracknum)
{
    stub_tracknum = tracknum;
}

static uintptr_t
stub_mutex_create (void)
{
    pthread_mutex_t *m = calloc (1, sizeof (pthread_mutex_t));
    pthread_mutex_init (m, NULL);
    return (uintptr_t)m;
}

static void
stub_mutex_free (uintptr_t mtx)
{
    if (!mtx) {
        return;
    }
    pthread_mutex_t *m = (pthread_mutex_t *)mtx;
    pthread_mutex_destroy (m);
    free (m);
}

static int
stub_mutex_lock (uintptr_t mtx)
{
    return pthread_mutex_lock ((pthread_mutex_t *)mtx);
}

static int
stub_mutex_unlock (uintptr_t mtx)
{
    return pthread_mutex_unlock ((pthread_mutex_t *)mtx);
}

static void stub_conf_lock (void) {}
static void stub_conf_unlock (void) {}

static int
stub_conf_get_int (const char *key, int def)
{
    for (int i = 0; i < conf_count; i++) {
        if (!strcmp (conf_entries[i].key, key)) {
            return conf_entries[i].val;
        }
    }
    return def;
}

static void
stub_conf_set_int (const char *key, int val)
{
    for (int i = 0; i < conf_count; i++) {
        if (!strcmp (conf_entries[i].key, key)) {
            conf_entries[i].val = val;
            return;
        }
    }
    if (conf_count < MAX_CONF_ENTRIES) {
        strncpy (conf_entries[conf_count].key, key, sizeof (conf_entries[conf_count].key) - 1);
        conf_entries[conf_count].key[sizeof (conf_entries[conf_count].key) - 1] = '\0';
        conf_entries[conf_count].val = val;
        conf_count++;
    }
}

static const char *
stub_get_system_dir (int dir_id)
{
    if (dir_id == DDB_SYS_DIR_CACHE) {
        return stub_cache_dir;
    }
    return "";
}

static uint32_t
stub_pl_get_item_flags (DB_playItem_t *it)
{
    (void)it;
    return stub_item_flags;
}

static int
stub_pl_find_meta_int (DB_playItem_t *it, const char *key, int def)
{
    (void)it;
    if (key && !strcmp (key, ":TRACKNUM")) {
        return stub_tracknum;
    }
    return def;
}

static DB_functions_t stub_ddb = {
    .mutex_create = stub_mutex_create,
    .mutex_free = stub_mutex_free,
    .mutex_lock = stub_mutex_lock,
    .mutex_unlock = stub_mutex_unlock,
    .conf_lock = stub_conf_lock,
    .conf_unlock = stub_conf_unlock,
    .conf_get_int = stub_conf_get_int,
    .conf_set_int = stub_conf_set_int,
    .get_system_dir = stub_get_system_dir,
    .pl_get_item_flags = stub_pl_get_item_flags,
    .pl_find_meta_int = stub_pl_find_meta_int,
};

DB_functions_t *deadbeef = &stub_ddb;
