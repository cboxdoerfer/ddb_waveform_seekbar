#pragma once

#import <Cocoa/Cocoa.h>
#import <deadbeef/cocoaui_api.h>

NS_ASSUME_NONNULL_BEGIN

@interface WaveformWidget : NSObject <DdbCocoaWidgetProtocol>

- (instancetype)initWithHost:(id<DdbCocoaWidgetHostProtocol>)host NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;

+ (int)instanceCount;

@end

NS_ASSUME_NONNULL_END
