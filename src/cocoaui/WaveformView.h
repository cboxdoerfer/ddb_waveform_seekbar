#pragma once

#import <Cocoa/Cocoa.h>
#include "waveform.h"

NS_ASSUME_NONNULL_BEGIN

@protocol WaveformViewDelegate <NSObject>
- (void)waveformViewDidRequestConfigure:(id)sender;
- (void)waveformViewCopyWaveDataTo:(wavedata_t *)dest;
- (BOOL)waveformViewIsStopped;
@end

@interface WaveformView : NSView

@property (nonatomic, weak, nullable) id<WaveformViewDelegate> delegate;

- (void)reloadColorsAndRebuildSurfaces;
- (void)rebuildWaveformSurfaces;
- (void)invalidatePlayhead;

@end

NS_ASSUME_NONNULL_END
