// SPDX-License-Identifier: GPL-2.0-or-later
#import "cara_motion.h"
#import <CoreVideo/CoreVideo.h>
#import <OpenGLES/ES3/gl.h>
#import <OpenGLES/ES3/glext.h>
#import <OpenGLES/EAGL.h>
#import <QuartzCore/CAMetalLayer.h>
#include "cara_motion_clock.h"
#include "cara_motion_pool.h"
#include "cara_motion_compute.h"
#include "cara/display_scaling.h"
#include "cara/lcd_options.h"
#include <array>
#include <atomic>
#include <deque>
#include <memory>
#include <mutex>
#include <cmath>

namespace {
struct Surface {
    CVPixelBufferRef pixels = nullptr;
    CVOpenGLESTextureRef gl = nullptr;
    CVMetalTextureRef metal = nullptr;
    GLuint fbo = 0;
    GLsync fence = nullptr;
    CGRect rects[2]{};
    unsigned upscale = 1;
    bool stereo = false;
    double time = 0;
    uint64_t epoch = 0;
    ~Surface() {
        if (metal) CFRelease(metal);
        if (gl) CFRelease(gl);
        if (pixels) CFRelease(pixels);
    }
    id<MTLTexture> texture() const {return CVMetalTextureGetTexture(metal);}
    bool init(CVOpenGLESTextureCacheRef gc, CVMetalTextureCacheRef mc, unsigned scale) {
        const unsigned width=400*scale, height=480*scale;
        NSDictionary* attrs=@{(id)kCVPixelBufferIOSurfacePropertiesKey:@{},
            (id)kCVPixelBufferMetalCompatibilityKey:@YES,
            (id)kCVPixelBufferOpenGLESCompatibilityKey:@YES};
        if (CVPixelBufferCreate(nullptr,width,height,kCVPixelFormatType_32BGRA,
            (__bridge CFDictionaryRef)attrs,&pixels)) return false;
        if (CVMetalTextureCacheCreateTextureFromImage(nullptr,mc,pixels,nullptr,
            MTLPixelFormatBGRA8Unorm,width,height,0,&metal) || !texture()) return false;
        if (CVOpenGLESTextureCacheCreateTextureFromImage(nullptr,gc,pixels,nullptr,
            GL_TEXTURE_2D,GL_RGBA,width,height,GL_BGRA,GL_UNSIGNED_BYTE,0,&gl)) return false;
        glGenFramebuffers(1,&fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,
                               CVOpenGLESTextureGetName(gl),0);
        return fbo && glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    }
};
using Frame=std::shared_ptr<Surface>;
}
@implementation CaraMotionView {
    unsigned _renderScale;
    CADisplayLink* _link;
    CAMetalLayer* _surface;
    id<MTLCommandQueue> _queue;
    id<MTLRenderPipelineState> _pipeline;
    Cara::Motion::Compute _compute;
    dispatch_queue_t _encode;
    EAGLContext* _reader;
    CVOpenGLESTextureCacheRef _gc;
    CVMetalTextureCacheRef _mc;
    std::array<Frame,6> _pool;
    std::deque<Frame> _waiting;
    std::mutex _lock, _displayLock;
    double _lastDisplay, _sampleTime;
    uint64_t _sampleFrames, _sampleMidpoints, _displayedMidpoints;
    uint64_t _displayEpoch, _fastIntervals, _slowIntervals;
    std::atomic<bool> _ready, _failed, _playing, _busy, _closed;
    std::atomic<uint64_t> _epoch, _originals, _generated, _submitted, _shown;
    Cara::Motion::Clock _clock;
    Frame _current;
    double _lastReal;
}
+ (Class)layerClass { return CAMetalLayer.class; }
- (NSString*)displayCaption {
    if (_failed) return @"FPS · GLES";
    std::lock_guard guard(_displayLock);
    const double dt=_lastDisplay-_sampleTime;
    const uint64_t count=_shown.load();
    NSString* text=@"FPS · Wait";
    if (_displayEpoch==_epoch && _sampleTime>0 && dt>0 && CACurrentMediaTime()-_lastDisplay<.5) {
        text=_displayedMidpoints>_sampleMidpoints ?
            [NSString stringWithFormat:@"Motion %.0f Hz",(count-_sampleFrames)/dt] : @"FPS · Native";
    }
    _sampleTime=_lastDisplay;
    _sampleFrames=count;
    _sampleMidpoints=_displayedMidpoints;
    return text;
}
- (void)startWithScale:(unsigned)scale {
    if (scale<1 || scale>4) { [self fallback]; return; }
    _renderScale=scale;
    self.hidden=YES;
    self.userInteractionEnabled=NO;
    _surface=(CAMetalLayer*)self.layer;
    _surface.device=MTLCreateSystemDefaultDevice();
    _surface.pixelFormat=MTLPixelFormatBGRA8Unorm;
    _surface.framebufferOnly=YES;
    _surface.opaque=YES;
    _surface.allowsNextDrawableTimeout=YES;
    _queue=[_surface.device newCommandQueue];
    _encode=dispatch_queue_create("org.cara.motion.encode",DISPATCH_QUEUE_SERIAL);
    if (!_queue) { [self fallback]; return; }
    _link=[CADisplayLink displayLinkWithTarget:self selector:@selector(tick:)];
    if (@available(iOS 15.0,*)) _link.preferredFrameRateRange=CAFrameRateRangeMake(60,120,120);
    _link.paused=YES;
    [_link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    dispatch_async(_encode, ^{ @autoreleasepool {
        NSError* err=nil;
        NSString* path=[NSBundle.mainBundle pathForResource:@"cara_motion" ofType:@"txt"];
        NSString* code=path?[NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:&err]:nil;
        auto lib=code?[self->_surface.device newLibraryWithSource:code options:nil error:&err]:nil;
        if (!lib || !self->_compute.init(self->_surface.device,lib,&err,scale)) {
            NSLog(@"Cara Motion unavailable: %@",err); [self fallback]; return;
        }
        auto d=[MTLRenderPipelineDescriptor new];
        d.vertexFunction=[lib newFunctionWithName:@"triangle"];
        d.fragmentFunction=[lib newFunctionWithName:@"lcd"];
        d.colorAttachments[0].pixelFormat=self->_surface.pixelFormat;
        self->_pipeline=[self->_surface.device newRenderPipelineStateWithDescriptor:d error:&err];
        if (!self->_pipeline) { [self fallback]; return; }
        std::lock_guard guard(self->_lock);
        if (!self->_closed && !self->_failed) self->_ready=true;
    }});
}
- (void)layoutSubviews {
    [super layoutSubviews];
    CGFloat scale=self.window.screen.scale ?: self.contentScaleFactor;
    CGSize size=CGSizeMake(round(self.bounds.size.width*scale),round(self.bounds.size.height*scale));
    if (_surface && !CGSizeEqualToSize(size,_surface.drawableSize) && size.width>0 && size.height>0) {
        _surface.drawableSize=size;
        [self resetHistory];
    }
}
- (uint64_t)historyEpoch { return _epoch.load(); }
- (void)resetHistory { ++_epoch; }
- (void)setPlaying:(BOOL)playing {
    if (_playing.exchange(playing)==bool(playing)) return;
    [self resetHistory];
    _clock={}; _current.reset(); _lastReal=0;
    { std::lock_guard guard(_displayLock); _sampleTime=0; }
    _link.paused=!playing||_failed;
}
- (void)invalidate {
    [self setPlaying:NO];
    [_link invalidate]; _link=nil;
    [self removeFromSuperview];
}
- (void)fallback {
    if (_failed.exchange(true)) return;
    [self resetHistory];
    dispatch_async(dispatch_get_main_queue(), ^{
        self.hidden=YES; self->_link.paused=YES;
        self->_current.reset(); self->_clock={}; self->_lastReal=0;
        NSLog(@"Cara Motion fallback to GLES");
    });
}
// The worker returns false while warming or after failure. The caller then
// presents the original with its ordinary GLES path. No CPU pixel copy.
- (BOOL)submit:(unsigned)framebuffer epoch:(uint64_t)epoch scale:(unsigned)scale upscale:(unsigned)upscale top:(CGRect)top bottom:(CGRect)bottom {
    if (scale!=_renderScale) { [self fallback]; return NO; }
    const unsigned width=400*scale, height=480*scale;
    if (_failed || !_ready || !_playing) return NO;
    std::lock_guard guard(_lock);
    if (_closed || epoch!=_epoch || !_playing || _failed) return NO;
    // All stale writes and later reuses use the same producer GL context.
    // Only unconsumed surfaces are queued. In-flight GPU leases stay intact.
    while (!_waiting.empty() && _waiting.front()->epoch!=epoch) {
        auto& stale=_waiting.front();
        if (stale->fence) glDeleteSync(stale->fence);
        stale->fence=nullptr;
        _waiting.pop_front();
    }
    GLint read=0,draw=0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
    if (!_gc) {
        EAGLContext* producer=EAGLContext.currentContext;
        _reader=[[EAGLContext alloc] initWithAPI:producer.API sharegroup:producer.sharegroup];
        if (!_reader || CVOpenGLESTextureCacheCreate(nullptr,nullptr,producer,nullptr,&_gc) ||
            CVMetalTextureCacheCreate(nullptr,nullptr,_queue.device,nullptr,&_mc)) {
            [self fallback]; return NO;
        }
        GLint texture=0,active=0;
        glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
        for (auto& slot:_pool) {
            slot=std::make_shared<Surface>();
            if (!slot->init(_gc,_mc,scale)) { [self fallback]; break; }
        }
        glActiveTexture(active); glBindTexture(GL_TEXTURE_2D,texture);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw); glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
        if (_failed) return NO;
    }
    Frame next;
    for (const auto& slot:_pool) if(slot.use_count()==1) {next=slot; break;}
    if(!next) { [self fallback]; return NO; }
    GLboolean scissor=glIsEnabled(GL_SCISSOR_TEST);
    if(scissor)glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,framebuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,next->fbo);
    glBlitFramebuffer(0,0,width,height,0,0,width,height,GL_COLOR_BUFFER_BIT,GL_NEAREST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,draw); glBindFramebuffer(GL_READ_FRAMEBUFFER,read);
    if(scissor)glEnable(GL_SCISSOR_TEST);
    next->fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
    glFlush();
    if(!next->fence || glGetError()!=GL_NO_ERROR) { [self fallback]; return NO; }
    if (epoch!=_epoch || !_playing || _failed) {
        glDeleteSync(next->fence);
        next->fence=nullptr;
        return NO;
    }
    next->stereo=Cara::stereo_atlas;
    next->upscale=upscale; next->rects[0]=top; next->rects[1]=bottom;
    next->time=CACurrentMediaTime(); next->epoch=epoch;
    _waiting.push_back(next);
    ++_submitted;
    return YES;
}
- (void)closeProducerIfFailed {
    // Warming up, pausing and changing layouts can also decline a frame.
    if (_failed && !_closed) [self closeProducer];
}
- (void)closeProducer {
    std::lock_guard guard(_lock);
    if (_closed.exchange(true)) return;
    _ready=false;
    [self resetHistory];
    // Never wait for a drawable or a command buffer here. The serial
    // queue owns pipeline creation and encoding, even during failed setup.
    if (_encode) dispatch_async(_encode, ^{
        self->_compute={};
        self->_pipeline=nil;
    });
    Cara::Motion::ReleaseProducerFrames(_pool, _waiting, [](Surface& slot) {
        if (slot.fence) { glDeleteSync(slot.fence); slot.fence=nullptr; }
        if (slot.fbo) { glDeleteFramebuffers(1,&slot.fbo); slot.fbo=0; }
        if (slot.gl) { CFRelease(slot.gl); slot.gl=nullptr; }
    });
    _reader=nil;
    if (!_gc && !_mc) return;
    if(_gc) { CFRelease(_gc); _gc=nullptr; }
    if(_mc) { CFRelease(_mc); _mc=nullptr; }
    std::lock_guard displayGuard(_displayLock);
    NSLog(@"Cara Motion display intervals 7-10ms=%llu other=%llu",
        (unsigned long long)_fastIntervals,(unsigned long long)_slowIntervals);
    NSLog(@"Cara Motion submitted=%llu original=%llu midpoint=%llu displayed=%llu",
        (unsigned long long)_submitted.load(),(unsigned long long)_originals.load(),
        (unsigned long long)_generated.load(),(unsigned long long)_shown.load());
}
// Main thread. Poll the producer fence in its sharegroup. Never wait for it
// or a Metal drawable on the UIKit thread. A queued real image takes priority.
- (void)tick:(CADisplayLink*)sender {
    if (_failed || _closed || !_ready || !_playing || _busy) return;
    if (NSProcessInfo.processInfo.lowPowerModeEnabled ||
        NSProcessInfo.processInfo.thermalState>=NSProcessInfoThermalStateSerious ||
        self.window.screen.maximumFramesPerSecond<120) { [self fallback]; return; }
    _clock.tick(sender.targetTimestamp);
    const uint64_t epoch=_epoch.load();
    if (_current && _current->epoch!=epoch) { _current.reset(); _clock={}; }
    Frame prior=_current;
    bool generate=false;
    if (!_clock.realDue) {
        std::unique_lock guard(_lock,std::try_to_lock);
        if (!guard || _waiting.empty()) return;
        auto next=_waiting.front();
        EAGLContext* saved=EAGLContext.currentContext;
        if (![EAGLContext setCurrentContext:_reader]) { [self fallback]; return; }
        GLenum status=glClientWaitSync(next->fence,0,0);
        if(status==GL_ALREADY_SIGNALED || status==GL_CONDITION_SATISFIED) {
            glDeleteSync(next->fence);next->fence=nullptr;
        }
        BOOL restored=[EAGLContext setCurrentContext:saved];
        if(!restored || status==GL_WAIT_FAILED) { [self fallback]; return; }
        if(next->fence) return;
        _waiting.pop_front();
        if(next->epoch!=epoch) return;
        generate=_clock.interpolate(next->time-_lastReal,prior && prior->stereo==next->stereo &&
            prior->upscale==next->upscale &&
            CGRectEqualToRect(prior->rects[0],next->rects[0]) &&
            CGRectEqualToRect(prior->rects[1],next->rects[1]),!_waiting.empty());
        _current=next;
        _lastReal=next->time;
    } else _clock.presentedReal();
    Frame current=_current;
    if(!current)return;
    _busy=true;
    dispatch_async(_encode, ^{ @autoreleasepool {
        if (self->_failed || !self->_playing || epoch!=self->_epoch) {self->_busy=false;return;}
        auto drawable=[self->_surface nextDrawable];
        auto cb=[self->_queue commandBuffer];
        if (!drawable || !cb) {self->_busy=false;[self fallback];return;}
        if (generate && !self->_compute.encode(cb,prior->texture(),current->texture(),current->stereo)) {
            self->_busy=false; [self fallback]; return;
        }
        auto pass=[MTLRenderPassDescriptor renderPassDescriptor];
        auto attachment=pass.colorAttachments[0];
        attachment.texture=drawable.texture;
        attachment.loadAction=MTLLoadActionClear;
        attachment.storeAction=MTLStoreActionStore;
        attachment.clearColor=MTLClearColorMake(0,0,0,1);
        auto encoder=[cb renderCommandEncoderWithDescriptor:pass];
        if(!encoder) { self->_busy=false; [self fallback]; return; }
        [encoder setRenderPipelineState:self->_pipeline];
        double w=drawable.texture.width,h=drawable.texture.height;
        bool drewMidpoint=false;
        // Round in GLES bottom-left coordinates before converting to Metal.
        MTLViewport panels[2]{};
        bool needsStaging=false;
        for (unsigned i=0;i<2;++i) {
            const CGRect r=current->rects[i];
            const double x=round(CGRectGetMinX(r)*w), right=round(CGRectGetMaxX(r)*w);
            const double top=round((1-CGRectGetMinY(r))*h);
            const double bottom=round((1-CGRectGetMaxY(r))*h);
            panels[i]={x,h-top,right-x,top-bottom,0,1};
            const auto& src=Cara::LCDPresentationRects[i];
            needsStaging |= !Cara::FinalScaleIsIntegral(src.width*self->_renderScale,
                src.height*self->_renderScale, int(right-x), int(top-bottom));
        }
        for(int i=0;i<2;i++) {
            const double width=panels[i].width, height=panels[i].height;
            if(width<=0 || height<=0)continue;
            const bool mid=generate && i==0;
            drewMidpoint |= mid;
            Cara::Motion::drawPanel(encoder,current->texture(),mid?self->_compute.middle:nil,
                                    i,panels[i],current->upscale,needsStaging,current->stereo);
        }
        [encoder endEncoding];
        if (epoch!=self->_epoch || !self->_playing || self->_failed || self->_closed) {self->_busy=false;return;}
        [drawable addPresentedHandler:^(id<MTLDrawable> item) {
            const double now=item.presentedTime;
            if (now<=0) return;
            std::lock_guard displayGuard(self->_displayLock);
            if (self->_epoch!=epoch) return;
            if (self->_displayEpoch!=epoch) self->_sampleTime=0;
            if (self->_displayEpoch==epoch && self->_lastDisplay>0) {
                const double dt=now-self->_lastDisplay;
                if (dt<=0) return;
                if (dt>=.007 && dt<=.010) ++self->_fastIntervals;
                else ++self->_slowIntervals;
            }
            ++self->_shown;
            if (drewMidpoint) ++self->_displayedMidpoints;
            self->_displayEpoch=epoch;
            self->_lastDisplay=now;
        }];
        [cb presentDrawable:drawable];
        [cb addCompletedHandler:^(id<MTLCommandBuffer> done) {
            // Keep both IOSurfaces leased through the final GPU read.
            (void)prior; (void)current;
            if(done.status!=MTLCommandBufferStatusCompleted) [self fallback];
            else {
                if(generate)++self->_generated;else ++self->_originals;
                dispatch_async(dispatch_get_main_queue(), ^{
                    if(!self->_failed && self->_playing && self->_epoch==epoch)self.hidden=NO;
                });
            }
            self->_busy=false;
        }];
        [cb commit];
    }});
}
@end
