// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>
#include <algorithm>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>
#include "core/frontend/image_interface.h"

namespace Cara::iOS {
inline NSData* TextureBytes(const char* path) {
    const int handle=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
    if (handle<0) return nil;
    struct stat st{};
    NSMutableData* data=nil;
    if (!fstat(handle,&st) && S_ISREG(st.st_mode) && st.st_size>=45 && st.st_size<=80*1024*1024) {
        data=[NSMutableData dataWithLength:st.st_size];
        for (NSUInteger done=0;done<data.length;) {
            const auto count=read(handle,static_cast<u8*>(data.mutableBytes)+done,data.length-done);
            if (count<=0) { data=nil; break; }
            done+=count;
        }
    }
    close(handle);
    return data;
}

// Check the PNG envelope before asking ImageIO to allocate pixel storage.
// ImageIO can otherwise return a partial image for a truncated PNG.
inline bool TexturePNG(NSData* data, u32& width, u32& height) {
    const auto* p=static_cast<const u8*>(data.bytes);
    if (data.length<45 || std::memcmp(p,"\x89PNG\r\n\x1a\n",8) || std::memcmp(p+12,"IHDR",4))
        return false;
    const auto big=[](const u8* b) { return u32(b[0])<<24 | u32(b[1])<<16 | u32(b[2])<<8 | b[3]; };
    width=big(p+16); height=big(p+20);
    if (!width || !height || width>8192 || height>8192 || u64(width)*height>16*1024*1024 ||
        (width&(width-1)) || (height&(height-1)) || big(p+8)!=13) return false;
    bool pixels=false;
    for (NSUInteger at=8; data.length-at>=12;) {
        const auto length=big(p+at);
        const auto* kind=p+at+4;
        if (length>data.length-at-12 || crc32(0,kind,length+4)!=big(kind+4+length)) return false;
        at+=12+length;
        if (!std::memcmp(kind,"IDAT",4)) pixels=true;
        if (!std::memcmp(kind,"IEND",4)) return pixels && !length && at==data.length;
    }
    return false;
}

class TextureImages final : public Frontend::ImageInterface {
public:
    static bool Decode(NSData* data,std::vector<u8>& out,u32& width,u32& height) {
        if (!TexturePNG(data,width,height)) return false;
        std::vector<u8> result(size_t(width)*height*4);
        CGImageSourceRef source=CGImageSourceCreateWithData((__bridge CFDataRef)data,nullptr);
        if (!source) return false;
        CGImageRef image=CGImageSourceGetCount(source)==1 ? CGImageSourceCreateImageAtIndex(source,0,nullptr) : nullptr;
        CFRelease(source);
        if (!image) return false;
        if (CGImageGetWidth(image)!=width || CGImageGetHeight(image)!=height) {
            CGImageRelease(image);
            return false;
        }
        // Preserve original RGB even in nearly transparent texels. A trip
        // through a premultiplied bitmap can lose those colours permanently.
        const auto order=CGImageGetBitmapInfo(image)&kCGBitmapByteOrderMask;
        const size_t stride=CGImageGetBytesPerRow(image);
        if (CGImageGetBitsPerPixel(image)==32 && CGImageGetBitsPerComponent(image)==8 &&
            CGImageGetAlphaInfo(image)==kCGImageAlphaLast && stride>=4*width &&
            (order==kCGBitmapByteOrderDefault || order==kCGBitmapByteOrder32Big)) {
            auto raw=CGDataProviderCopyData(CGImageGetDataProvider(image));
            if (raw && size_t(CFDataGetLength(raw))/height>=stride) {
                const auto* bytes=CFDataGetBytePtr(raw);
                for (size_t row=0;row<height;++row)
                    std::memcpy(result.data()+row*width*4,bytes+row*stride,width*4);
                CFRelease(raw);
                CGImageRelease(image);
                out.swap(result);
                return true;
            }
            if (raw) CFRelease(raw);
        }
        // Straight RGBA, top row first, as expected by the core's single
        // texture flip and R/B swap. Convert Core Graphics premultiplication
        // back to straight alpha after drawing.
        auto space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        auto ctx=CGBitmapContextCreate(result.data(),width,height,8,4*width,space,
            CGBitmapInfo(kCGImageAlphaPremultipliedLast)|kCGBitmapByteOrder32Big);
        CGColorSpaceRelease(space);
        if (!ctx) { CGImageRelease(image); return false; }
        CGContextSetBlendMode(ctx,kCGBlendModeCopy);
        CGContextDrawImage(ctx,CGRectMake(0,0,width,height),image);
        CGContextRelease(ctx);
        CGImageRelease(image);
        for (size_t i=0;i<result.size();i+=4) {
            const unsigned a=result[i+3];
            if (a && a<255)
                for (unsigned c=0;c<3;++c) result[i+c]=std::min(255u,(result[i+c]*255u+a/2)/a);
        }
        out.swap(result);
        return true;
    }
    bool DecodePNG(std::vector<u8>& dst,u32& w,u32& h,const std::string& path) override {
        @autoreleasepool {
            try { return Decode(TextureBytes(path.c_str()),dst,w,h); }
            catch (const std::exception&) { return false; }
        }
    }
    bool EncodePNG(const std::string&,const std::vector<u8>&,u32,u32) override { return false; }
};

inline NSString* InstallTextures(NSURL* source, NSURL* user) {
    NSFileManager* files=NSFileManager.defaultManager;
    NSString* title=source.lastPathComponent.uppercaseString;
    if (title.length!=16 || [title rangeOfCharacterFromSet:
        [NSCharacterSet characterSetWithCharactersInString:@"0123456789ABCDEF"].invertedSet].location!=NSNotFound)
        return @"Select the extracted folder named with the game’s 16-digit title ID.";
    const auto folder=[](NSURL* url) {
        struct stat st{};
        return url.fileSystemRepresentation && !lstat(url.fileSystemRepresentation,&st) && S_ISDIR(st.st_mode);
    };
    if (!folder(source)) return @"Choose a local folder, not a link.";
    NSURL* root=user;
    for (NSString* part in @[@"",@"load",@"textures"]) {
        if (part.length) root=[root URLByAppendingPathComponent:part isDirectory:YES];
        if (![files createDirectoryAtURL:root withIntermediateDirectories:YES attributes:nil error:nil] || !folder(root))
            return @"Cara couldn’t access the texture folder.";
    }
    NSURL* destination=[root URLByAppendingPathComponent:title isDirectory:YES];
    if ([files fileExistsAtPath:destination.path]) return @"This game already has textures. Move its folder out of Cara/cara/load/textures in Files before importing a replacement.";
    NSURL* stage=[root URLByAppendingPathComponent:NSUUID.UUID.UUIDString isDirectory:YES];
    if (![files createDirectoryAtURL:stage withIntermediateDirectories:NO attributes:nil error:nil])
        return @"Cara couldn’t create a temporary folder. Check free storage.";
    @try {
        __block BOOL failed=NO;
        NSDirectoryEnumerator* entries=[files enumeratorAtURL:source includingPropertiesForKeys:nil
            options:NSDirectoryEnumerationSkipsHiddenFiles errorHandler:^BOOL(NSURL*,NSError*) { failed=YES; return NO; }];
        NSRegularExpression* names=[NSRegularExpression regularExpressionWithPattern:
            @"^tex1_[1-9][0-9]{0,8}x[1-9][0-9]{0,8}_([A-Fa-f0-9]{16})_[0-9]{1,9}\\.png$" options:0 error:nil];
        NSMutableSet* keys=[NSMutableSet set];
        NSUInteger count=0;
        u64 pixels=0;
        for (NSURL* file in entries) @autoreleasepool {
            struct stat st{};
            if (++count>20000 || entries.level>64) return @"This pack contains too many files or folders.";
            if (!file.fileSystemRepresentation || lstat(file.fileSystemRepresentation,&st) ||
                (!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode))) return @"This pack contains an unreadable file or link.";
            if (S_ISDIR(st.st_mode)) continue;
            NSString* name=file.lastPathComponent;
            if (![name hasPrefix:@"tex1_"]) continue;
            NSTextCheckingResult* match=[names firstMatchInString:name options:0 range:NSMakeRange(0,name.length)];
            if (!match || match.range.length!=name.length) return @"A texture has an invalid filename.";
            NSString* hash=[name substringWithRange:[match rangeAtIndex:1]].uppercaseString;
            if ([keys containsObject:hash]) return @"Two replacements target the same texture. Keep only one.";
            NSData* bytes=TextureBytes(file.fileSystemRepresentation);
            std::vector<u8> decoded;
            u32 w=0,h=0;
            if (!TextureImages::Decode(bytes,decoded,w,h)) return [@"Invalid or unsupported PNG: " stringByAppendingString:name];
            pixels+=u64(w)*h;
            if (pixels>64*1024*1024) return @"This pack exceeds 256 MB of decoded texture data. Choose a smaller pack.";
            if (![bytes writeToURL:[stage URLByAppendingPathComponent:name] options:NSDataWritingWithoutOverwriting error:nil])
                return @"Couldn’t copy the textures. Check available storage.";
            [keys addObject:hash];
        }
        if (!entries || failed) return @"Some files couldn’t be read. Download the folder in Files and try again.";
        if (!keys.count) return @"This folder has no supported tex1_ PNG textures.";
        if (renamex_np(stage.fileSystemRepresentation,destination.fileSystemRepresentation,RENAME_EXCL))
            return @"Couldn’t install this pack. Check storage and existing texture folders.";
        return nil;
    } @finally {
        [files removeItemAtURL:stage error:nil];
    }
}
} // namespace Cara::iOS
