#import "WaveformView.h"

#include <math.h>
#include <deadbeef/deadbeef.h>
#include "config.h"
#include "ruler_scale.h"
#include "waveform_core.h"
#include "waveform_render_data.h"

#define DISTANCE_THRESHOLD (100.0)
#define RULER_HEIGHT (20.0)

static double
measureNSStringWidth (const char *text, void *ctx)
{
    NSDictionary *attrs = (__bridge NSDictionary *)ctx;
    NSString *str = [NSString stringWithUTF8String:text];
    return [str sizeWithAttributes:attrs].width;
}

@interface WaveformView () {
    waveform_colors_t _colors;
    waveform_colors_t _colorsShaded;
    CGImageRef _unplayedImage;
    CGImageRef _shadedImage;
    NSSize _cachedWaveSize;
    CGFloat _cachedScale;

    BOOL _seekbarMoving;
    CGFloat _seekbarMoveX;
}

@property (nonatomic, strong, nullable) NSTimer *resizeTimer;

@end

@implementation WaveformView

- (instancetype)initWithFrame:(NSRect)frameRect {
    self = [super initWithFrame:frameRect];
    if (self) {
        waveform_colors_from_config (&_colors, &_colorsShaded);
    }
    return self;
}

- (void)dealloc {
    [self.resizeTimer invalidate];
    self.resizeTimer = nil;
    if (_unplayedImage) {
        CGImageRelease (_unplayedImage);
        _unplayedImage = NULL;
    }
    if (_shadedImage) {
        CGImageRelease (_shadedImage);
        _shadedImage = NULL;
    }
}

- (BOOL)isFlipped {
    return YES;
}

- (NSSize)intrinsicContentSize {
    return NSMakeSize (NSViewNoIntrinsicMetric, 96.0);
}

- (NSRect)rulerRectForBounds:(NSRect)bounds {
    if (!CONFIG_DISPLAY_RULER || bounds.size.height <= RULER_HEIGHT) {
        return NSZeroRect;
    }
    return NSMakeRect (0, 0, bounds.size.width, RULER_HEIGHT);
}

- (NSRect)waveformRectForBounds:(NSRect)bounds {
    CGFloat top = (CONFIG_DISPLAY_RULER && bounds.size.height > RULER_HEIGHT) ? RULER_HEIGHT : 0.0;
    return NSMakeRect (0, top, bounds.size.width, MAX (0.0, bounds.size.height - top));
}

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    [self scheduleDebouncedRebuild];
}

- (void)viewDidChangeBackingProperties {
    [super viewDidChangeBackingProperties];
    [self scheduleDebouncedRebuild];
}

- (void)scheduleDebouncedRebuild {
    [self.resizeTimer invalidate];
    __weak typeof(self) weakSelf = self;
    self.resizeTimer = [NSTimer scheduledTimerWithTimeInterval:0.1
                                                       repeats:NO
                                                         block:^(NSTimer * _Nonnull timer) {
        [weakSelf rebuildWaveformSurfaces];
    }];
}

- (void)reloadColorsAndRebuildSurfaces {
    waveform_colors_from_config (&_colors, &_colorsShaded);
    [self rebuildWaveformSurfaces];
}

- (void)invalidatePlayhead {
    [self setNeedsDisplay:YES];
}

#pragma mark - Offscreen Waveform Rendering (CoreGraphics)

static void
drawSoundcloudGradientForPath (CGContextRef ctx, const color_t *fg, CGRect rect, BOOL isStroke)
{
    CGContextSaveGState (ctx);
    if (isStroke) {
        CGContextReplacePathWithStrokedPath (ctx);
    }
    CGContextClip (ctx);

    CGColorSpaceRef cs = CGColorSpaceCreateWithName (kCGColorSpaceSRGB);
    CGFloat comps[16] = {
        fg->r, fg->g, fg->b, 0.7,
        fg->r, fg->g, fg->b, 1.0,
        fg->r, fg->g, fg->b, 0.5,
        fg->r, fg->g, fg->b, 0.5,
    };
    CGFloat locs[4] = { 0.0, 0.7, 0.7, 1.0 };
    CGGradientRef grad = CGGradientCreateWithColorComponents (cs, comps, locs, 4);
    CGContextDrawLinearGradient (ctx,
                                 grad,
                                 CGPointMake (rect.origin.x, rect.origin.y),
                                 CGPointMake (rect.origin.x, rect.origin.y + rect.size.height),
                                 0);
    CGGradientRelease (grad);
    CGColorSpaceRelease (cs);
    CGContextRestoreGState (ctx);
}

