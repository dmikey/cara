// Mac gameplay capture. Only Cara's back buffer and SDL mix enter the movie.
#define GL_SILENCE_DEPRECATION
#import <AppKit/AppKit.h>
#import <AVFoundation/AVFoundation.h>
#import <OpenGL/gl3.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "recording.h"
#import "ios/state_preview.h"
#import <ImageIO/ImageIO.h>
#include <algorithm>
#include <chrono>
#include <cstring>

#include "../apple_movie.inl"
namespace Cara::Recording {
void Report(NSString* reason) {
    NSAlert* alert = [NSAlert new];
    alert.messageText = @"Could not save recording";
    alert.informativeText = reason;
    [alert runModal];
}

static NSData* ReadFrame(int x,int y,int w,int h, GLenum source) {
    NSMutableData* data = [[NSMutableData alloc] initWithLength:size_t(w)*h*4];
    GLint fbo, buffer, pack, align, length, rows, skip;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
    glGetIntegerv(GL_READ_BUFFER,&buffer);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);
    glGetIntegerv(GL_PACK_ALIGNMENT,&align);
    glGetIntegerv(GL_PACK_ROW_LENGTH,&length);
    glGetIntegerv(GL_PACK_SKIP_ROWS,&rows);
    glGetIntegerv(GL_PACK_SKIP_PIXELS,&skip);
    glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
    glReadBuffer(source);
    glPixelStorei(GL_PACK_ALIGNMENT,4);
    glPixelStorei(GL_PACK_ROW_LENGTH,0);
    glPixelStorei(GL_PACK_SKIP_ROWS,0);
    glPixelStorei(GL_PACK_SKIP_PIXELS,0);
    glReadPixels(x,y,w,h,GL_BGRA,GL_UNSIGNED_BYTE,data.mutableBytes);
    glPixelStorei(GL_PACK_SKIP_PIXELS,skip);
    glPixelStorei(GL_PACK_SKIP_ROWS,rows);
    glPixelStorei(GL_PACK_ROW_LENGTH,length);
    glPixelStorei(GL_PACK_ALIGNMENT,align);
    glReadBuffer(buffer);
    glBindBuffer(GL_PIXEL_PACK_BUFFER,pack);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,fbo);
    return data;
}

// Save only the last displayed frame, never the desktop. No readback occurs
// during normal gameplay. A missing preview does not invalidate a saved game.
void CapturePreview(const std::string& path,int w,int h) {
    if (w<2 || h<2 || size_t(w)*h>32*1024*1024) return;
    @autoreleasepool {
        @try {
            NSURL* state=[NSURL fileURLWithFileSystemRepresentation:path.c_str() isDirectory:NO relativeToURL:nil];
            NSData* data=ReadFrame(0,0,w,h,GL_FRONT);
            if (!data.length) return;
            CGColorSpaceRef rgb=CGColorSpaceCreateDeviceRGB();
            const CGBitmapInfo format=kCGBitmapByteOrder32Little|CGBitmapInfo(kCGImageAlphaNoneSkipFirst);
            CGDataProviderRef provider=CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
            CGImageRef image=CGImageCreate(w,h,8,32,size_t(w)*4,rgb,format,provider,nullptr,false,kCGRenderingIntentDefault);
            CGDataProviderRelease(provider);
            const auto scale=std::min({1.,320./w,240./h});
            const size_t width=std::max(1,int(w*scale)), height=std::max(1,int(h*scale));
            CGContextRef target=CGBitmapContextCreate(nullptr,width,height,8,width*4,rgb,format);
            CGColorSpaceRelease(rgb);
            if (target && image) {
                CGContextTranslateCTM(target,0,height);
                CGContextScaleCTM(target,1,-1);
                CGContextDrawImage(target,CGRectMake(0,0,width,height),image);
                CGImageRef thumb=CGBitmapContextCreateImage(target);
                NSMutableData* jpeg=[NSMutableData data];
                CGImageDestinationRef output=CGImageDestinationCreateWithData((__bridge CFMutableDataRef)jpeg,CFSTR("public.jpeg"),1,nullptr);
                if (output && thumb) {
                    CGImageDestinationAddImage(output,thumb,nullptr);
                    if (CGImageDestinationFinalize(output))
                        CaraWritePreview(state,CaraPreviewURL(state),jpeg);
                }
                if (output) CFRelease(output);
                if (thumb) CGImageRelease(thumb);
            }
            if (target) CGContextRelease(target);
            if (image) CGImageRelease(image);
        } @catch (NSException*) {
            NSLog(@"Cara could not generate a slot preview.");
        }
    }
}

