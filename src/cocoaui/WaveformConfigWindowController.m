#import "WaveformConfigWindowController.h"

#include "config.h"
#include "waveform.h"

static NSColor *
colorFromRGB16 (waveform_rgb16_t rgb, uint16_t alpha)
{
    return [NSColor colorWithSRGBRed:rgb.red / 65535.0
                               green:rgb.green / 65535.0
                                blue:rgb.blue / 65535.0
                               alpha:alpha / 65535.0];
}

static void
rgb16FromColor (NSColor *color, waveform_rgb16_t *rgb, uint16_t *alpha)
{
    NSColor *srgb = [color colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
    if (!srgb) {
        return;
    }
    CGFloat r = 0, g = 0, b = 0, a = 1;
    [srgb getRed:&r green:&g blue:&b alpha:&a];
    rgb->red = (uint16_t)(fmin (fmax (r, 0.0), 1.0) * 65535.0 + 0.5);
    rgb->green = (uint16_t)(fmin (fmax (g, 0.0), 1.0) * 65535.0 + 0.5);
    rgb->blue = (uint16_t)(fmin (fmax (b, 0.0), 1.0) * 65535.0 + 0.5);
    *alpha = (uint16_t)(fmin (fmax (a, 0.0), 1.0) * 65535.0 + 0.5);
}

@interface WaveformConfigWindowController ()

@property (nonatomic) NSColorWell *bgColorWell;
@property (nonatomic) NSColorWell *fgColorWell;
@property (nonatomic) NSColorWell *rmsColorWell;
@property (nonatomic) NSColorWell *pbColorWell;
@property (nonatomic) NSColorWell *rulerColorWell;

@property (nonatomic) NSButton *spikesRadio;
@property (nonatomic) NSButton *barsRadio;
@property (nonatomic) NSButton *fillCheckbox;
@property (nonatomic) NSButton *soundcloudCheckbox;
@property (nonatomic) NSButton *shadeCheckbox;

@property (nonatomic) NSButton *downmixCheckbox;
@property (nonatomic) NSButton *logScaleCheckbox;
@property (nonatomic) NSButton *displayRmsCheckbox;
@property (nonatomic) NSButton *displayRulerCheckbox;

@end

@implementation WaveformConfigWindowController

- (instancetype)init {
    NSPanel *panel = [[NSPanel alloc] initWithContentRect:NSMakeRect(0, 0, 420, 380)
                                                styleMask:(NSWindowStyleMaskTitled | NSWindowStyleMaskClosable)
                                                  backing:NSBackingStoreBuffered
                                                    defer:YES];
    panel.title = @"Waveform Properties";
    panel.releasedWhenClosed = NO;

    self = [super initWithWindow:panel];
    if (self) {
        [self buildUI];
    }
    return self;
}

- (NSColorWell *)makeColorWell {
    NSColorWell *well = [[NSColorWell alloc] initWithFrame:NSMakeRect(0, 0, 44, 24)];
    well.translatesAutoresizingMaskIntoConstraints = NO;
    [well.widthAnchor constraintEqualToConstant:44].active = YES;
    [well.heightAnchor constraintEqualToConstant:24].active = YES;
    return well;
}

- (NSTextField *)makeLabel:(NSString *)text {
    NSTextField *label = [NSTextField labelWithString:text];
    label.translatesAutoresizingMaskIntoConstraints = NO;
    return label;
}

- (NSButton *)makeCheckbox:(NSString *)title action:(nullable SEL)action {
    NSButton *btn = [NSButton checkboxWithTitle:title target:self action:action];
    btn.translatesAutoresizingMaskIntoConstraints = NO;
    return btn;
}

- (void)buildUI {
    NSView *content = self.window.contentView;

    // Colors box
    NSBox *colorsBox = [[NSBox alloc] initWithFrame:NSZeroRect];
    colorsBox.title = @"Colors";
    colorsBox.translatesAutoresizingMaskIntoConstraints = NO;

    self.bgColorWell = [self makeColorWell];
    self.fgColorWell = [self makeColorWell];
    self.rmsColorWell = [self makeColorWell];
    self.pbColorWell = [self makeColorWell];
    self.rulerColorWell = [self makeColorWell];

    NSGridView *colorGrid = [NSGridView gridViewWithViews:@[
        @[self.bgColorWell, [self makeLabel:@"Background"]],
        @[self.fgColorWell, [self makeLabel:@"Waveform"]],
        @[self.rmsColorWell, [self makeLabel:@"RMS"]],
        @[self.pbColorWell, [self makeLabel:@"Progressbar"]],
        @[self.rulerColorWell, [self makeLabel:@"Ruler"]],
    ]];
    colorGrid.translatesAutoresizingMaskIntoConstraints = NO;
    colorGrid.rowSpacing = 6;
    colorGrid.columnSpacing = 10;
    colorGrid.yPlacement = NSGridCellPlacementCenter;
    [colorsBox.contentView addSubview:colorGrid];
    [NSLayoutConstraint activateConstraints:@[
        [colorGrid.topAnchor constraintEqualToAnchor:colorsBox.contentView.topAnchor constant:8],
        [colorGrid.leadingAnchor constraintEqualToAnchor:colorsBox.contentView.leadingAnchor constant:8],
        [colorGrid.trailingAnchor constraintEqualToAnchor:colorsBox.contentView.trailingAnchor constant:-8],
        [colorGrid.bottomAnchor constraintEqualToAnchor:colorsBox.contentView.bottomAnchor constant:-8],
    ]];

    // Style box
    NSBox *styleBox = [[NSBox alloc] initWithFrame:NSZeroRect];
    styleBox.title = @"Style";
    styleBox.translatesAutoresizingMaskIntoConstraints = NO;

    self.spikesRadio = [NSButton radioButtonWithTitle:@"Spikes" target:self action:@selector(renderMethodChanged:)];
    self.barsRadio = [NSButton radioButtonWithTitle:@"Bars" target:self action:@selector(renderMethodChanged:)];
    self.fillCheckbox = [self makeCheckbox:@"Fill waveform" action:nil];
    self.soundcloudCheckbox = [self makeCheckbox:@"Soundcloud style" action:@selector(soundcloudToggled:)];
    self.shadeCheckbox = [self makeCheckbox:@"Shade waveform" action:nil];

    NSStackView *styleStack = [NSStackView stackViewWithViews:@[
        self.spikesRadio,
        self.barsRadio,
        self.fillCheckbox,
        self.soundcloudCheckbox,
        self.shadeCheckbox,
    ]];
    styleStack.orientation = NSUserInterfaceLayoutOrientationVertical;
    styleStack.alignment = NSLayoutAttributeLeading;
    styleStack.spacing = 8;
    styleStack.translatesAutoresizingMaskIntoConstraints = NO;
    [styleBox.contentView addSubview:styleStack];
    [NSLayoutConstraint activateConstraints:@[
        [styleStack.topAnchor constraintEqualToAnchor:styleBox.contentView.topAnchor constant:8],
        [styleStack.leadingAnchor constraintEqualToAnchor:styleBox.contentView.leadingAnchor constant:8],
        [styleStack.trailingAnchor constraintEqualToAnchor:styleBox.contentView.trailingAnchor constant:-8],
        [styleStack.bottomAnchor constraintLessThanOrEqualToAnchor:styleBox.contentView.bottomAnchor constant:-8],
    ]];

    NSStackView *topRow = [NSStackView stackViewWithViews:@[colorsBox, styleBox]];
    topRow.orientation = NSUserInterfaceLayoutOrientationHorizontal;
    topRow.alignment = NSLayoutAttributeTop;
    topRow.distribution = NSStackViewDistributionFillEqually;
    topRow.spacing = 12;
    topRow.translatesAutoresizingMaskIntoConstraints = NO;

    // Options box
    NSBox *optionsBox = [[NSBox alloc] initWithFrame:NSZeroRect];
    optionsBox.title = @"Options";
    optionsBox.translatesAutoresizingMaskIntoConstraints = NO;

    self.downmixCheckbox = [self makeCheckbox:@"Downmix to mono" action:nil];
    self.logScaleCheckbox = [self makeCheckbox:@"Logarithmic scale" action:nil];
    self.displayRmsCheckbox = [self makeCheckbox:@"Display RMS" action:nil];
    self.displayRulerCheckbox = [self makeCheckbox:@"Display Ruler" action:nil];

    NSStackView *optionsStack = [NSStackView stackViewWithViews:@[
        self.downmixCheckbox,
        self.logScaleCheckbox,
        self.displayRmsCheckbox,
        self.displayRulerCheckbox,
    ]];
    optionsStack.orientation = NSUserInterfaceLayoutOrientationVertical;
    optionsStack.alignment = NSLayoutAttributeLeading;
    optionsStack.spacing = 6;
    optionsStack.translatesAutoresizingMaskIntoConstraints = NO;
    [optionsBox.contentView addSubview:optionsStack];
    [NSLayoutConstraint activateConstraints:@[
        [optionsStack.topAnchor constraintEqualToAnchor:optionsBox.contentView.topAnchor constant:8],
        [optionsStack.leadingAnchor constraintEqualToAnchor:optionsBox.contentView.leadingAnchor constant:8],
        [optionsStack.trailingAnchor constraintEqualToAnchor:optionsBox.contentView.trailingAnchor constant:-8],
        [optionsStack.bottomAnchor constraintEqualToAnchor:optionsBox.contentView.bottomAnchor constant:-8],
    ]];

    // Action buttons
    NSButton *applyBtn = [NSButton buttonWithTitle:@"Apply" target:self action:@selector(applyAction:)];
    NSButton *cancelBtn = [NSButton buttonWithTitle:@"Cancel" target:self action:@selector(cancelAction:)];
    cancelBtn.keyEquivalent = @"\033";
    NSButton *okBtn = [NSButton buttonWithTitle:@"OK" target:self action:@selector(okAction:)];
    okBtn.keyEquivalent = @"\r";

    NSStackView *buttonRow = [NSStackView stackViewWithViews:@[applyBtn, cancelBtn, okBtn]];
    buttonRow.orientation = NSUserInterfaceLayoutOrientationHorizontal;
    buttonRow.spacing = 8;
    buttonRow.translatesAutoresizingMaskIntoConstraints = NO;

    [content addSubview:topRow];
    [content addSubview:optionsBox];
    [content addSubview:buttonRow];

    [NSLayoutConstraint activateConstraints:@[
        [topRow.topAnchor constraintEqualToAnchor:content.topAnchor constant:16],
        [topRow.leadingAnchor constraintEqualToAnchor:content.leadingAnchor constant:16],
        [topRow.trailingAnchor constraintEqualToAnchor:content.trailingAnchor constant:-16],

        [optionsBox.topAnchor constraintEqualToAnchor:topRow.bottomAnchor constant:12],
        [optionsBox.leadingAnchor constraintEqualToAnchor:content.leadingAnchor constant:16],
        [optionsBox.trailingAnchor constraintEqualToAnchor:content.trailingAnchor constant:-16],

        [buttonRow.topAnchor constraintEqualToAnchor:optionsBox.bottomAnchor constant:14],
        [buttonRow.trailingAnchor constraintEqualToAnchor:content.trailingAnchor constant:-16],
        [buttonRow.bottomAnchor constraintEqualToAnchor:content.bottomAnchor constant:-16],
    ]];
}

- (void)loadFromConfig {
    load_config ();

    self.bgColorWell.color = colorFromRGB16 (CONFIG_BG_COLOR, CONFIG_BG_ALPHA);
    self.fgColorWell.color = colorFromRGB16 (CONFIG_FG_COLOR, CONFIG_FG_ALPHA);
    self.rmsColorWell.color = colorFromRGB16 (CONFIG_FG_RMS_COLOR, CONFIG_FG_RMS_ALPHA);
    self.pbColorWell.color = colorFromRGB16 (CONFIG_PB_COLOR, CONFIG_PB_ALPHA);
    self.rulerColorWell.color = colorFromRGB16 (CONFIG_RLR_COLOR, CONFIG_RLR_ALPHA);

    self.spikesRadio.state = (CONFIG_RENDER_METHOD == SPIKES) ? NSControlStateValueOn : NSControlStateValueOff;
    self.barsRadio.state = (CONFIG_RENDER_METHOD == BARS) ? NSControlStateValueOn : NSControlStateValueOff;
    self.fillCheckbox.state = CONFIG_FILL_WAVEFORM ? NSControlStateValueOn : NSControlStateValueOff;
    self.soundcloudCheckbox.state = CONFIG_SOUNDCLOUD_STYLE ? NSControlStateValueOn : NSControlStateValueOff;
    self.shadeCheckbox.state = CONFIG_SHADE_WAVEFORM ? NSControlStateValueOn : NSControlStateValueOff;

    self.downmixCheckbox.state = CONFIG_MIX_TO_MONO ? NSControlStateValueOn : NSControlStateValueOff;
    self.logScaleCheckbox.state = CONFIG_LOG_ENABLED ? NSControlStateValueOn : NSControlStateValueOff;
    self.displayRmsCheckbox.state = CONFIG_DISPLAY_RMS ? NSControlStateValueOn : NSControlStateValueOff;
    self.displayRulerCheckbox.state = CONFIG_DISPLAY_RULER ? NSControlStateValueOn : NSControlStateValueOff;

    self.displayRmsCheckbox.enabled = !CONFIG_SOUNDCLOUD_STYLE;
}

- (void)saveToConfig {
    rgb16FromColor (self.bgColorWell.color, &CONFIG_BG_COLOR, &CONFIG_BG_ALPHA);
    rgb16FromColor (self.fgColorWell.color, &CONFIG_FG_COLOR, &CONFIG_FG_ALPHA);
    rgb16FromColor (self.rmsColorWell.color, &CONFIG_FG_RMS_COLOR, &CONFIG_FG_RMS_ALPHA);
    rgb16FromColor (self.pbColorWell.color, &CONFIG_PB_COLOR, &CONFIG_PB_ALPHA);
    rgb16FromColor (self.rulerColorWell.color, &CONFIG_RLR_COLOR, &CONFIG_RLR_ALPHA);

    CONFIG_RENDER_METHOD = (self.barsRadio.state == NSControlStateValueOn) ? BARS : SPIKES;
    CONFIG_FILL_WAVEFORM = (self.fillCheckbox.state == NSControlStateValueOn) ? 1 : 0;
    CONFIG_SOUNDCLOUD_STYLE = (self.soundcloudCheckbox.state == NSControlStateValueOn);
    CONFIG_SHADE_WAVEFORM = (self.shadeCheckbox.state == NSControlStateValueOn);

    CONFIG_MIX_TO_MONO = (self.downmixCheckbox.state == NSControlStateValueOn);
    CONFIG_LOG_ENABLED = (self.logScaleCheckbox.state == NSControlStateValueOn);
    CONFIG_DISPLAY_RMS = (self.displayRmsCheckbox.state == NSControlStateValueOn);
    CONFIG_DISPLAY_RULER = (self.displayRulerCheckbox.state == NSControlStateValueOn);

    save_config ();
    deadbeef->sendmessage (DB_EV_CONFIGCHANGED, 0, 0, 0);
}

- (void)showPanel {
    NSColorPanel.sharedColorPanel.showsAlpha = YES;
    [self loadFromConfig];
    [self.window center];
    [self showWindow:nil];
    [self.window makeKeyAndOrderFront:nil];
}

- (void)renderMethodChanged:(id)sender {
    if (sender == self.spikesRadio) {
        self.spikesRadio.state = NSControlStateValueOn;
        self.barsRadio.state = NSControlStateValueOff;
    }
    else {
        self.spikesRadio.state = NSControlStateValueOff;
        self.barsRadio.state = NSControlStateValueOn;
    }
}

- (void)soundcloudToggled:(id)sender {
    self.displayRmsCheckbox.enabled = (self.soundcloudCheckbox.state != NSControlStateValueOn);
}

- (void)applyAction:(id)sender {
    [self saveToConfig];
}

- (void)cancelAction:(id)sender {
    [self close];
}

- (void)okAction:(id)sender {
    [self saveToConfig];
    [self close];
}

@end
