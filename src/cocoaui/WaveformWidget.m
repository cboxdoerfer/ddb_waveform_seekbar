#import "WaveformWidget.h"
#import "WaveformView.h"
#import "WaveformConfigViewController.h"

#include <limits.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <deadbeef/deadbeef.h>

#include "cache.h"
#include "config.h"
#include "utils.h"
#include "waveform.h"
#include "waveform_core.h"

enum WAVEFORM_PLAYBACK_STATUS {
    WF_STOPPED = 0,
    WF_PLAYING = 1,
    WF_PAUSED = 2
};

static int g_waveform_instance_count = 0;

@interface WaveformWidget () <WaveformViewDelegate> {
    pthread_mutex_t _mutex;
    pthread_cond_t _cond;
    BOOL _destroying;
    int _activeJobs;
    int _playbackStatus;
    wavedata_t *_wave;
    size_t _maxBufferLen;
}

@property (nonatomic, weak) id<DdbCocoaWidgetHostProtocol> host;
@property (nonatomic, strong) WaveformView *waveformView;
@property (nonatomic, strong, nullable) NSTimer *drawTimer;
@property (nonatomic, strong, nullable) NSPopover *preferencesPopover;

- (BOOL)isDestroying;
- (void)handleDecodeProgressData:(nullable const short *)data
                         dataLen:(size_t)dataLen
                        channels:(int)channels
                  isInitialClear:(BOOL)isInitialClear;
- (void)runDecodeJob;

@end

static bool
cocoa_cancel_cb (void *user_data)
{
    WaveformWidget *widget = (__bridge WaveformWidget *)user_data;
    return [widget isDestroying];
}

static void
cocoa_progress_cb (void *user_data,
                   const short *data,
                   size_t data_len,
                   int channels,
                   bool is_initial_clear)
{
    WaveformWidget *widget = (__bridge WaveformWidget *)user_data;
    [widget handleDecodeProgressData:data
                             dataLen:data_len
                            channels:channels
                      isInitialClear:is_initial_clear];
}

static void
cocoa_decode_thread (void *user_data)
{
    WaveformWidget *widget = (__bridge_transfer WaveformWidget *)user_data;
    [widget runDecodeJob];
}

@implementation WaveformWidget

+ (int)instanceCount {
    return g_waveform_instance_count;
}

- (instancetype)initWithHost:(id<DdbCocoaWidgetHostProtocol>)host {
    self = [super init];
    if (self) {
        _host = host;
        pthread_mutex_init (&_mutex, NULL);
        pthread_cond_init (&_cond, NULL);
        _playbackStatus = WF_STOPPED;
        _maxBufferLen = WAVEFORM_MAX_SAMPLES * WAVEFORM_VALUES_PER_SAMPLE * WAVEFORM_MAX_CHANNELS;

        _wave = calloc (1, sizeof (wavedata_t));
        _wave->data = calloc (_maxBufferLen, sizeof (short));

        load_config ();

        if (g_waveform_instance_count == 0) {
            char cachePath[PATH_MAX] = "";
            if (waveform_make_cache_dir (cachePath, sizeof (cachePath)) == 0) {
                waveform_db_open (cachePath);
                waveform_db_init (NULL);
            }
        }
        g_waveform_instance_count++;

        _waveformView = [[WaveformView alloc] initWithFrame:NSMakeRect (0, 0, 300, 96)];
        _waveformView.delegate = self;

        DB_playItem_t *it = deadbeef->streamer_get_playing_track ();
        if (it) {
            _playbackStatus = WF_PLAYING;
            deadbeef->pl_item_unref (it);
            [self startDecodeJob];
            [self startDrawTimer];
        }
    }
    return self;
}

- (void)dealloc {
    pthread_cond_destroy (&_cond);
    pthread_mutex_destroy (&_mutex);
}

#pragma mark - DdbCocoaWidgetProtocol

- (NSView *)view {
    return self.waveformView;
}

- (NSArray<NSMenuItem *> *)menuItems {
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:@"Configure Waveform..."
                                                  action:@selector(openConfig:)
                                           keyEquivalent:@""];
    item.target = self;
    return @[item];
}

- (void)cleanup {
    [self.drawTimer invalidate];
    self.drawTimer = nil;

    [self.preferencesPopover close];
    self.preferencesPopover = nil;

    pthread_mutex_lock (&_mutex);
    _destroying = YES;
    while (_activeJobs > 0) {
        pthread_cond_wait (&_cond, &_mutex);
    }
    if (_wave) {
        free (_wave->data);
        free (_wave->fname);
        free (_wave);
        _wave = NULL;
    }
    pthread_mutex_unlock (&_mutex);

    if (g_waveform_instance_count > 0) {
        g_waveform_instance_count--;
        if (g_waveform_instance_count == 0) {
            waveform_db_close ();
        }
    }
}