void Present(int w, int h, bool wide) {
    const auto id = session.load();
    if (!id || w<2 || h<2 || dispatch_semaphore_wait(pictures,DISPATCH_TIME_NOW)) return;
    @autoreleasepool {
        const int unit = std::min(w/16,h/9);
        int x=0, y=0;
        if (wide && unit >= 2) {
            x=(w-unit*16)/2;
            y=h-unit*9-(h-unit*9)/2;
            w=unit*16; h=unit*9;
        }
        auto now = Clock::now();
        NSData* data = ReadFrame(x,y,w,h,GL_BACK);
        dispatch_async(queue, ^{
            @autoreleasepool { if (session.load()==id) Picture(data,w,h,now); }
            dispatch_semaphore_signal(pictures);
        });
    }
}

void Stop() {
    if (NSString* message = FinishMovie()) Report(message);
}

void Toggle() {
    if (Active()) { Stop(); return; }
    NSSavePanel* panel = [NSSavePanel savePanel];
    panel.allowedContentTypes = @[UTTypeMPEG4Movie];
    panel.nameFieldStringValue = @"Cara Gameplay.mp4";
    if ([panel runModal]==NSModalResponseOK) Start(panel.URL);
}
}

// Draw before reading back the frame. Scissored spans keep this overlay
// independent of guest shaders, textures and vertex-array bindings.
void Cara::Recording::DrawFPS(int width, int height, bool wide, int fps, int speed, int clock) {
    const int unit = std::min(width/16,height/9);
    const int scale = std::clamp(std::min((wide ? unit*9 : height)/215,width/130),1,9);
    const int x = (wide ? (width-unit*16)/2 : 0)+4*scale;
    const int y = height-(wide ? (height-unit*9)/2 : 0)-4*scale;
    if (width < x+121*scale || y < 11*scale) return;
    GLint fbo, box[4];
    GLboolean mask[4];
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);
    glGetIntegerv(GL_SCISSOR_BOX,box);
    glGetBooleanv(GL_COLOR_WRITEMASK,mask);
    const auto scissor = glIsEnabled(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
    glEnable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    auto span = [&](int left,int top,int w,int h,const GLfloat* color) {
        glScissor(x+left*scale,y-(top+h)*scale,w*scale,h*scale);
        glClearBufferfv(GL_COLOR,0,color);
    };
    constexpr GLfloat bg[]{.044f,.063f,.086f,1}, number[]{.35f,.95f,.74f,1}, label[]{.91f,.94f,.98f,1};
    constexpr unsigned char font[][5] = {
        {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
        {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7},
        {7,4,6,4,4},{7,5,7,4,4},{7,4,7,1,7}, // F P S
        {7,4,6,4,7},{6,5,5,5,6},{7,4,4,4,7}, // E D C
        {5,5,5,5,7},{5,1,2,4,5}};             // U %
    span(0,0,115,11,bg);
    auto glyph = [&](int left, int index, const GLfloat* color) {
        for (int row=0;row<5;++row) {
            unsigned bits = font[index][row];
            for (int col=0;col<3;) {
                if (!(bits & (4>>col))) { ++col; continue; }
                int start=col++;
                while (col<3 && (bits & (4>>col))) ++col;
                span(left+start,3+row,col-start,1,color);
            }
        }
    };
    auto value = [&](int left,int n) {
        if (n>=100) glyph(left,n/100,number);
        if (n>=10) glyph(left+4,n/10%10,number);
        glyph(left+8,n%10,number);
    };
    constexpr GLfloat rule[]{.21f,.26f,.30f,1};
    value(2,fps);
    glyph(16,10,label); glyph(20,11,label); glyph(24,12,label);
    span(30,2,1,7,rule);
    glyph(35,12,label); glyph(39,11,label); glyph(43,13,label);
    glyph(47,13,label); glyph(51,14,label);
    value(57,speed); glyph(70,17,number);
    span(77,2,1,7,rule);
    glyph(82,15,label); glyph(86,11,label); glyph(90,16,label);
    value(96,clock); glyph(109,17,number);
    glColorMask(mask[0],mask[1],mask[2],mask[3]);
    glScissor(box[0],box[1],box[2],box[3]);
    if (!scissor) glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);
}

void Cara::Recording::DrawPointer(Pointer pointer) {
    GLint fbo, box[4];
    GLboolean mask[4];
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);
    glGetIntegerv(GL_SCISSOR_BOX,box);
    glGetBooleanv(GL_COLOR_WRITEMASK,mask);
    const auto scissor=glIsEnabled(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
    glEnable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    constexpr GLfloat outline[]{0,0,0,1}, hover[]{1,1,1,1}, pressed[]{.1f,.95f,.8f,1};
    for (int radius : {3,1}) {
        const auto* color=radius==3 ? outline : pointer.down ? pressed : hover;
        glScissor(pointer.x-radius,pointer.y-10,2*radius+1,21);
        glClearBufferfv(GL_COLOR,0,color);
        glScissor(pointer.x-10,pointer.y-radius,21,2*radius+1);
        glClearBufferfv(GL_COLOR,0,color);
    }
    glColorMask(mask[0],mask[1],mask[2],mask[3]);
    glScissor(box[0],box[1],box[2],box[3]);
    if (!scissor) glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);
}
