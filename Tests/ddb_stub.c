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

static const float *mock_pcm_samples = NULL;
static size_t mock_pcm_frames = 0;
static int mock_pcm_channels = 0;
static int mock_pcm_samplerate = 44100;
static float mock_pcm_duration = 0.0f;
static int mock_pcm_max_read_bytes = 0;
static int mock_pcm_fail_init = 0;

typedef struct {
    DB_fileinfo_t info;
    size_t byte_pos;
} mock_fileinfo_t;

void
ddb_stub_reset (void)
{
    conf_count = 0;
    stub_cache_dir[0] = '\0';
    stub_item_flags = 0;
    stub_tracknum = 0;
    mock_pcm_samples = NULL;
    mock_pcm_frames = 0;
    mock_pcm_channels = 0;
    mock_pcm_samplerate = 44100;
    mock_pcm_duration = 0.0f;
    mock_pcm_max_read_bytes = 0;
    mock_pcm_fail_init = 0;
}

void
ddb_stub_set_mock_pcm (const float *samples,
                       size_t num_frames,
                       int channels,
                       int samplerate,
                       float duration,
                       int max_read_bytes,
                       int fail_init)
{
    mock_pcm_samples = samples;
    mock_pcm_frames = num_frames;
    mock_pcm_channels = channels;
    mock_pcm_samplerate = samplerate;
    mock_pcm_duration = duration;
    mock_pcm_max_read_bytes = max_read_bytes;
    mock_pcm_fail_init = fail_init;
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

static DB_fileinfo_t *
mock_dec_open (uint32_t hints)
{
    (void)hints;
    mock_fileinfo_t *fi = calloc (1, sizeof (mock_fileinfo_t));
    return (DB_fileinfo_t *)fi;
}

static int
mock_dec_init (DB_fileinfo_t *_info, DB_playItem_t *it)
{
    (void)it;
    if (mock_pcm_fail_init) {
        return -1;
    }
    mock_fileinfo_t *fi = (mock_fileinfo_t *)_info;
    fi->info.fmt.bps = 32;
    fi->info.fmt.is_float = 1;
    fi->info.fmt.channels = mock_pcm_channels;
    fi->info.fmt.samplerate = mock_pcm_samplerate;
    fi->info.fmt.channelmask = (1u << mock_pcm_channels) - 1u;
    fi->byte_pos = 0;
    return 0;
}

static void
mock_dec_free (DB_fileinfo_t *_info)
{
    free (_info);
}

static int
mock_dec_read (DB_fileinfo_t *_info, char *bytes, int size)
{
    mock_fileinfo_t *fi = (mock_fileinfo_t *)_info;
    size_t total_bytes = mock_pcm_frames * (size_t)mock_pcm_channels * sizeof (float);
    if (!mock_pcm_samples || fi->byte_pos >= total_bytes || size <= 0) {
        return 0;
    }
    size_t avail = total_bytes - fi->byte_pos;
    size_t to_read = (size_t)size < avail ? (size_t)size : avail;
    if (mock_pcm_max_read_bytes > 0 && to_read > (size_t)mock_pcm_max_read_bytes) {
        to_read = (size_t)mock_pcm_max_read_bytes;
    }
    memcpy (bytes, (const char *)mock_pcm_samples + fi->byte_pos, to_read);
    fi->byte_pos += to_read;
    return (int)to_read;
}

static DB_decoder_t mock_decoder = {
    .plugin.id = "mock_dec",
    .open = mock_dec_open,
    .init = mock_dec_init,
    .free = mock_dec_free,
    .read = mock_dec_read,
};

static DB_decoder_t *mock_decoder_list[2] = { &mock_decoder, NULL };

static void stub_pl_lock (void) {}
static void stub_pl_unlock (void) {}

static const char *
stub_pl_find_meta_raw (DB_playItem_t *it, const char *key)
{
    (void)it;
    if (key && !strcmp (key, ":DECODER")) {
        return "mock_dec";
    }
    if (key && !strcmp (key, ":URI")) {
        return "/mock/track.wav";
    }
    return NULL;
}

static const char *
stub_pl_find_meta (DB_playItem_t *it, const char *key)
{
    return stub_pl_find_meta_raw (it, key);
}

static float
stub_pl_get_item_duration (DB_playItem_t *it)
{
    (void)it;
    return mock_pcm_duration;
}

static DB_decoder_t **
stub_plug_get_decoder_list (void)
{
    return mock_decoder_list;
}

static int
stub_pcm_convert (const ddb_waveformat_t *inputfmt, const char *input, const ddb_waveformat_t *outputfmt, char *output, int inputsize)
{
    (void)inputfmt;
    (void)outputfmt;
    memcpy (output, input, (size_t)inputsize);
    return inputsize;
}

static DB_playItem_t *
stub_streamer_get_playing_track (void)
{
    return NULL;
}

static void
stub_pl_item_unref (DB_playItem_t *it)
{
    (void)it;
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
    .pl_lock = stub_pl_lock,
    .pl_unlock = stub_pl_unlock,
    .pl_find_meta = stub_pl_find_meta,
    .pl_find_meta_raw = stub_pl_find_meta_raw,
    .pl_get_item_flags = stub_pl_get_item_flags,
    .pl_find_meta_int = stub_pl_find_meta_int,
    .pl_get_item_duration = stub_pl_get_item_duration,
    .plug_get_decoder_list = stub_plug_get_decoder_list,
    .pcm_convert = stub_pcm_convert,
    .streamer_get_playing_track = stub_streamer_get_playing_track,
    .pl_item_unref = stub_pl_item_unref,
};

DB_functions_t *deadbeef = &stub_ddb;
