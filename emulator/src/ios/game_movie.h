#pragma once
#import <Foundation/Foundation.h>

namespace Cara::Movie {
bool Recording();
bool Finishing();
NSString* StartRecording();
void Finish(void (^completion)(NSString*));
void ReadLCDs(int width, int height);
NSData* TopScreenJPEG(unsigned factor);
}
