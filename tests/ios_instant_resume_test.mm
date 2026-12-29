// SPDX-License-Identifier: GPL-2.0-or-later
#import "ios/instant_resume_url.h"
#import "ios/game_resolution.h"
#include "ios/instant_resume.h"
#import "ios/state_preview.h"
#include <cassert>
#include <fstream>
namespace fs=std::filesystem;
using namespace std::chrono_literals;

int main() {
    @autoreleasepool {
        NSString* suite=NSUUID.UUID.UUIDString;
        NSUserDefaults* defaults=[[NSUserDefaults alloc] initWithSuiteName:suite];
        assert(CaraResolution(nil,defaults)==1);
        [defaults setBool:YES forKey:@"glesSupersampling"];
        assert(CaraResolution(nil,defaults)==2);
        [defaults setInteger:4 forKey:@"internalResolution"];
        assert(CaraResolution(nil,defaults)==4);
        assert(CaraResolution(@{@"glesSupersampling":@NO},defaults)==1);
        for (unsigned i=1;i<=4;++i) assert(CaraResolution(@{@"internalResolution":@(i)},defaults)==i);
        assert(CaraResolution(@{@"internalResolution":@"3"},defaults)==3);
        assert(CaraResolution(@{@"internalResolution":@"3x"},defaults)==1);
        assert(CaraResolution(@{@"internalResolution":@9},defaults)==1);
        [defaults removePersistentDomainForName:suite];
        NSURL* root=[NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:suite]];
        NSURL* suspend=[root URLByAppendingPathComponent:@"Suspended/game.carastate"];
        NSURL* dir=CaraInstantResumeURL(suspend,@"0004000012345678",true,0);
        assert(![dir isEqual:CaraInstantResumeURL(suspend,@"0004000012345678",false,0)]);
        assert(![dir isEqual:CaraInstantResumeURL(suspend,@"0004000012345678",true,1)]);
        using Session=Cara::iOS::InstantResume;
        Session session;
        session.Open(dir.fileSystemRepresentation);
        Session::Time now{};
        session.Start(now);
        assert(!session.Due(now+59s,true,false));
        assert(session.Due(now+60s,true,false));
        assert(!session.Due(now+360s,true,true));
        assert(!session.Due(now+660s,false,false));
        assert(session.Due(now+960s,true,false));
        session.SaveNow([](auto file) { std::ofstream(file)<<"previous"; });
        fs::path original=suspend.fileSystemRepresentation;
        fs::create_directories(original.parent_path());
        std::ofstream(original)<<"suspended";
        session.Suspended(original);
        const fs::path folder=dir.fileSystemRepresentation;
        assert(fs::equivalent(original,folder/"latest"));
        assert(!session.Restore(false,[](auto){assert(false);},[](auto&){assert(false);}));
        int attempts=0;
        assert(session.Restore(true,[&](auto file) {
            std::string value;
            std::ifstream(file)>>value;
            if (++attempts==1) throw std::runtime_error("unusable");
            assert(value=="previous");
        },[](auto&){}));
        assert(attempts==2 && fs::exists(original));
        session.Confirm(); // Deliberately stopping during the first ten seconds.
        assert(fs::exists(folder/"latest") && !fs::exists(folder/"previous.restoring"));
        session.Disable();
        NSURL* slot=[root URLByAppendingPathComponent:@"old.01.carastate"];
        NSURL* preview=[root URLByAppendingPathComponent:@"cache/old.01.carastate"];
        NSData* jpeg=[@"thumbnail bytes" dataUsingEncoding:NSUTF8StringEncoding];
        NSMutableData* state=[NSMutableData dataWithLength:257];
        assert([state writeToURL:slot atomically:YES]);
        assert(!CaraReadPreview(slot,preview));
        assert(CaraWritePreview(slot,preview,jpeg));
        assert([CaraReadPreview(slot,preview) isEqual:jpeg]);
        assert(!CaraWritePreview(slot,preview,nil));
        assert([CaraReadPreview(slot,preview) isEqual:jpeg]);
        static_cast<unsigned char*>(state.mutableBytes)[112]=1; // Simulate changed state digest.
        assert([state writeToURL:slot atomically:YES]);
        assert(!CaraReadPreview(slot,preview));
        assert([jpeg writeToURL:slot atomically:YES]);
        assert(!CaraWritePreview(slot,preview,jpeg));
        fs::remove_all(root.fileSystemRepresentation);
    }
}
