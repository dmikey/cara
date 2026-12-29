// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <CoreNFC/CoreNFC.h>
#include "figure_identity.h"

typedef void (^CaraFigureCompletion)(const Cara::iOS::FigureIdentity*, NSString*);
@interface CaraFigureReader : NSObject <NFCTagReaderSessionDelegate>
@property(nonatomic,strong) NFCTagReaderSession* reader;
@property(nonatomic,copy) CaraFigureCompletion finish;
@end

@implementation CaraFigureReader
- (void)begin:(CaraFigureCompletion)completion {
    if (self.reader || !NFCTagReaderSession.readingAvailable) {
        completion(nullptr,@"NFC scanning is unavailable on this device.");
        return;
    }
    self.finish=completion;
    self.reader=[[NFCTagReaderSession alloc] initWithPollingOption:NFCPollingISO14443
        delegate:self queue:dispatch_get_main_queue()];
    self.reader.alertMessage=@"Hold the top of your iPhone against the base of one amiibo.";
    [self.reader beginSession];
}
- (void)tagReaderSessionDidBecomeActive:(NFCTagReaderSession*)session {}
- (void)tagReaderSession:(NFCTagReaderSession*)session didInvalidateWithError:(NSError*)error {
    if (session!=self.reader) return;
    self.reader=nil;
    CaraFigureCompletion done=self.finish; self.finish=nil;
    if (done) done(nullptr,error.code==NFCReaderSessionInvalidationErrorUserCanceled?nil:error.localizedDescription);
}
- (void)tagReaderSession:(NFCTagReaderSession*)session didDetectTags:(NSArray<id<NFCTag>>*)tags {
    if (session!=self.reader) return;
    if (tags.count!=1) {
        session.alertMessage=@"Move other tags away and try one figure.";
        [session restartPolling]; return;
    }
    id<NFCMiFareTag> tag=tags.firstObject.asNFCMiFareTag;
    if (!tag || tag.mifareFamily!=NFCMiFareUltralight) {
        [session invalidateSessionWithErrorMessage:@"This tag is not supported."]; return;
    }
    [session connectToTag:tags.firstObject completionHandler:^(NSError* error){
        if (session!=self.reader) return;
        if (error) { [session invalidateSessionWithErrorMessage:@"Hold the figure closer and retry."]; return; }
        const uint8_t version=0x60;
        [tag sendMiFareCommand:[NSData dataWithBytes:&version length:1] completionHandler:^(NSData* data,NSError* failure){
            if (session!=self.reader) return;
            if (failure || !Cara::iOS::FigureIdentity::Supported((const uint8_t*)data.bytes,data.length)) {
                [session invalidateSessionWithErrorMessage:@"Expected an NTAG215 figure."]; return;
            }
            const uint8_t readModel[]={0x30,21};
            [tag sendMiFareCommand:[NSData dataWithBytes:readModel length:2] completionHandler:^(NSData* result,NSError* readError){
                if (session!=self.reader) return;
                Cara::iOS::FigureIdentity identity{};
                NSData* uid=tag.identifier;
                if (readError || !identity.Read((const uint8_t*)uid.bytes,uid.length,(const uint8_t*)result.bytes,result.length)) {
                    [session invalidateSessionWithErrorMessage:@"Could not read the figure ID."]; return;
                }
                CaraFigureCompletion done=self.finish; self.finish=nil;
                session.alertMessage=@"Figure read. Use Remove amiibo in the game menu to lift it.";
                [session invalidateSession];
                if (done) done(&identity,nil);
            }];
        }];
    }];
}
@end