static void
drawChannelBars (CGContextRef ctx,
                 const waveform_sample_t *samples,
                 int width_i,
                 const waveform_colors_t *colors,
                 CGRect rect,
                 BOOL isRMS)
{
    double y_scale_1 = CONFIG_SOUNDCLOUD_STYLE ? (0.7 * rect.size.height) : (0.5 * rect.size.height);
    double y_scale_2 = rect.size.height - y_scale_1;
    double y_center = rect.origin.y + y_scale_1;

    CGContextSaveGState (ctx);
    CGContextSetShouldAntialias (ctx, false);
    CGContextSetLineWidth (ctx, 1.0);

    const color_t *c = isRMS ? &colors->rms : &colors->fg;
    CGContextSetRGBStrokeColor (ctx, c->r, c->g, c->b, c->a);

    CGContextBeginPath (ctx);
    for (int x = 0; x < width_i; x++) {
        double s1 = isRMS ? samples[x].rms : samples[x].max;
        double s2 = isRMS ? -samples[x].rms : samples[x].min;
        double px = rect.origin.x + x + 0.5;
        double y1 = y_center - sample_value_scale ((float)s1, (float)y_scale_1, CONFIG_LOG_ENABLED);
        double y2 = y_center - sample_value_scale ((float)s2, (float)y_scale_2, CONFIG_LOG_ENABLED);
        if (!isRMS && fabs (y2 - y1) < 1.0) {
            double mid = 0.5 * (y1 + y2);
            y1 = mid - 0.5;
            y2 = mid + 0.5;
        }
        CGContextMoveToPoint (ctx, px, y1);
        CGContextAddLineToPoint (ctx, px, y2);
    }

    if (CONFIG_SOUNDCLOUD_STYLE) {
        drawSoundcloudGradientForPath (ctx, &colors->fg, rect, YES);
    }
    else {
        CGContextStrokePath (ctx);
    }

    CGContextRestoreGState (ctx);
}

static void
drawChannelSpikes (CGContextRef ctx,
                   const waveform_sample_t *samples,
                   int width_i,
                   const waveform_colors_t *colors,
                   CGRect rect,
                   BOOL isRMS)
{
    double y_scale_1 = CONFIG_SOUNDCLOUD_STYLE ? (0.7 * rect.size.height) : (0.5 * rect.size.height);
    double y_scale_2 = rect.size.height - y_scale_1;
    double y_center = rect.origin.y + y_scale_1;

    CGContextSaveGState (ctx);
    CGContextSetShouldAntialias (ctx, true);
    CGContextSetLineWidth (ctx, 1.0);

    const color_t *c = isRMS ? &colors->rms : &colors->fg;
    CGContextSetRGBStrokeColor (ctx, c->r, c->g, c->b, c->a);
    CGContextSetRGBFillColor (ctx, c->r, c->g, c->b, c->a);

    CGContextBeginPath (ctx);
    CGContextMoveToPoint (ctx, rect.origin.x, y_center);
    for (int x = 0; x < width_i; x++) {
        double s1 = isRMS ? samples[x].rms : samples[x].max;
        double s2 = isRMS ? -samples[x].rms : samples[x].min;
        double y1 = y_center - sample_value_scale ((float)s1, (float)y_scale_1, CONFIG_LOG_ENABLED);
        double y2 = y_center - sample_value_scale ((float)s2, (float)y_scale_2, CONFIG_LOG_ENABLED);
        if (!isRMS && CONFIG_FILL_WAVEFORM && fabs (y2 - y1) < 1.0) {
            y1 = 0.5 * (y1 + y2) - 0.5;
        }
        CGContextAddLineToPoint (ctx, rect.origin.x + x, y1);
    }
    for (int x = width_i - 1; x >= 0; x--) {
        double s1 = isRMS ? samples[x].rms : samples[x].max;
        double s2 = isRMS ? -samples[x].rms : samples[x].min;
        double y1 = y_center - sample_value_scale ((float)s1, (float)y_scale_1, CONFIG_LOG_ENABLED);
        double y2 = y_center - sample_value_scale ((float)s2, (float)y_scale_2, CONFIG_LOG_ENABLED);
        if (!isRMS && CONFIG_FILL_WAVEFORM && fabs (y2 - y1) < 1.0) {
            y2 = 0.5 * (y1 + y2) + 0.5;
        }
        CGContextAddLineToPoint (ctx, rect.origin.x + x, y2);
    }

    if (!CONFIG_FILL_WAVEFORM) {
        if (CONFIG_SOUNDCLOUD_STYLE) {
            drawSoundcloudGradientForPath (ctx, &colors->fg, rect, YES);
        }
        else {
            CGContextStrokePath (ctx);
        }
    }
    else {
        CGContextAddLineToPoint (ctx, rect.origin.x, y_center);
        CGContextClosePath (ctx);
        if (CONFIG_SOUNDCLOUD_STYLE) {
            drawSoundcloudGradientForPath (ctx, &colors->fg, rect, NO);
        }
        else {
            CGContextFillPath (ctx);
        }
    }

    CGContextRestoreGState (ctx);
}

