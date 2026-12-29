// SPDX-License-Identifier: GPL-2.0-or-later
#import "ios/texture_pack.h"
#include <cassert>

static NSData* PNG(unsigned width=2) {
    NSMutableData* body=[NSMutableData dataWithBytes:"\x89PNG\r\n\x1a\n" length:8];
    auto word=[&](unsigned n) { auto be=CFSwapInt32HostToBig(n); [body appendBytes:&be length:4]; };
    auto chunk=[&](const char* name, const u8* pixels, unsigned size) {
        word(size);
        [body appendBytes:name length:4];
        [body appendBytes:pixels length:size];
        auto hash=crc32(0,reinterpret_cast<const u8*>(name),4);
        word(size?crc32(hash,pixels,size):hash);
    };
    u8 header[13]={0,0,0,u8(width),0,0,0,2,8,6};
    chunk("IHDR",header,13);
    const u8 scan[]={0,255,0,0,255,23,74,95,3,0,0,0,255,255,255,255,255,255};
    u8 compressed[256]; uLongf n=sizeof(compressed);
    assert(compress(compressed,&n,scan,sizeof(scan))==Z_OK);
    chunk("IDAT",compressed,n); chunk("IEND",nullptr,0);
    return body;
}

int main() {
    @autoreleasepool {
        using namespace Cara::iOS;
        NSURL* root=[NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString]];
        NSURL* src=[root URLByAppendingPathComponent:@"00040000ab123456"];
        NSURL* dst=[root URLByAppendingPathComponent:@"cara"];
        NSURL* png=[src URLByAppendingPathComponent:@"tex1_2x2_0123456789ABCDEF_0.png"];
        NSFileManager* files=NSFileManager.defaultManager;
        assert([files createDirectoryAtURL:src withIntermediateDirectories:YES attributes:nil error:nil]);
        assert(InstallTextures(src,dst));
        assert([PNG(3) writeToURL:png atomically:YES] && InstallTextures(src,dst));
        assert([PNG() writeToURL:png atomically:YES]);
        TextureImages images;
        std::vector<u8> bytes;
        u32 width=0,height=0;
        assert(images.DecodePNG(bytes,width,height,png.fileSystemRepresentation));
        assert(width==2 && height==2 && bytes.size()==16);
        const std::vector<u8> expected{255,0,0,255,23,74,95,3,0,0,255,255,255,255,255,255};
        assert(bytes==expected);
        NSURL* link=[src URLByAppendingPathComponent:@"link"];
        assert([files createSymbolicLinkAtURL:link withDestinationURL:png error:nil]);
        assert(InstallTextures(src,dst));
        assert([files removeItemAtURL:link error:nil]);
        NSURL* duplicate=[src URLByAppendingPathComponent:@"tex1_4x4_0123456789abcdef_0.png"];
        assert([PNG() writeToURL:duplicate atomically:YES] && InstallTextures(src,dst));
        assert([files removeItemAtURL:duplicate error:nil]);
        assert(!InstallTextures(src,dst));
        NSURL* installed=[[dst URLByAppendingPathComponent:@"load/textures/00040000AB123456"] URLByAppendingPathComponent:png.lastPathComponent];
        assert([[NSData dataWithContentsOfURL:installed] isEqual:PNG()]);
        assert(InstallTextures(src,dst));
        assert([files removeItemAtURL:root error:nil]);
    }
}
