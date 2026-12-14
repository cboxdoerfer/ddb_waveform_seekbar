/*
    Waveform seekbar plugin for the DeaDBeeF audio player

    Copyright (C) 2014 Christian Boxdörfer <christian.boxdoerfer@posteo.de>

    Based on sndfile-tools waveform by Erik de Castro Lopo.
        waveform.c - v1.04
        Copyright (C) 2007-2012 Erik de Castro Lopo <erikd@mega-nerd.com>
        Copyright (C) 2012 Robin Gareus <robin@gareus.org>
        Copyright (C) 2013 driedfruit <driedfruit@mindloop.net>

    This program is free software; you can redistribute it and/or
    modify it under the terms of the GNU General Public License
    as published by the Free Software Foundation; either version 2
    of the License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program; if not, write to the Free Software
    Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
*/

#include <sys/types.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <fcntl.h>
#include <gtk/gtk.h>

#include <deadbeef/deadbeef.h>

#include "support.h"
#include "config.h"
#include "waveform.h"
#include "config_dialog.h"

typedef struct {
    GtkWidget *background_color;
    GtkWidget *foreground_color;
    GtkWidget *foreground_rms_color;
    GtkWidget *progressbar_color;
    GtkWidget *ruler_color;
    GtkWidget *downmix_to_mono;
    GtkWidget *log_scale;
    GtkWidget *display_rms;
    GtkWidget *display_ruler;
    GtkWidget *shade_waveform;
    GtkWidget *soundcloud_style;
    GtkWidget *fill_waveform;
    GtkWidget *render_method_spikes;
    GtkWidget *render_method_bars;
    gboolean updating;
} config_dialog_widgets_t;

static void
load_widgets_from_config (config_dialog_widgets_t *w)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    GdkColor bg_gdk = { 0, CONFIG_BG_COLOR.red, CONFIG_BG_COLOR.green, CONFIG_BG_COLOR.blue };
    GdkColor fg_gdk = { 0, CONFIG_FG_COLOR.red, CONFIG_FG_COLOR.green, CONFIG_FG_COLOR.blue };
    GdkColor pb_gdk = { 0, CONFIG_PB_COLOR.red, CONFIG_PB_COLOR.green, CONFIG_PB_COLOR.blue };
    GdkColor rlr_gdk = { 0, CONFIG_RLR_COLOR.red, CONFIG_RLR_COLOR.green, CONFIG_RLR_COLOR.blue };
    GdkColor rms_gdk = { 0, CONFIG_FG_RMS_COLOR.red, CONFIG_FG_RMS_COLOR.green, CONFIG_FG_RMS_COLOR.blue };
    gtk_color_button_set_color (GTK_COLOR_BUTTON (w->background_color), &bg_gdk);
    gtk_color_button_set_color (GTK_COLOR_BUTTON (w->foreground_color), &fg_gdk);
    gtk_color_button_set_color (GTK_COLOR_BUTTON (w->progressbar_color), &pb_gdk);
    gtk_color_button_set_color (GTK_COLOR_BUTTON (w->ruler_color), &rlr_gdk);
    gtk_color_button_set_color (GTK_COLOR_BUTTON (w->foreground_rms_color), &rms_gdk);
    gtk_color_button_set_alpha (GTK_COLOR_BUTTON (w->background_color), CONFIG_BG_ALPHA);
    gtk_color_button_set_alpha (GTK_COLOR_BUTTON (w->foreground_color), CONFIG_FG_ALPHA);
    gtk_color_button_set_alpha (GTK_COLOR_BUTTON (w->progressbar_color), CONFIG_PB_ALPHA);
    gtk_color_button_set_alpha (GTK_COLOR_BUTTON (w->ruler_color), CONFIG_RLR_ALPHA);
    gtk_color_button_set_alpha (GTK_COLOR_BUTTON (w->foreground_rms_color), CONFIG_FG_RMS_ALPHA);

    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (w->downmix_to_mono), CONFIG_MIX_TO_MONO);
    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (w->log_scale), CONFIG_LOG_ENABLED);
    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (w->display_rms), CONFIG_DISPLAY_RMS);
    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (w->display_ruler), CONFIG_DISPLAY_RULER);
    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (w->shade_waveform), CONFIG_SHADE_WAVEFORM);
    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (w->soundcloud_style), CONFIG_SOUNDCLOUD_STYLE);
    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (w->fill_waveform), CONFIG_FILL_WAVEFORM);

    gtk_widget_set_sensitive (w->display_rms, !CONFIG_SOUNDCLOUD_STYLE);

    switch (CONFIG_RENDER_METHOD) {
    case SPIKES:
        gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (w->render_method_spikes), TRUE);
        break;
    case BARS:
        gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (w->render_method_bars), TRUE);
        break;
    }
