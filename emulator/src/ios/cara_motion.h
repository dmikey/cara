// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <UIKit/UIKit.h>
// Private iOS QA only. UIKit owns the view. The emulation thread submits
// completed 400x480 atlases and retains ownership of its EAGL context.
@interface CaraMotionView : UIView
- (void)start;
- (NSString*)displayCaption;
- (void)setPlaying:(BOOL)playing;
- (void)invalidate;
- (void)resetHistory;
- (BOOL)submit:(unsigned)framebuffer top:(CGRect)top bottom:(CGRect)bottom;
- (void)closeProducer;
- (void)fallback;
@end