- (nullable CGImageRef)createWaveformImageWithRenderData:(nullable waveform_data_render_t *)renderData
                                                    size:(NSSize)size
                                                   scale:(CGFloat)scale
                                                  shaded:(BOOL)shaded CF_RETURNS_RETAINED {
    int pixelW = (int)ceil (size.width * scale);
    int pixelH = (int)ceil (size.height * scale);
    if (pixelW <= 0 || pixelH <= 0) {
        return NULL;
    }

    CGColorSpaceRef cs = CGColorSpaceCreateWithName (kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate (NULL,
                                              pixelW,
                                              pixelH,
                                              8,
                                              pixelW * 4,
                                              cs,
                                              kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);
    CGColorSpaceRelease (cs);
    if (!ctx) {
        return NULL;
    }

    // Flip context so y=0 is at top, matching isFlipped=YES, working in physical pixels
    CGContextTranslateCTM (ctx, 0, pixelH);
    CGContextScaleCTM (ctx, 1.0, -1.0);

    CGRect fullRect = CGRectMake (0, 0, pixelW, pixelH);
    CGContextSetRGBFillColor (ctx, _colors.bg.r, _colors.bg.g, _colors.bg.b, _colors.bg.a);
    CGContextFillRect (ctx, fullRect);

    if (renderData && renderData->num_channels > 0 && renderData->num_samples > 0) {
        int channels = renderData->num_channels;
        double channelHeight = (double)pixelH / channels;
        double waveHeight = 0.9 * channelHeight;
        double y = (channelHeight - waveHeight) / 2.0;

        const waveform_colors_t *colors = (CONFIG_SHADE_WAVEFORM && shaded) ? &_colorsShaded : &_colors;

        for (int ch = 0; ch < channels; ch++, y += channelHeight) {
            CGRect chRect = CGRectMake (0, y, pixelW, waveHeight);
            const waveform_sample_t *samples = renderData->samples[ch];
            int width_i = renderData->num_samples;

            if (CONFIG_RENDER_METHOD == BARS) {
                drawChannelBars (ctx, samples, width_i, colors, chRect, NO);
                if (CONFIG_DISPLAY_RMS && !CONFIG_SOUNDCLOUD_STYLE) {
                    drawChannelBars (ctx, samples, width_i, colors, chRect, YES);
                }
            }
            else {
                drawChannelSpikes (ctx, samples, width_i, colors, chRect, NO);
                if (CONFIG_DISPLAY_RMS && !CONFIG_SOUNDCLOUD_STYLE) {
                    drawChannelSpikes (ctx, samples, width_i, colors, chRect, YES);
                }
            }
        }

        if (!CONFIG_SHADE_WAVEFORM && shaded) {
            CGContextSetRGBFillColor (ctx,
                                      _colorsShaded.pb.r,
                                      _colorsShaded.pb.g,
                                      _colorsShaded.pb.b,
                                      _colorsShaded.pb.a);
            CGContextFillRect (ctx, fullRect);
        }
    }

    CGImageRef img = CGBitmapContextCreateImage (ctx);
    CGContextRelease (ctx);
    return img;
}

- (void)rebuildWaveformSurfaces {
    [self.resizeTimer invalidate];
    self.resizeTimer = nil;

    NSRect waveRect = [self waveformRectForBounds:self.bounds];
    if (waveRect.size.width <= 0.0 || waveRect.size.height <= 0.0) {
        [self setNeedsDisplay:YES];
        return;
    }

    CGFloat scale = self.window.backingScaleFactor;
    if (scale <= 0.0) {
        scale = NSScreen.mainScreen.backingScaleFactor;
    }
    if (scale <= 0.0) {
        scale = 1.0;
    }

    int pixelW = (int)ceil (waveRect.size.width * scale);
    int pixelH = (int)ceil (waveRect.size.height * scale);
    if (pixelW <= 0 || pixelH <= 0) {
        [self setNeedsDisplay:YES];
        return;
    }

    wavedata_t snapshot = {0};
    [self.delegate waveformViewCopyWaveDataTo:&snapshot];

    waveform_data_render_t *renderData = NULL;
    if (snapshot.data && snapshot.data_len > 0 && snapshot.channels > 0) {
        renderData = waveform_render_data_build (&snapshot, pixelW, CONFIG_MIX_TO_MONO);
    }
    free (snapshot.data);

    if (_unplayedImage) {
        CGImageRelease (_unplayedImage);
        _unplayedImage = NULL;
    }
    if (_shadedImage) {
        CGImageRelease (_shadedImage);
        _shadedImage = NULL;
    }

    _unplayedImage = [self createWaveformImageWithRenderData:renderData size:waveRect.size scale:scale shaded:NO];
    _shadedImage = [self createWaveformImageWithRenderData:renderData size:waveRect.size scale:scale shaded:YES];
    _cachedWaveSize = waveRect.size;
    _cachedScale = scale;

    if (renderData) {
        waveform_data_render_free (renderData);
    }

    [self setNeedsDisplay:YES];
}

#pragma mark - Drawing

- (void)drawRulerInContext:(CGContextRef)ctx rect:(NSRect)rect duration:(float)duration {
    if (rect.size.width <= 0 || rect.size.height <= 0) {
        return;
    }

    CGContextSaveGState (ctx);
    CGContextSetRGBFillColor (ctx, _colors.bg.r, _colors.bg.g, _colors.bg.b, 1.0);
    CGContextFillRect (ctx, rect);

    CGContextSetShouldAntialias (ctx, false);
    CGContextSetLineWidth (ctx, RULER_LINE_WIDTH);
    CGContextSetRGBStrokeColor (ctx, _colors.rlr.r, _colors.rlr.g, _colors.rlr.b, _colors.rlr.a);

    CGFloat bottom = NSMaxY (rect) - 0.5;
    CGContextMoveToPoint (ctx, NSMinX (rect), bottom);
    CGContextAddLineToPoint (ctx, NSMaxX (rect), bottom);
    CGContextStrokePath (ctx);

    if (duration <= 0.f) {
        CGContextRestoreGState (ctx);
        return;
    }

    NSColor *rlrColor = [NSColor colorWithSRGBRed:_colors.rlr.r
                                            green:_colors.rlr.g
                                             blue:_colors.rlr.b
                                            alpha:_colors.rlr.a];
    NSDictionary *attrs = @{
        NSFontAttributeName: [NSFont systemFontOfSize:RULER_FONT_SIZE],
        NSForegroundColorAttributeName: rlrColor,
    };

    ruler_time_resolution_t resolutions[N_TIME_IDS];
    ruler_time_resolution_build (resolutions, duration);
    ruler_time_resolution_t *res = ruler_time_find_resolution (resolutions,
                                                               duration,
                                                               rect.size.width,
                                                               measureNSStringWidth,
                                                               (__bridge void *)attrs);
    if (!res) {
        CGContextRestoreGState (ctx);
        return;
    }

    double x_start = res->value.value / duration * rect.size.width;
    double center_abs = rect.origin.y + rect.size.height / 2.0;
    double marker_height = rect.size.height / 2.0;
    NSSize sampleSize = [@"0:00" sizeWithAttributes:attrs];
    double text_y = rect.origin.y + (rect.size.height - sampleSize.height) / 2.0;

    double x = rect.origin.x;
    for (int i = 1; i <= res->n; i++) {
        // Sub-markers
        int sub_div = res->value.sub_div;
        double marker_dist = x_start / sub_div;
        if (marker_dist >= RULER_SUB_MARKER_SPACING_MIN) {
            double m_height = floor (marker_height / 3.0);
            double sx = x + marker_dist;
            for (int j = 1; j < sub_div; j++) {
                CGContextMoveToPoint (ctx, sx, bottom);
                CGContextAddLineToPoint (ctx, sx, bottom - m_height);
                sx += marker_dist;
            }
            CGContextStrokePath (ctx);
        }

        x += x_start;

        // Major tick
        CGContextMoveToPoint (ctx, x, center_abs);
        CGContextAddLineToPoint (ctx, x, bottom);
        CGContextStrokePath (ctx);

        // Label
        char time_text[100] = "";
        ruler_format_time (time_text, sizeof (time_text), &res->value, i);
        NSString *label = [NSString stringWithUTF8String:time_text];
        CGContextSaveGState (ctx);
        CGContextSetShouldAntialias (ctx, true);
        [label drawAtPoint:NSMakePoint (x + RULER_TEXT_MARKER_SPACING, text_y) withAttributes:attrs];
        CGContextRestoreGState (ctx);
    }

    // Sub-markers after last label
    int sub_div = res->value.sub_div;
    double marker_dist = x_start / sub_div;
    if (marker_dist >= RULER_SUB_MARKER_SPACING_MIN) {
        double m_height = floor (marker_height / 3.0);
        double sx = x + marker_dist;
        for (int j = 1; j < sub_div; j++) {
            CGContextMoveToPoint (ctx, sx, bottom);
            CGContextAddLineToPoint (ctx, sx, bottom - m_height);
            sx += marker_dist;
        }
        CGContextStrokePath (ctx);
    }

    CGContextRestoreGState (ctx);
}

- (void)drawCenteredText:(NSString *)text inRect:(NSRect)rect color:(const color_t *)clr {
    NSColor *nsColor = [NSColor colorWithSRGBRed:clr->r green:clr->g blue:clr->b alpha:clr->a];
    NSDictionary *attrs = @{
        NSFontAttributeName: [NSFont systemFontOfSize:CONFIG_FONT_SIZE],
        NSForegroundColorAttributeName: nsColor,
    };
    NSSize sz = [text sizeWithAttributes:attrs];
    NSPoint pt = NSMakePoint (rect.origin.x + (rect.size.width - sz.width) / 2.0,
                              rect.origin.y + (rect.size.height - sz.height) / 2.0);
    [text drawAtPoint:pt withAttributes:attrs];
}

- (void)drawSeekingCursorInContext:(CGContextRef)ctx rect:(NSRect)rect duration:(float)duration {
    CGFloat seekPos = floor (fmin (fmax (_seekbarMoveX, rect.origin.x), NSMaxX (rect)));
    CGFloat cursorW = CONFIG_CURSOR_WIDTH;

    CGContextSetRGBFillColor (ctx, _colors.pb.r, _colors.pb.g, _colors.pb.b, _colors.pb.a);
    CGContextFillRect (ctx, CGRectMake (seekPos - cursorW, rect.origin.y, cursorW, rect.size.height));

    if (rect.size.width > 0 && duration > 0.f) {
        float curTime = fminf (fmaxf ((float)((seekPos - rect.origin.x) * duration / rect.size.width), 0.f), duration);
        int totalSec = (int)roundf (curTime);
        int hr = totalSec / 3600;
        int mn = (totalSec % 3600) / 60;
        int sc = totalSec % 60;
        NSString *timeStr = [NSString stringWithFormat:@"%02d:%02d:%02d", hr, mn, sc];

        NSFont *font = [NSFont monospacedDigitSystemFontOfSize:20.0 weight:NSFontWeightBold];
        NSColor *textColor = [NSColor.whiteColor shadowWithLevel:0.1];
        NSColor *bgColor = [[NSColor.windowBackgroundColor shadowWithLevel:0.7] colorWithAlphaComponent:0.5];
        NSDictionary *attrs = @{
            NSFontAttributeName: font,
            NSForegroundColorAttributeName: textColor,
        };
        NSSize textSize = [timeStr sizeWithAttributes:attrs];
        CGFloat pillW = MAX (120.0, ceil (textSize.width) + 16.0);
        CGFloat pillH = MAX (26.0, ceil (textSize.height) + 4.0);
        if (pillW > rect.size.width) {
            pillW = rect.size.width;
        }
        if (pillH > rect.size.height) {
            pillH = rect.size.height;
        }

        CGFloat recX = floor (seekPos - pillW / 2.0);
        if (recX < rect.origin.x) {
            recX = rect.origin.x;
        }
        if (recX + pillW > NSMaxX (rect)) {
            recX = NSMaxX (rect) - pillW;
        }
        CGFloat recY = floor (rect.origin.y + (rect.size.height - pillH) / 2.0);

        CGContextSaveGState (ctx);
        [bgColor setFill];
        [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect (recX, recY, pillW, pillH)
                                         xRadius:4.0
                                         yRadius:4.0] fill];
        NSPoint textPt = NSMakePoint (recX + (pillW - textSize.width) / 2.0,
                                      recY + (pillH - textSize.height) / 2.0);
        [timeStr drawAtPoint:textPt withAttributes:attrs];
        CGContextRestoreGState (ctx);
    }
}