#pragma GCC diagnostic pop
}

static void
apply_config_from_widgets (config_dialog_widgets_t *w)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    GdkColor bg_gdk, fg_gdk, pb_gdk, rlr_gdk, rms_gdk;
    gtk_color_button_get_color (GTK_COLOR_BUTTON (w->background_color), &bg_gdk);
    gtk_color_button_get_color (GTK_COLOR_BUTTON (w->foreground_color), &fg_gdk);
    gtk_color_button_get_color (GTK_COLOR_BUTTON (w->progressbar_color), &pb_gdk);
    gtk_color_button_get_color (GTK_COLOR_BUTTON (w->ruler_color), &rlr_gdk);
    gtk_color_button_get_color (GTK_COLOR_BUTTON (w->foreground_rms_color), &rms_gdk);
    CONFIG_BG_COLOR = (waveform_rgb16_t){ bg_gdk.red, bg_gdk.green, bg_gdk.blue };
    CONFIG_FG_COLOR = (waveform_rgb16_t){ fg_gdk.red, fg_gdk.green, fg_gdk.blue };
    CONFIG_PB_COLOR = (waveform_rgb16_t){ pb_gdk.red, pb_gdk.green, pb_gdk.blue };
    CONFIG_RLR_COLOR = (waveform_rgb16_t){ rlr_gdk.red, rlr_gdk.green, rlr_gdk.blue };
    CONFIG_FG_RMS_COLOR = (waveform_rgb16_t){ rms_gdk.red, rms_gdk.green, rms_gdk.blue };
    CONFIG_BG_ALPHA = gtk_color_button_get_alpha (GTK_COLOR_BUTTON (w->background_color));
    CONFIG_FG_ALPHA = gtk_color_button_get_alpha (GTK_COLOR_BUTTON (w->foreground_color));
    CONFIG_PB_ALPHA = gtk_color_button_get_alpha (GTK_COLOR_BUTTON (w->progressbar_color));
    CONFIG_RLR_ALPHA = gtk_color_button_get_alpha (GTK_COLOR_BUTTON (w->ruler_color));
    CONFIG_FG_RMS_ALPHA = gtk_color_button_get_alpha (GTK_COLOR_BUTTON (w->foreground_rms_color));
    CONFIG_MIX_TO_MONO = gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (w->downmix_to_mono));
    CONFIG_LOG_ENABLED = gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (w->log_scale));
    CONFIG_DISPLAY_RMS = gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (w->display_rms));
    CONFIG_DISPLAY_RULER = gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (w->display_ruler));
    CONFIG_SHADE_WAVEFORM = gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (w->shade_waveform));
    CONFIG_SOUNDCLOUD_STYLE = gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (w->soundcloud_style));
    CONFIG_FILL_WAVEFORM = gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (w->fill_waveform));
    gtk_widget_set_sensitive (w->display_rms, !CONFIG_SOUNDCLOUD_STYLE);
    if (gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (w->render_method_spikes)) == TRUE) {
        CONFIG_RENDER_METHOD = SPIKES;
    }
    else if (gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (w->render_method_bars)) == TRUE) {
        CONFIG_RENDER_METHOD = BARS;
    }
    save_config ();
    deadbeef->sendmessage (DB_EV_CONFIGCHANGED, 0, 0, 0);
#pragma GCC diagnostic pop
}

static void
on_color_set (GtkColorButton *widget, gpointer user_data)
{
    (void)widget;
    config_dialog_widgets_t *w = (config_dialog_widgets_t *)user_data;
    if (w->updating) {
        return;
    }
    apply_config_from_widgets (w);
}

static void
on_toggle_changed (GtkToggleButton *widget, gpointer user_data)
{
    config_dialog_widgets_t *w = (config_dialog_widgets_t *)user_data;
    if (w->updating) {
        return;
    }
    if (GTK_IS_RADIO_BUTTON (widget) && !gtk_toggle_button_get_active (widget)) {
        return;
    }
    apply_config_from_widgets (w);
}

static void
on_reset_clicked (GtkButton *button, gpointer user_data)
{
    (void)button;
    config_dialog_widgets_t *w = (config_dialog_widgets_t *)user_data;
    w->updating = TRUE;
    reset_config ();
    save_config ();
    load_widgets_from_config (w);
    w->updating = FALSE;
    deadbeef->sendmessage (DB_EV_CONFIGCHANGED, 0, 0, 0);
}