- (void)message:(uint32_t)_id ctx:(uintptr_t)ctx p1:(uint32_t)p1 p2:(uint32_t)p2 {
    switch (_id) {
        case DB_EV_SONGSTARTED: {
            dispatch_async (dispatch_get_main_queue (), ^{
                if (self->_destroying) {
                    return;
                }
                self->_playbackStatus = WF_PLAYING;
                [self startDrawTimer];
                [self.waveformView rebuildWaveformSurfaces];
                [self startDecodeJob];
            });
            break;
        }
        case DB_EV_STOP: {
            pthread_mutex_lock (&_mutex);
            if (_wave && _wave->data) {
                memset (_wave->data, 0, sizeof (short) * _maxBufferLen);
                _wave->data_len = 0;
                _wave->channels = 0;
            }
            pthread_mutex_unlock (&_mutex);

            dispatch_async (dispatch_get_main_queue (), ^{
                if (self->_destroying) {
                    return;
                }
                self->_playbackStatus = WF_STOPPED;
                [self.drawTimer invalidate];
                self.drawTimer = nil;
                [self.waveformView rebuildWaveformSurfaces];
            });
            break;
        }
        case DB_EV_CONFIGCHANGED: {
            dispatch_async (dispatch_get_main_queue (), ^{
                if (self->_destroying) {
                    return;
                }
                load_config ();
                [self.waveformView reloadColorsAndRebuildSurfaces];
                if (self->_playbackStatus == WF_PLAYING) {
                    [self startDrawTimer];
                }
            });
            break;
        }
        case DB_EV_PAUSED: {
            BOOL paused = (p1 != 0);
            dispatch_async (dispatch_get_main_queue (), ^{
                if (self->_destroying) {
                    return;
                }
                if (paused) {
                    self->_playbackStatus = WF_PAUSED;
                    [self.drawTimer invalidate];
                    self.drawTimer = nil;
                }
                else {
                    self->_playbackStatus = WF_PLAYING;
                    [self startDrawTimer];
                }
            });
            break;
        }
        default:
            break;
    }
}

#pragma mark - Timers & Config

- (void)startDrawTimer {
    [self.drawTimer invalidate];
    int intervalMs = CONFIG_REFRESH_INTERVAL > 0 ? CONFIG_REFRESH_INTERVAL : 33;
    __weak typeof(self) weakSelf = self;
    self.drawTimer = [NSTimer scheduledTimerWithTimeInterval:(intervalMs / 1000.0)
                                                     repeats:YES
                                                       block:^(NSTimer * _Nonnull timer) {
        [weakSelf.waveformView invalidatePlayhead];
    }];
}

- (void)openConfig:(id)sender {
    if (self.preferencesPopover != nil) {
        [self.preferencesPopover close];
        self.preferencesPopover = nil;
    }

    self.preferencesPopover = [NSPopover new];
    self.preferencesPopover.behavior = NSPopoverBehaviorTransient;

    WaveformConfigViewController *preferencesViewController = [WaveformConfigViewController new];
    preferencesViewController.popover = self.preferencesPopover;
    self.preferencesPopover.contentViewController = preferencesViewController;

    [self.preferencesPopover showRelativeToRect:NSZeroRect
                                         ofView:self.waveformView
                                  preferredEdge:NSRectEdgeMaxY];
}

#pragma mark - Background Decoding

- (BOOL)isDestroying {
    pthread_mutex_lock (&_mutex);
    BOOL d = _destroying;
    pthread_mutex_unlock (&_mutex);
    return d;
}

- (void)handleDecodeProgressData:(const short *)data
                         dataLen:(size_t)dataLen
                        channels:(int)channels
                  isInitialClear:(BOOL)isInitialClear {
    pthread_mutex_lock (&_mutex);
    if (!_destroying && _wave && _wave->data) {
        _wave->channels = channels;
        _wave->data_len = (size_t)channels * WAVEFORM_VALUES_PER_SAMPLE * (size_t)CONFIG_NUM_SAMPLES;
        if (_wave->data_len > _maxBufferLen) {
            _wave->data_len = _maxBufferLen;
        }
        memset (_wave->data, 0, sizeof (short) * _maxBufferLen);
        if (!isInitialClear && data && dataLen > 0) {
            size_t copyLen = dataLen < _maxBufferLen ? dataLen : _maxBufferLen;
            memcpy (_wave->data, data, copyLen * sizeof (short));
        }
    }
    pthread_mutex_unlock (&_mutex);

    if (!isInitialClear) {
        __weak typeof(self) weakSelf = self;
        dispatch_async (dispatch_get_main_queue (), ^{
            [weakSelf.waveformView rebuildWaveformSurfaces];
        });
    }
}

