#import "WaveformConfigViewController.h"

#include <math.h>
#include "config.h"
#include "waveform.h"

static const CGFloat kPadding = 16;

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

@interface WaveformConfigViewController ()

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

@implementation WaveformConfigViewController

#pragma mark - View construction

- (NSTextField *)labelWithString:(NSString *)string {
    NSTextField *label = [NSTextField labelWithString:string];
    label.alignment = NSTextAlignmentRight;
    return label;
}

- (NSStackView *)rowWithViews:(NSArray<NSView *> *)views spacing:(CGFloat)spacing {
    NSStackView *row = [NSStackView stackViewWithViews:views];
    row.orientation = NSUserInterfaceLayoutOrientationHorizontal;
    row.spacing = spacing;
    return row;
}

- (NSStackView *)columnWithViews:(NSArray<NSView *> *)views spacing:(CGFloat)spacing {
    NSStackView *col = [NSStackView stackViewWithViews:views];
    col.orientation = NSUserInterfaceLayoutOrientationVertical;
    col.alignment = NSLayoutAttributeLeading;
    col.spacing = spacing;
    return col;
}

- (NSColorWell *)makeColorWell {
    NSColorWell *well = [NSColorWell new];
    well.target = self;
    well.action = @selector(settingChanged:);
    [well.widthAnchor constraintEqualToConstant:44].active = YES;
    [well.heightAnchor constraintEqualToConstant:23].active = YES;
    return well;
}

- (void)loadView {
    self.bgColorWell = [self makeColorWell];
    self.fgColorWell = [self makeColorWell];
    self.rmsColorWell = [self makeColorWell];
    self.pbColorWell = [self makeColorWell];
    self.rulerColorWell = [self makeColorWell];

    self.spikesRadio = [NSButton radioButtonWithTitle:@"Spikes" target:self action:@selector(renderMethodChanged:)];
    self.barsRadio = [NSButton radioButtonWithTitle:@"Bars" target:self action:@selector(renderMethodChanged:)];
    self.fillCheckbox = [NSButton checkboxWithTitle:@"Fill waveform" target:self action:@selector(settingChanged:)];
    self.soundcloudCheckbox = [NSButton checkboxWithTitle:@"Soundcloud style" target:self action:@selector(soundcloudToggled:)];
    self.shadeCheckbox = [NSButton checkboxWithTitle:@"Shade waveform" target:self action:@selector(settingChanged:)];

    self.downmixCheckbox = [NSButton checkboxWithTitle:@"Downmix to mono" target:self action:@selector(settingChanged:)];
    self.logScaleCheckbox = [NSButton checkboxWithTitle:@"Logarithmic scale" target:self action:@selector(settingChanged:)];
    self.displayRmsCheckbox = [NSButton checkboxWithTitle:@"Display RMS" target:self action:@selector(settingChanged:)];
    self.displayRulerCheckbox = [NSButton checkboxWithTitle:@"Display Ruler" target:self action:@selector(settingChanged:)];

    NSButton *resetButton = [NSButton buttonWithTitle:@"Reset to Defaults" target:self action:@selector(resetButtonAction:)];
    NSButton *closeButton = [NSButton buttonWithTitle:@"Close" target:self action:@selector(closeAction:)];
    closeButton.keyEquivalent = @"\r";
    NSStackView *buttonsRow = [self rowWithViews:@[resetButton, closeButton] spacing:8];

    NSStackView *styleChecks = [self columnWithViews:@[
        self.fillCheckbox,
        self.soundcloudCheckbox,
        self.shadeCheckbox,
    ] spacing:6];

    NSStackView *optionsChecks = [self columnWithViews:@[
        self.downmixCheckbox,
        self.logScaleCheckbox,
        self.displayRmsCheckbox,
        self.displayRulerCheckbox,
    ] spacing:6];

    NSGridView *grid = [NSGridView gridViewWithViews:@[
        @[[self labelWithString:@"Background:"], self.bgColorWell],
        @[[self labelWithString:@"Waveform:"], self.fgColorWell],
        @[[self labelWithString:@"RMS:"], self.rmsColorWell],
        @[[self labelWithString:@"Progressbar:"], self.pbColorWell],
        @[[self labelWithString:@"Ruler:"], self.rulerColorWell],
        @[[self labelWithString:@"Style:"], [self rowWithViews:@[self.spikesRadio, self.barsRadio] spacing:12]],
        @[NSGridCell.emptyContentView, styleChecks],
        @[[self labelWithString:@"Options:"], optionsChecks],
        @[NSGridCell.emptyContentView, buttonsRow],
    ]];
    grid.rowSpacing = 10;
    grid.columnSpacing = 8;
    grid.translatesAutoresizingMaskIntoConstraints = NO;
    [grid columnAtIndex:0].xPlacement = NSGridCellPlacementTrailing;
    [grid columnAtIndex:1].xPlacement = NSGridCellPlacementLeading;
    [grid rowAtIndex:7].yPlacement = NSGridCellPlacementTop;
    [grid cellForView:buttonsRow].xPlacement = NSGridCellPlacementTrailing;

    NSView *container = [NSView new];
    [container addSubview:grid];
    [NSLayoutConstraint activateConstraints:@[
        [grid.leadingAnchor constraintEqualToAnchor:container.leadingAnchor constant:kPadding],
        [grid.trailingAnchor constraintEqualToAnchor:container.trailingAnchor constant:-kPadding],
        [grid.topAnchor constraintEqualToAnchor:container.topAnchor constant:kPadding],
        [grid.bottomAnchor constraintEqualToAnchor:container.bottomAnchor constant:-kPadding],
    ]];

    // the popover takes its size from the initial frame of the view
    NSSize size = grid.fittingSize;
    container.frame = NSMakeRect (0, 0, size.width + kPadding * 2, size.height + kPadding * 2);

    self.view = container;
}

- (void)viewDidLoad {
    [super viewDidLoad];
    [self loadFromConfig];
}

- (void)viewWillAppear {
    [super viewWillAppear];
    NSColorPanel.sharedColorPanel.showsAlpha = YES;
    [self loadFromConfig];
}

#pragma mark - Config sync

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

#pragma mark - Actions

- (void)renderMethodChanged:(id)sender {
    if (sender == self.spikesRadio) {
        self.spikesRadio.state = NSControlStateValueOn;
        self.barsRadio.state = NSControlStateValueOff;
    }
    else {
        self.spikesRadio.state = NSControlStateValueOff;
        self.barsRadio.state = NSControlStateValueOn;
    }
    [self saveToConfig];
}

- (void)soundcloudToggled:(id)sender {
    self.displayRmsCheckbox.enabled = (self.soundcloudCheckbox.state != NSControlStateValueOn);
    [self saveToConfig];
}

- (void)settingChanged:(id)sender {
    [self saveToConfig];
}

- (void)resetButtonAction:(id)sender {
    reset_config ();
    save_config ();
    [self loadFromConfig];
    deadbeef->sendmessage (DB_EV_CONFIGCHANGED, 0, 0, 0);
}

- (void)closeAction:(id)sender {
    [self.popover close];
}

@end