void
on_button_config (GtkMenuItem *menuitem, gpointer user_data)
{
    GtkWidget *waveform_properties;
    GtkWidget *config_dialog;
    GtkWidget *vbox01;
    GtkWidget *hbox01;
    GtkWidget *color_label;
    GtkWidget *color_frame;
    GtkWidget *color_table;
    GtkWidget *color_background_label;
    GtkWidget *background_color;
    GtkWidget *color_waveform_label;
    GtkWidget *foreground_color;
    GtkWidget *color_rms_label;
    GtkWidget *foreground_rms_color;
    GtkWidget *color_progressbar_label;
    GtkWidget *color_ruler_label;
    GtkWidget *progressbar_color;
    GtkWidget *ruler_color;
    GtkWidget *downmix_to_mono;
    GtkWidget *log_scale;
    GtkWidget *display_rms;
    GtkWidget *display_ruler;
    GtkWidget *style_label;
    GtkWidget *style_frame;
    GtkWidget *options_label;
    GtkWidget *options_frame;
    GtkWidget *vbox02;
    GtkWidget *vbox03;
    GtkWidget *render_method_spikes;
    GtkWidget *render_method_bars;
    GtkWidget *shade_waveform;
    GtkWidget *fill_waveform;
    GtkWidget *soundcloud_style;
    GtkWidget *dialog_action_area13;
    GtkWidget *resetbutton1;
    GtkWidget *closebutton1;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    waveform_properties = gtk_dialog_new ();
    GtkWidget *toplevel = gtk_widget_get_toplevel (GTK_WIDGET (menuitem));
    if (GTK_IS_WINDOW (toplevel)) {
        gtk_window_set_transient_for (GTK_WINDOW (waveform_properties), GTK_WINDOW (toplevel));
    }
    gtk_window_set_title (GTK_WINDOW (waveform_properties), "Waveform Properties");
    gtk_window_set_type_hint (GTK_WINDOW (waveform_properties), GDK_WINDOW_TYPE_HINT_DIALOG);

    config_dialog = gtk_dialog_get_content_area (GTK_DIALOG (waveform_properties));
    gtk_widget_show (config_dialog);

    vbox01 = gtk_vbox_new (FALSE, 8);
    gtk_widget_show (vbox01);
    gtk_box_pack_start (GTK_BOX (config_dialog), vbox01, FALSE, FALSE, 0);
    gtk_container_set_border_width (GTK_CONTAINER (vbox01), 12);

    hbox01 = gtk_hbox_new (FALSE, 8);
    gtk_widget_show (hbox01);
    gtk_box_pack_start (GTK_BOX (vbox01), hbox01, FALSE, FALSE, 0);
    gtk_container_set_border_width (GTK_CONTAINER (hbox01), 0);

    color_label = gtk_label_new (NULL);
    gtk_label_set_markup (GTK_LABEL (color_label),"<b>Colors</b>");
    gtk_widget_show (color_label);

    color_frame = gtk_frame_new ("Colors");
    gtk_frame_set_label_widget ((GtkFrame *)color_frame, color_label);
    gtk_frame_set_shadow_type ((GtkFrame *)color_frame, GTK_SHADOW_IN);
    gtk_widget_show (color_frame);
    gtk_box_pack_start (GTK_BOX (hbox01), color_frame, TRUE, FALSE, 0);

    color_table = gtk_table_new (5, 2, TRUE);
    gtk_widget_show (color_table);
    gtk_container_add (GTK_CONTAINER (color_frame), color_table);
    gtk_table_set_col_spacings ((GtkTable *) color_table, 8);
    gtk_table_set_row_spacings ((GtkTable *) color_table, 4);
    gtk_container_set_border_width (GTK_CONTAINER (color_table), 6);

    color_background_label = gtk_label_new ("Background");
    gtk_misc_set_alignment(GTK_MISC(color_background_label), 0, .5);
    gtk_widget_show (color_background_label);
    gtk_table_attach_defaults ((GtkTable *) color_table, color_background_label, 1,2,0,1);

    color_waveform_label = gtk_label_new ("Waveform");
    gtk_misc_set_alignment(GTK_MISC(color_waveform_label), 0, .5);
    gtk_widget_show (color_waveform_label);
    gtk_table_attach_defaults ((GtkTable *) color_table, color_waveform_label, 1,2,1,2);

    color_rms_label = gtk_label_new ("RMS");
    gtk_misc_set_alignment(GTK_MISC(color_rms_label), 0, .5);
    gtk_widget_show (color_rms_label);
    gtk_table_attach_defaults ((GtkTable *) color_table, color_rms_label, 1,2,2,3);

    color_progressbar_label = gtk_label_new ("Progressbar");
    gtk_misc_set_alignment(GTK_MISC(color_progressbar_label), 0, .5);
    gtk_widget_show (color_progressbar_label);
    gtk_table_attach_defaults ((GtkTable *) color_table, color_progressbar_label, 1,2,3,4);

    color_ruler_label = gtk_label_new ("Ruler");
    gtk_misc_set_alignment(GTK_MISC(color_ruler_label), 0, .5);
    gtk_widget_show (color_ruler_label);
    gtk_table_attach_defaults ((GtkTable *) color_table, color_ruler_label, 1,2,4,5);

    background_color = gtk_color_button_new ();
    gtk_color_button_set_use_alpha ((GtkColorButton *)background_color, TRUE);
    gtk_widget_show (background_color);
    gtk_table_attach_defaults ((GtkTable *) color_table, background_color, 0,1,0,1);

    foreground_color = gtk_color_button_new ();
    gtk_color_button_set_use_alpha ((GtkColorButton *)foreground_color, TRUE);
    gtk_widget_show (foreground_color);
    gtk_table_attach_defaults ((GtkTable *) color_table, foreground_color, 0,1,1,2);

    foreground_rms_color = gtk_color_button_new ();
    gtk_color_button_set_use_alpha ((GtkColorButton *)foreground_rms_color, TRUE);
    gtk_widget_show (foreground_rms_color);
    gtk_table_attach_defaults ((GtkTable *) color_table, foreground_rms_color, 0,1,2,3);

    progressbar_color = gtk_color_button_new ();
    gtk_color_button_set_use_alpha ((GtkColorButton *)progressbar_color, TRUE);
    gtk_widget_show (progressbar_color);
    gtk_table_attach_defaults ((GtkTable *) color_table, progressbar_color, 0,1,3,4);

    ruler_color = gtk_color_button_new ();
    gtk_color_button_set_use_alpha ((GtkColorButton *)ruler_color, TRUE);
    gtk_widget_show (ruler_color);
    gtk_table_attach_defaults ((GtkTable *) color_table, ruler_color, 0,1,4,5);

    style_label = gtk_label_new (NULL);
    gtk_label_set_markup (GTK_LABEL (style_label),"<b>Style</b>");
    gtk_widget_show (style_label);

    style_frame = gtk_frame_new ("Style");
    gtk_frame_set_label_widget ((GtkFrame *)style_frame, style_label);
    gtk_frame_set_shadow_type ((GtkFrame *)style_frame, GTK_SHADOW_IN);
    gtk_widget_show (style_frame);
    gtk_box_pack_start (GTK_BOX (hbox01), style_frame, FALSE, FALSE, 0);

    vbox02 = gtk_vbox_new (FALSE, 6);
    gtk_widget_show (vbox02);
    gtk_container_add (GTK_CONTAINER (style_frame), vbox02);

    render_method_spikes = gtk_radio_button_new_with_label (NULL, "Spikes");
    gtk_widget_show (render_method_spikes);
    gtk_box_pack_start (GTK_BOX (vbox02), render_method_spikes, TRUE, TRUE, 0);

    render_method_bars = gtk_radio_button_new_with_label_from_widget ((GtkRadioButton *)render_method_spikes, "Bars");
    gtk_widget_show (render_method_bars);
    gtk_box_pack_start (GTK_BOX (vbox02), render_method_bars, TRUE, TRUE, 0);

    fill_waveform = gtk_check_button_new_with_label ("Fill waveform");
    gtk_widget_show (fill_waveform);
    gtk_box_pack_start (GTK_BOX (vbox02), fill_waveform, TRUE, TRUE, 0);

    soundcloud_style = gtk_check_button_new_with_label ("Soundcloud style");
    gtk_widget_show (soundcloud_style);
    gtk_box_pack_start (GTK_BOX (vbox02), soundcloud_style, TRUE, TRUE, 0);

    shade_waveform = gtk_check_button_new_with_label ("Shade waveform");
    gtk_widget_show (shade_waveform);
    gtk_box_pack_start (GTK_BOX (vbox02), shade_waveform, TRUE, TRUE, 0);

    options_label = gtk_label_new (NULL);
    gtk_widget_show (options_label);

    options_frame = gtk_frame_new ("Options");
    gtk_frame_set_label_widget ((GtkFrame *)options_frame, options_label);
    gtk_frame_set_shadow_type ((GtkFrame *)options_frame, GTK_SHADOW_IN);
    gtk_widget_show (options_frame);
    gtk_box_pack_start (GTK_BOX (vbox01), options_frame, FALSE, FALSE, 0);

    vbox03 = gtk_vbox_new (FALSE, 6);
    gtk_widget_show (vbox03);
    gtk_container_add (GTK_CONTAINER (options_frame), vbox03);

    downmix_to_mono = gtk_check_button_new_with_label ("Downmix to mono");
    gtk_widget_show (downmix_to_mono);
    gtk_box_pack_start (GTK_BOX (vbox03), downmix_to_mono, FALSE, FALSE, 0);

    log_scale = gtk_check_button_new_with_label ("Logarithmic scale");
    gtk_widget_show (log_scale);
    gtk_box_pack_start (GTK_BOX (vbox03), log_scale, FALSE, FALSE, 0);

    display_rms = gtk_check_button_new_with_label ("Display RMS");
    gtk_widget_show (display_rms);
    gtk_box_pack_start (GTK_BOX (vbox03), display_rms, FALSE, FALSE, 0);

    display_ruler = gtk_check_button_new_with_label ("Display Ruler");
    gtk_widget_show (display_ruler);
    gtk_box_pack_start (GTK_BOX (vbox03), display_ruler, FALSE, FALSE, 0);

    dialog_action_area13 = gtk_dialog_get_action_area (GTK_DIALOG (waveform_properties));
    gtk_widget_show (dialog_action_area13);
    gtk_button_box_set_layout (GTK_BUTTON_BOX (dialog_action_area13), GTK_BUTTONBOX_END);

    resetbutton1 = gtk_button_new_with_label ("Reset to Defaults");
    gtk_widget_show (resetbutton1);
    gtk_box_pack_start (GTK_BOX (dialog_action_area13), resetbutton1, FALSE, FALSE, 0);

    closebutton1 = gtk_button_new_from_stock ("gtk-close");
    gtk_widget_show (closebutton1);
    gtk_dialog_add_action_widget (GTK_DIALOG (waveform_properties), closebutton1, GTK_RESPONSE_CLOSE);
    gtk_widget_set_can_default (closebutton1, TRUE);

    config_dialog_widgets_t widgets = {
        .background_color = background_color,
        .foreground_color = foreground_color,
        .foreground_rms_color = foreground_rms_color,
        .progressbar_color = progressbar_color,
        .ruler_color = ruler_color,
        .downmix_to_mono = downmix_to_mono,
        .log_scale = log_scale,
        .display_rms = display_rms,
        .display_ruler = display_ruler,
        .shade_waveform = shade_waveform,
        .soundcloud_style = soundcloud_style,
        .fill_waveform = fill_waveform,
        .render_method_spikes = render_method_spikes,
        .render_method_bars = render_method_bars,
        .updating = FALSE,
    };

    load_widgets_from_config (&widgets);

    g_signal_connect (resetbutton1, "clicked", G_CALLBACK (on_reset_clicked), &widgets);

    g_signal_connect (background_color, "color-set", G_CALLBACK (on_color_set), &widgets);
    g_signal_connect (foreground_color, "color-set", G_CALLBACK (on_color_set), &widgets);
    g_signal_connect (foreground_rms_color, "color-set", G_CALLBACK (on_color_set), &widgets);
    g_signal_connect (progressbar_color, "color-set", G_CALLBACK (on_color_set), &widgets);
    g_signal_connect (ruler_color, "color-set", G_CALLBACK (on_color_set), &widgets);

    g_signal_connect (downmix_to_mono, "toggled", G_CALLBACK (on_toggle_changed), &widgets);
    g_signal_connect (log_scale, "toggled", G_CALLBACK (on_toggle_changed), &widgets);
    g_signal_connect (display_rms, "toggled", G_CALLBACK (on_toggle_changed), &widgets);
    g_signal_connect (display_ruler, "toggled", G_CALLBACK (on_toggle_changed), &widgets);
    g_signal_connect (shade_waveform, "toggled", G_CALLBACK (on_toggle_changed), &widgets);
    g_signal_connect (soundcloud_style, "toggled", G_CALLBACK (on_toggle_changed), &widgets);
    g_signal_connect (fill_waveform, "toggled", G_CALLBACK (on_toggle_changed), &widgets);
    g_signal_connect (render_method_spikes, "toggled", G_CALLBACK (on_toggle_changed), &widgets);
    g_signal_connect (render_method_bars, "toggled", G_CALLBACK (on_toggle_changed), &widgets);

    gtk_dialog_run (GTK_DIALOG (waveform_properties));
    gtk_widget_destroy (waveform_properties);
#pragma GCC diagnostic pop
    return;
}

