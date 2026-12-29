#pragma once
#import <Foundation/Foundation.h>

namespace Cara::Movie {
bool Recording();
bool Finishing();
NSString* StartRecording();
NSURL* LatestMovie();
void Finish(void (^completion)(NSString*, NSURL*));
void UpdatePerformance(double gameFPS, double speed, int clock);
void DrainReadback();
void ReadLCDs(int width, int height);
NSData* ReportJPEG(unsigned factor);
NSData* TopScreenJPEG(unsigned factor);
}
