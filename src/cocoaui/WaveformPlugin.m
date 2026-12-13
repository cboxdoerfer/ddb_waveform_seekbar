#import <Cocoa/Cocoa.h>
#import <deadbeef/cocoaui_api.h>

#include <deadbeef/deadbeef.h>
#include "config.h"
#include "waveform.h"
#include "waveform_core.h"
#import "WaveformWidget.h"

DB_functions_t *deadbeef = NULL;
static id<DdbCocoaUIProtocol> g_cocoaui = nil;

static NSString *const kWaveformWidgetType = @"waveform_seekbar";

static int
waveform_cocoa_start (void)
{
    load_config ();
    return 0;
}

static int
waveform_cocoa_stop (void)
{
    save_config ();
    return 0;
}

static int
waveform_cocoa_connect (void)
{
    ddb_cocoaui_api_t *api = (ddb_cocoaui_api_t *)deadbeef->plug_get_for_id ("cocoaui");
    if (!api || !api->get_api) {
        return -1;
    }

    id<DdbCocoaUIProtocol> cocoaUI = api->get_api ();
    if (!cocoaUI) {
        return -1;
    }

    g_cocoaui = cocoaUI;
    void (^regBlock)(void) = ^{
        [cocoaUI registerWidgetType:kWaveformWidgetType
                        displayName:@"Waveform Seekbar"
                            factory:^id<DdbCocoaWidgetProtocol> _Nonnull(id<DdbCocoaWidgetHostProtocol> _Nonnull host) {
            return [[WaveformWidget alloc] initWithHost:host];
        }];
    };

    if (NSThread.isMainThread) {
        regBlock ();
    }
    else {
        dispatch_sync (dispatch_get_main_queue (), regBlock);
    }

    return 0;
}

static int
waveform_cocoa_disconnect (void)
{
    id<DdbCocoaUIProtocol> cocoaUI = g_cocoaui;
    g_cocoaui = nil;
    if (cocoaUI) {
        void (^unregBlock)(void) = ^{
            [cocoaUI unregisterWidgetType:kWaveformWidgetType];
        };
        if (NSThread.isMainThread) {
            unregBlock ();
        }
        else {
            dispatch_async (dispatch_get_main_queue (), unregBlock);
        }
    }
    return 0;
}

static int
waveform_action_lookup (DB_plugin_action_t *action, ddb_action_context_t ctx)
{
    (void)action;
    deadbeef->pl_lock ();
    if (ctx == DDB_ACTION_CTX_SELECTION) {
        ddb_playlist_t *plt = deadbeef->plt_get_curr ();
        if (plt) {
            DB_playItem_t *it = deadbeef->plt_get_first (plt, PL_MAIN);
            while (it) {
                if (deadbeef->pl_is_selected (it)) {
                    const char *uri = deadbeef->pl_find_meta_raw (it, ":URI");
                    if (uri && waveform_is_cached (it, uri)) {
                        waveform_delete (it, uri);
                    }
                }
                DB_playItem_t *next = deadbeef->pl_get_next (it, PL_MAIN);
                deadbeef->pl_item_unref (it);
                it = next;
            }
            deadbeef->plt_unref (plt);
        }
    }
    deadbeef->pl_unlock ();
    return 0;
}

static DB_plugin_action_t lookup_action = {
    .title = "Remove Waveform From Cache",
    .name = "waveform_lookup",
    .flags = DB_ACTION_MULTIPLE_TRACKS | DB_ACTION_ADD_MENU,
    .callback2 = waveform_action_lookup,
    .next = NULL
};

static DB_plugin_action_t *
waveform_cocoa_get_actions (DB_playItem_t *it)
{
    (void)it;
    if ([WaveformWidget instanceCount] == 0) {
        return NULL;
    }
    deadbeef->pl_lock ();
    lookup_action.flags |= DB_ACTION_DISABLED;
    DB_playItem_t *current = deadbeef->pl_get_first (PL_MAIN);
    while (current) {
        const char *uri = deadbeef->pl_find_meta_raw (current, ":URI");
        if (deadbeef->pl_is_selected (current) && uri && waveform_is_cached (current, uri)) {
            lookup_action.flags &= ~DB_ACTION_DISABLED;
            deadbeef->pl_item_unref (current);
            break;
        }
        DB_playItem_t *next = deadbeef->pl_get_next (current, PL_MAIN);
        deadbeef->pl_item_unref (current);
        current = next;
    }
    deadbeef->pl_unlock ();
    return &lookup_action;
}

static DB_misc_t plugin = {
    .plugin.type            = DB_PLUGIN_MISC,
    .plugin.api_vmajor      = DB_API_VERSION_MAJOR,
    .plugin.api_vminor      = DB_API_VERSION_MINOR,
    .plugin.version_major   = 0,
    .plugin.version_minor   = 5,
    .plugin.id              = "waveform_seekbar_cocoa",
    .plugin.name            = "Waveform Seekbar",
    .plugin.descr           = "Waveform Seekbar",
    .plugin.copyright       =
        "Copyright (C) 2014 Christian Boxdörfer <christian.boxdoerfer@posteo.de>\n"
        "\n"
        "Based on sndfile-tools waveform by Erik de Castro Lopo.\n"
        "\n"
        "This program is free software; you can redistribute it and/or\n"
        "modify it under the terms of the GNU General Public License\n"
        "as published by the Free Software Foundation; either version 2\n"
        "of the License, or (at your option) any later version.\n",
    .plugin.website         = "https://github.com/cboxdoerfer/ddb_waveform_seekbar",
    .plugin.start           = waveform_cocoa_start,
    .plugin.stop            = waveform_cocoa_stop,
    .plugin.connect         = waveform_cocoa_connect,
    .plugin.disconnect      = waveform_cocoa_disconnect,
    .plugin.configdialog    = waveform_settings_dlg,
    .plugin.get_actions     = waveform_cocoa_get_actions,
};

DB_plugin_t *
ddb_waveform_seekbar_cocoa_load (DB_functions_t *ddb)
{
    deadbeef = ddb;
    return &plugin.plugin;
}