- (void)startDecodeJob {
    pthread_mutex_lock (&_mutex);
    if (_destroying) {
        pthread_mutex_unlock (&_mutex);
        return;
    }
    _activeJobs++;
    pthread_mutex_unlock (&_mutex);

    void *retainedSelf = (__bridge_retained void *)self;
    intptr_t tid = deadbeef->thread_start_low_priority (cocoa_decode_thread, retainedSelf);
    if (tid) {
        deadbeef->thread_detach (tid);
    }
    else {
        CFRelease (retainedSelf);
        pthread_mutex_lock (&_mutex);
        _activeJobs--;
        if (_destroying && _activeJobs == 0) {
            pthread_cond_signal (&_cond);
        }
        pthread_mutex_unlock (&_mutex);
    }
}

- (void)runDecodeJob {
    DB_playItem_t *it = deadbeef->streamer_get_playing_track ();
    if (!it) {
        goto done;
    }

    deadbeef->pl_lock ();
    const char *metaUri = deadbeef->pl_find_meta_raw (it, ":URI");
    char *uri = metaUri ? strdup (metaUri) : NULL;
    deadbeef->pl_unlock ();

    if (!uri) {
        deadbeef->pl_item_unref (it);
        goto done;
    }
    if (!waveform_valid_track (it, uri)) {
        free (uri);
        deadbeef->pl_item_unref (it);
        goto done;
    }

    deadbeef->background_job_increment ();

    if (CONFIG_CACHE_ENABLED && waveform_is_cached (it, uri)) {
        pthread_mutex_lock (&_mutex);
        if (!_destroying && _wave && _wave->data) {
            _wave->data_len = waveform_db_cache_read (it, uri, _wave->data, _maxBufferLen, &_wave->channels);
        }
        pthread_mutex_unlock (&_mutex);

        __weak typeof(self) weakSelf = self;
        dispatch_async (dispatch_get_main_queue (), ^{
            [weakSelf.waveformView rebuildWaveformSurfaces];
        });
    }
    else if (queue_add (uri)) {
        wavedata_t *wavedata = calloc (1, sizeof (wavedata_t));
        wavedata->data = calloc (_maxBufferLen, sizeof (short));

        bool ok = waveform_generate_wavedata (it,
                                              wavedata,
                                              _maxBufferLen,
                                              cocoa_progress_cb,
                                              cocoa_cancel_cb,
                                              (__bridge void *)self);
        if (ok && CONFIG_CACHE_ENABLED && ![self isDestroying]) {
            waveform_db_cache_write (it, wavedata);
        }
        queue_pop (uri);

        DB_playItem_t *playing = deadbeef->streamer_get_playing_track ();
        if (playing && playing == it) {
            pthread_mutex_lock (&_mutex);
            if (!_destroying && _wave && _wave->data) {
                size_t copyLen = wavedata->data_len < _maxBufferLen ? wavedata->data_len : _maxBufferLen;
                memcpy (_wave->data, wavedata->data, copyLen * sizeof (short));
                _wave->data_len = copyLen;
                _wave->channels = wavedata->channels;
            }
            pthread_mutex_unlock (&_mutex);

            __weak typeof(self) weakSelf = self;
            dispatch_async (dispatch_get_main_queue (), ^{
                [weakSelf.waveformView rebuildWaveformSurfaces];
            });
        }
        if (playing) {
            deadbeef->pl_item_unref (playing);
        }

        free (wavedata->data);
        free (wavedata->fname);
        free (wavedata);
    }

    free (uri);
    deadbeef->pl_item_unref (it);
    deadbeef->background_job_decrement ();

done:
    pthread_mutex_lock (&_mutex);
    _activeJobs--;
    if (_destroying && _activeJobs == 0) {
        pthread_cond_signal (&_cond);
    }
    pthread_mutex_unlock (&_mutex);
}

#pragma mark - WaveformViewDelegate

- (void)waveformViewDidRequestConfigure:(id)sender {
    [self openConfig:sender];
}

- (void)waveformViewCopyWaveDataTo:(wavedata_t *)dest {
    if (!dest) {
        return;
    }
    memset (dest, 0, sizeof (wavedata_t));
    pthread_mutex_lock (&_mutex);
    if (_wave && _wave->data && _wave->data_len > 0 && _wave->channels > 0) {
        dest->data = malloc (_wave->data_len * sizeof (short));
        if (dest->data) {
            memcpy (dest->data, _wave->data, _wave->data_len * sizeof (short));
            dest->data_len = _wave->data_len;
            dest->channels = _wave->channels;
        }
    }
    pthread_mutex_unlock (&_mutex);
}

- (BOOL)waveformViewIsStopped {
    return _playbackStatus == WF_STOPPED;
}

@end