static void
drawFlippedCGImage (CGContextRef ctx, CGImageRef img, CGRect rect)
{
    CGContextSaveGState (ctx);
    CGContextTranslateCTM (ctx, rect.origin.x, rect.origin.y + rect.size.height);
    CGContextScaleCTM (ctx, 1.0, -1.0);
    CGContextDrawImage (ctx, CGRectMake (0, 0, rect.size.width, rect.size.height), img);
    CGContextRestoreGState (ctx);
}

- (void)drawRect:(NSRect)dirtyRect {
    CGContextRef ctx = NSGraphicsContext.currentContext.CGContext;
    if (!ctx) {
        return;
    }

    NSRect bounds = self.bounds;
    NSRect rulerRect = [self rulerRectForBounds:bounds];
    NSRect waveRect = [self waveformRectForBounds:bounds];

    if (!_unplayedImage && waveRect.size.width > 0 && waveRect.size.height > 0) {
        [self rebuildWaveformSurfaces];
    }

    // Background fallback
    CGContextSetRGBFillColor (ctx, _colors.bg.r, _colors.bg.g, _colors.bg.b, _colors.bg.a);
    CGContextFillRect (ctx, bounds);

    // Draw unplayed waveform image
    if (_unplayedImage && waveRect.size.width > 0 && waveRect.size.height > 0) {
        drawFlippedCGImage (ctx, _unplayedImage, waveRect);
    }

    float duration = 0.f;
    BOOL stopped = [self.delegate waveformViewIsStopped];
    DB_playItem_t *trk = stopped ? NULL : deadbeef->streamer_get_playing_track ();
    if (trk) {
        duration = deadbeef->pl_get_item_duration (trk);

        deadbeef->pl_lock ();
        const char *trkUri = deadbeef->pl_find_meta_raw (trk, ":URI");
        int isLocal = trkUri ? deadbeef->is_local_file (trkUri) : 0;
        deadbeef->pl_unlock ();

        if (!isLocal) {
            CGContextSetRGBFillColor (ctx, _colors.bg.r, _colors.bg.g, _colors.bg.b, _colors.bg.a);
            CGContextFillRect (ctx, waveRect);
            [self drawCenteredText:@"Streaming..." inRect:waveRect color:&_colors.font];
        }
        else if (duration > 0.f && waveRect.size.width > 0 && waveRect.size.height > 0) {
            float pos = (deadbeef->streamer_get_playpos () * (float)waveRect.size.width) / duration + (float)waveRect.origin.x;
            CGFloat cursorW = CONFIG_CURSOR_WIDTH;
            CGFloat playedW = MAX (0.0, (CGFloat)pos - cursorW - waveRect.origin.x);

            if (_shadedImage && playedW > 0.0) {
                CGContextSaveGState (ctx);
                CGContextClipToRect (ctx, CGRectMake (waveRect.origin.x, waveRect.origin.y, playedW, waveRect.size.height));
                drawFlippedCGImage (ctx, _shadedImage, waveRect);
                CGContextRestoreGState (ctx);
            }

            // Playhead cursor
            CGContextSetRGBFillColor (ctx, _colors.pb.r, _colors.pb.g, _colors.pb.b, _colors.pb.a);
            CGContextFillRect (ctx, CGRectMake (pos - cursorW, waveRect.origin.y, cursorW, waveRect.size.height));

            if (_seekbarMoving) {
                [self drawSeekingCursorInContext:ctx rect:waveRect duration:duration];
            }
        }

        deadbeef->pl_item_unref (trk);
    }

    // Ruler
    if (CONFIG_DISPLAY_RULER && rulerRect.size.height > 0) {
        [self drawRulerInContext:ctx rect:rulerRect duration:duration];
    }

    // Optional border
    if (CONFIG_BORDER_WIDTH > 0) {
        CGContextSaveGState (ctx);
        CGContextSetLineWidth (ctx, 1.0);
        CGContextSetRGBStrokeColor (ctx, 0.5, 0.5, 0.5, 0.5);
        CGContextStrokeRect (ctx, CGRectInset (bounds, 0.5, 0.5));
        CGContextRestoreGState (ctx);
    }
}

