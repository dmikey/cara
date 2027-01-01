// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <UIKit/UIKit.h>
// Private iOS QA only. UIKit owns the view. The emulation thread submits
// completed scaled dual-screen atlases and retains ownership of its EAGL context.
@interface CaraMotionView : UIView
- (void)startWithScale:(unsigned)scale;
- (NSString*)displayCaption;
- (void)setPlaying:(BOOL)playing;
- (void)invalidate;
- (void)resetHistory;
- (uint64_t)historyEpoch;
- (BOOL)submit:(unsigned)framebuffer epoch:(uint64_t)epoch scale:(unsigned)scale upscale:(unsigned)upscale top:(CGRect)top bottom:(CGRect)bottom;
// Call on the producer after submit returns, never from a failure callback.
- (void)closeProducerIfFailed;
- (void)closeProducer;
- (void)fallback;
@end