#pragma mark - User Interaction

- (void)mouseDown:(NSEvent *)event {
    NSPoint pt = [self convertPoint:event.locationInWindow fromView:nil];
    _seekbarMoving = YES;
    _seekbarMoveX = pt.x;
    [self setNeedsDisplay:YES];
}

- (void)mouseDragged:(NSEvent *)event {
    NSPoint pt = [self convertPoint:event.locationInWindow fromView:nil];
    NSRect waveRect = [self waveformRectForBounds:self.bounds];
    if (pt.x < -DISTANCE_THRESHOLD
        || pt.x > waveRect.size.width + DISTANCE_THRESHOLD
        || pt.y < -DISTANCE_THRESHOLD
        || pt.y > self.bounds.size.height + DISTANCE_THRESHOLD) {
        _seekbarMoving = NO;
    }
    else {
        _seekbarMoving = YES;
        _seekbarMoveX = pt.x;
    }
    [self setNeedsDisplay:YES];
}

- (void)mouseUp:(NSEvent *)event {
    if (_seekbarMoving) {
        NSPoint pt = [self convertPoint:event.locationInWindow fromView:nil];
        NSRect waveRect = [self waveformRectForBounds:self.bounds];
        DB_playItem_t *trk = deadbeef->streamer_get_playing_track ();
        if (trk && waveRect.size.width > 0) {
            float dur = deadbeef->pl_get_item_duration (trk);
            if (dur > 0.f) {
                float timeMs = fmaxf (0.f, (float)((pt.x - waveRect.origin.x) * dur / waveRect.size.width) * 1000.f);
                deadbeef->sendmessage (DB_EV_SEEK, 0, (uint32_t)timeMs, 0);
            }
            deadbeef->pl_item_unref (trk);
        }
    }
    _seekbarMoving = NO;
    [self setNeedsDisplay:YES];
}

- (void)otherMouseUp:(NSEvent *)event {
    if (event.buttonNumber == 2) {
        deadbeef->sendmessage (DB_EV_TOGGLE_PAUSE, 0, 0, 0);
    }
}

- (void)scrollWheel:(NSEvent *)event {
    if (!CONFIG_SCROLL_ENABLED) {
        [super scrollWheel:event];
        return;
    }

    CGFloat dy = event.scrollingDeltaY;
    if (fabs (dy) < 0.01) {
        return;
    }

    DB_playItem_t *trk = deadbeef->streamer_get_playing_track ();
    if (trk) {
        int duration = (int)(deadbeef->pl_get_item_duration (trk) * 1000.f);
        if (duration > 0) {
            int curTime = (int)(deadbeef->streamer_get_playpos () * 1000.f);
            int step = duration / 30;
            if (step < 1000) step = 1000;
            if (step > 3600000) step = 3600000;

            int target = (dy > 0) ? MIN (duration, curTime + step) : MAX (0, curTime - step);
            deadbeef->sendmessage (DB_EV_SEEK, 0, (uint32_t)target, 0);
        }
        deadbeef->pl_item_unref (trk);
    }
}

- (nullable NSMenu *)menuForEvent:(NSEvent *)event {
    NSMenu *menu = [[NSMenu alloc] initWithTitle:@"Waveform"];
    NSMenuItem *item = [[NSMenuItem alloc] initWithTitle:@"Configure..."
                                                  action:@selector(configureAction:)
                                           keyEquivalent:@""];
    item.target = self;
    [menu addItem:item];
    return menu;
}

- (void)configureAction:(id)sender {
    [self.delegate waveformViewDidRequestConfigure:self];
}

@end
