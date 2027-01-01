// SPDX-License-Identifier: GPL-2.0-or-later
#import <UIKit/UIKit.h>
#ifdef CARA_IOS_GLES
#import <OpenGLES/EAGL.h>
// A dedicated shared context keeps optional shader priming off the emulation
// thread. Its objects never touch a live guest framebuffer.
extern "C" void* CaraCreateSharedGLESContext() {
    EAGLContext* current = [EAGLContext currentContext];
    if (!current || current.API != kEAGLRenderingAPIOpenGLES3) return nullptr;
    EAGLContext* shared = [[EAGLContext alloc] initWithAPI:current.API sharegroup:current.sharegroup];
    return shared ? (__bridge_retained void*)shared : nullptr;
}
extern "C" void CaraReleaseSharedGLESContext(void* context) {
    if (context) CFRelease(context);
}
extern "C" bool CaraWithSharedGLESContext(void* context, void* owner, void (*work)(void*)) {
    @autoreleasepool {
        EAGLContext* shared = (__bridge EAGLContext*)context;
        if (!shared || ![EAGLContext setCurrentContext:shared]) return false;
        @try { work(owner); }
        @finally { [EAGLContext setCurrentContext:nil]; }
        return true;
    }
}
#endif
#import "ios/game_report.h"
#include "ios/report_metrics.h"
#include "core/hle/service/cfg/cfg.h"
#import <QuartzCore/QuartzCore.h>
#import <CoreMotion/CoreMotion.h>
#include "core/frontend/apple/cia_open.h"
#include "core/frontend/apple/game_open_error.h"
#include "ios/game_file_check.h"
#include "cara/apple_shader_storage.h"
#include "core/hle/service/ptm/step_history.h"
#include "core/hle/service/nfc/nfc.h"
#include "core/hle/service/sm/sm.h"
#import "figure_reader.h"
#import "figure_card.h"
#include "core/hle/service/cecd/streetpass.h"
#include "cara/guest_gpu_trace.h"
#ifdef CARA_INTERNAL_HOST_PC_SAMPLER
#include "cara/host_pc_sampler.h"
#endif
#include <mach/mach.h>
#include <pthread/qos.h>
#include <sys/qos.h>
#include <sys/resource.h>
#include <time.h>
#import "ios/skin_controls.h"
#import "ios/screen_layout.h"
#import "core/frontend/apple/nearby_streetpass.h"
#import "ios/action_layout.h"
#import "ios/input_hub.h"
#import "ios/feature_controllers.h"
#include "audio_core/ios_sink.h"
#ifdef CARA_PGO_GENERATE
extern "C" void __llvm_profile_set_filename(const char*);
extern "C" int __llvm_profile_write_file(void);
#endif
#include "audio_core/dsp_interface.h"
#include "cara/p3d_completion.h"
#import "ios/save_sync.h"
#import "ios/shell_controllers.h"
#import "ios/network_controller.h"
#include "cara/display_scaling.h"
#include "ios/device_sensors.h"
#include "ios/session_overlay.h"
#include "network/relay_client.h"
#import "ios/state_catalog.h"
#import "ios/state_history.h"
#import "ios/software_keyboard.h"
#import "ios/instant_resume_url.h"
#include "ios/instant_resume.h"
#include "ios/rewind_history.h"
#include "common/archives.h"
#import "ios/game_resolution.h"
#import "ios/state_preview.h"
#include "ios/texture_pack.h"
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#ifdef CARA_IOS_GLES
#import <OpenGLES/EAGL.h>
#include "game_movie.h"
#ifdef CARA_PRIVATE_MOTION
#import "cara_motion.h"
#endif
#import <QuartzCore/CAEAGLLayer.h>
#include <dlfcn.h>
#include <glad/glad.h>
#include "ios/report_gl.h"
#include "video_core/renderer_opengl/gl_state.h"
#include "video_core/renderer_opengl/gl_rasterizer.h"
#include "video_core/renderer_opengl/gl_index_payload_reuse.h"
#include "cara/pica_repeat_instances.h"
#include "ios/gpu_vertex_self_test.h"
#include "ios/gpu_state_self_test.h"
#include "ios/gpu_depth_self_test.h"
#endif
#include <atomic>
#include <array>
#include "common/save_events.h"
#include "ios/button_state.h"
#include "cara/adaptive_clock.h"
#include "cara/frame_pacer.h"
#include "cara/presentation_guard.h"
#include "cara/play_profile.h"
#include "common/apple_metal_policy.h"
#include "ios/session_presentation.h"
#ifdef CARA_PRIVATE_IOS_METAL_LCD
#include "ios/metal_lcd_view.h"
#include "video_core/renderer_metal/pica_metal_frame_cost.hh"
#include "video_core/renderer_metal/pica_metal_native_renderer.h"
#include "video_core/renderer_metal/pica_metal_pipelines.h"
#include "video_core/renderer_metal/pica_metal_resources.h"
#include "video_core/renderer_metal/pica_metal_submission_queue.h"
#endif
#include <algorithm>
#include <mutex>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "common/scm_rev.h"
#include <functional>
#include <fstream>
#include <iomanip>
#include <thread>
#include <sstream>
#include <stdexcept>
#include <string>
#include "common/detached_tasks.h"
#include "common/file_util.h"
#include "common/sevenzip_rom.h"
#include "common/frame_timing.h"
#include "common/cpu_category_timing.h"
#include "common/logging/backend.h"
#include "common/logging/filter.h"
#include "core/core.h"
#ifdef CARA_PRIVATE_DLP
#include "core/frontend/apple/download_play.h"
#endif
#include "core/loader/loader.h"
#include "core/arm/fastinterp/fastinterp.h"
#include "core/savestate.h"
#include "core/arm/arm_interface.h"
#include "core/frontend/applets/default_applets.h"
#include "core/frontend/emu_window.h"
#include "core/frontend/input.h"
#include "core/settings.h"
#include "cara/lcd_options.h"
#include "ios/game_tuning.h"
#include <sys/utsname.h>
#include <sys/sysctl.h>
#include "core/hle/kernel/kernel.h"
#include "core/hle/kernel/process.h"
#include "core/memory.h"
#include "video_core/rasterizer_interface.h"
#include "video_core/video_core.h"

static std::atomic<u64> displayLinkSequence{0};

#ifdef CARA_IOS_GLES
static NSInteger CaraGLESAnisotropyLimit() {
    static std::atomic<NSInteger> cached{0};
    const NSInteger known=cached.load(std::memory_order_relaxed);
    if (known) return known;
    const NSInteger result=[]() -> NSInteger {
        EAGLContext* previous=EAGLContext.currentContext;
        EAGLContext* probe=[[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIOpenGLES3];
        if (!probe || ![EAGLContext setCurrentContext:probe]) {
            if (![EAGLContext setCurrentContext:previous])
                [EAGLContext setCurrentContext:nil];
            return 0;
        }
        void* library=dlopen("/System/Library/Frameworks/OpenGLES.framework/OpenGLES",RTLD_LAZY|RTLD_LOCAL);
        using GetInteger=void (*)(GLenum,GLint*);
        using GetStringIndex=const GLubyte* (*)(GLenum,GLuint);
        using GetFloat=void (*)(GLenum,GLfloat*);
        auto get_integer=library?reinterpret_cast<GetInteger>(dlsym(library,"glGetIntegerv")):nullptr;
        auto get_string_index=library?reinterpret_cast<GetStringIndex>(dlsym(library,"glGetStringi")):nullptr;
        auto get_float=library?reinterpret_cast<GetFloat>(dlsym(library,"glGetFloatv")):nullptr;
        NSInteger limit=1;
        if (get_integer && get_string_index && get_float) {
            GLint count=0;
            get_integer(GL_NUM_EXTENSIONS,&count);
            for (GLint i=0;i<count;++i) {
                const char* name=reinterpret_cast<const char*>(get_string_index(GL_EXTENSIONS,i));
                if (name && std::strcmp(name,"GL_EXT_texture_filter_anisotropic")==0) {
                    GLfloat supported=1.0f;
                    get_float(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT,&supported);
                    if (std::isfinite(supported))
                        limit=NSInteger(std::clamp<float>(supported,1.0f,8.0f));
                    break;
                }
            }
        }
        if (library) dlclose(library);
        if (![EAGLContext setCurrentContext:previous]) {
            NSLog(@"Cara could not restore the GLES context after checking texture filtering");
            [EAGLContext setCurrentContext:nil];
            return 0;
        }
        return get_integer && get_string_index && get_float ? limit : 0;
    }();
    if (result) cached.store(result,std::memory_order_relaxed);
    return result?result:1;
}
static NSInteger CaraGLESAnisotropyPreset(NSInteger requested,NSInteger limit) {
    NSInteger selected=1;
    for (NSInteger factor : {2,4,8})
        if (factor<=requested && factor<=limit) selected=factor;
    return selected;
}

// Use the same choices for the library defaults and per-game overrides.
static void CaraDisplayPickers(NSMutableArray* rows, unsigned resolution,
                               id (^read)(NSString*), void (^write)(NSString*, NSNumber*)) {
    // The menu owns its action after this function returns. Capture the
    // save block by value, never through a stack-local C++ lambda.
    void (^picker)(NSString*, NSString*, NSString*, NSInteger, NSArray<NSNumber*>*,
                   NSArray<NSString*>*) =
        ^(NSString* key, NSString* title, NSString* symbol, NSInteger current,
          NSArray<NSNumber*>* values, NSArray<NSString*>* labels) {
            [rows addObject:@{@"title":title, @"symbol":symbol, @"options":labels,
                @"choice":@([values indexOfObject:@(current)]),
                @"choose":^(NSUInteger index) {
                    if (index < values.count) write(key, values[index]);
                }}];
        };
    picker(@"internalResolution", @"3D resolution", @"square.resize", resolution,
           @[@1,@2,@3,@4], @[@"1× Native",@"2×",@"3×",@"4×"]);
    picker(@"gameTextureFilter", @"Texture filtering", @"square.on.square",
           std::clamp<NSInteger>([read(@"gameTextureFilter") integerValue],0,2),
           @[@0,@1,@2], @[@"Original",@"Sharp",@"Smooth"]);
    const NSInteger limit = CaraGLESAnisotropyLimit();
    if (limit >= 2) {
        NSArray* factors = @[@1,@2,@4,@8];
        NSArray* names = @[@"Off",@"2×",@"4×",@"8×"];
        NSRange range = NSMakeRange(0, limit >= 8 ? 4 : limit >= 4 ? 3 : 2);
        picker(@"gameTextureAnisotropy", @"Angled textures", @"square.stack.3d.up",
               CaraGLESAnisotropyPreset([read(@"gameTextureAnisotropy") integerValue],limit),
               [factors subarrayWithRange:range], [names subarrayWithRange:range]);
    }
    int scale = Cara::LCDUpscaleFactor([read(@"losslessScreenScale") integerValue]);
    picker(@"losslessScreenScale", @"Screen scaling", @"display", scale == 1 ? 0 : scale,
           @[@0,@2,@4], @[@"Fit",@"Lossless 2×",@"Lossless 4×"]);
}
#endif
// A ZIP index can take seconds to build. Hold it only for a single launch
// and drop it before boot if Files hands us a different revision.
struct CaraCheckedZip {
    FileUtil::IOFile file;
    NSDictionary* revision = nil;
    static NSDictionary* Revision(NSURL* url) {
        NSDictionary* values=[url resourceValuesForKeys:@[NSURLFileResourceIdentifierKey,
            NSURLContentModificationDateKey,NSURLFileSizeKey] error:nil];
        return values.count==3 && values[NSURLContentModificationDateKey] &&
            values[NSURLFileResourceIdentifierKey] && values[NSURLFileSizeKey] ? values : nil;
    }
};
using CaraZipLease = std::shared_ptr<CaraCheckedZip>;
static void CaraInspectGameFile(CaraLibraryStore* store, NSURL* url, BOOL checkedBaseCIA, CaraZipLease zip, void (^completion)(NSString*)) {
    const BOOL scoped=[url startAccessingSecurityScopedResource];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0), ^{
        __block NSDictionary* metadata=nil;
        __block NSString* problem=@"Choose an accessible copy of the game in Files.";
        NSError* error=nil;
        [[[NSFileCoordinator alloc] initWithFilePresenter:nil] coordinateReadingItemAtURL:url options:0 error:&error byAccessor:^(NSURL* file) {
            if (!file.fileSystemRepresentation) return;
            std::unique_ptr<FileUtil::SevenZipLoadScope> archive;
            if ([file.pathExtension.lowercaseString isEqual:@"7z"]) {
                NSURL* caches=[NSFileManager.defaultManager URLsForDirectory:NSCachesDirectory inDomains:NSUserDomainMask].firstObject;
                NSURL* folder=[caches URLByAppendingPathComponent:@"Cartridges/7z" isDirectory:YES];
                archive=std::make_unique<FileUtil::SevenZipLoadScope>(folder.fileSystemRepresentation ?: "",
                                                                    FileUtil::SevenZipLoadScope::Progress{});
            }
            u64 title=0;
            if (zip) zip->revision=CaraCheckedZip::Revision(file);
            const char* result=Cara::GameFile::CheckFile(file.fileSystemRepresentation,checkedBaseCIA,title,
                                                         zip ? &zip->file : nullptr);
            if (!result && title) {
                NSDictionary* info=[file resourceValuesForKeys:@[NSURLContentModificationDateKey,NSURLFileSizeKey] error:nil];
                if (info[NSURLContentModificationDateKey] && info[NSURLFileSizeKey])
                    metadata=@{@"checkedTitleID":[NSString stringWithFormat:@"%016llX",(unsigned long long)title],
                               @"checkedModified":info[NSURLContentModificationDateKey],@"checkedSize":info[NSURLFileSizeKey]};
            }
            problem=result ? [NSString stringWithUTF8String:result] : nil;
        }];
        dispatch_async(dispatch_get_main_queue(), ^{
            if (metadata && !error) [store setMetadata:metadata forGame:url];
            completion(error.localizedDescription ?: problem);
            if (scoped) [url stopAccessingSecurityScopedResource];
        });
    });
}

// Shared by software, GLES and private Metal launch/metadata paths.
static std::string CaraCoreUserPath() {
    NSString* documents=NSSearchPathForDirectoriesInDomains(NSDocumentDirectory,NSUserDomainMask,YES).firstObject;
    std::string user=std::string(documents.UTF8String)+"/cara/";
#ifdef CARA_PRIVATE_IOS_METAL_LCD
    if (const auto* compat=std::getenv("CARA_METAL_COMPAT_CASE");
        compat && std::getenv("CARA_BENCHMARK_FRAMES")) {
        const std::string_view name(compat);
        if (!name.empty() && name.size()<=48 &&
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")==std::string_view::npos)
            user=std::string(documents.UTF8String)+"/metal-compat-"+std::string(name)+"/";
    }
#endif
    return user;
}

#ifdef CARA_IOS_GLES
@interface CaraDisplayClock : NSObject
- (void)tick:(CADisplayLink*)link;
@end
@implementation CaraDisplayClock
- (void)tick:(CADisplayLink*)link { displayLinkSequence.fetch_add(1,std::memory_order_relaxed); }
@end
@interface CaraGPUView : UIView
@end
@implementation CaraGPUView
+ (Class)layerClass { return CAEAGLLayer.class; }
- (instancetype)initWithFrame:(CGRect)frame {
    if ((self = [super initWithFrame:frame])) {
        self.contentScaleFactor = UIScreen.mainScreen.scale;
        CAEAGLLayer* drawable = (CAEAGLLayer*)self.layer;
        drawable.opaque = YES;
        drawable.drawableProperties = @{kEAGLDrawablePropertyRetainedBacking: @NO,
                                         kEAGLDrawablePropertyColorFormat: kEAGLColorFormatRGBA8};
    }
    return self;
}
@end
#endif

// Benchmark-only, bounded reads of ordinary process RAM. Strings accept decimal
// or 0x hexadecimal integers only; no expressions, signed offsets or write API.
static bool ProfileMemoryU32Integer(id object, u32& value) {
    if ([object isKindOfClass:NSNumber.class]) {
        if (CFGetTypeID((__bridge CFTypeRef)object)==CFBooleanGetTypeID()) return false;
        const double number=[object doubleValue];
        if (!std::isfinite(number) || number<0 || number>4294967295.0 || std::floor(number)!=number)
            return false;
        value=static_cast<u32>(number); return true;
    }
    if (![object isKindOfClass:NSString.class]) return false;
    const char* text=[object UTF8String];
    const auto length=[object lengthOfBytesUsingEncoding:NSUTF8StringEncoding];
    if (!text || !length || length>10 || std::strlen(text)!=length) return false;
    unsigned base=10;
    if (text[0]=='0' && (text[1]=='x' || text[1]=='X')) { base=16; text+=2; }
    if (!*text) return false;
    u64 parsed=0;
    for (;*text;++text) {
        const unsigned char c=*text;
        const unsigned digit=c>='0' && c<='9'?c-'0':c>='a' && c<='f'?c-'a'+10:
                             c>='A' && c<='F'?c-'A'+10:16;
        if (digit>=base || parsed>(4294967295ULL-digit)/base) return false;
        parsed=parsed*base+digit;
    }
    value=static_cast<u32>(parsed); return true;
}

static NSString* ProfileMemoryU32Read(Core::System& system, const Kernel::Process* process,
                                      u32 address, u32& value) {
    if (!process || !process->vm_manager.page_table) return @"no_current_process";
    const u64 end=u64(address)+4;
    const auto inside=[&](u32 begin,u32 limit) { return address>=begin && end<=limit; };
    if (end>0x100000000ULL ||
        !(inside(Memory::PROCESS_IMAGE_VADDR,Memory::PROCESS_IMAGE_VADDR_END) ||
          inside(Memory::HEAP_VADDR,Memory::HEAP_VADDR_END) ||
          inside(Memory::LINEAR_HEAP_VADDR,Memory::LINEAR_HEAP_VADDR_END) ||
          inside(Memory::NEW_LINEAR_HEAP_VADDR,Memory::NEW_LINEAR_HEAP_VADDR_END)))
        return @"outside_image_or_heap";
    const auto& pages=*process->vm_manager.page_table;
    for (u64 byte=address;byte<end;++byte) {
        const auto page=static_cast<std::size_t>(byte>>Memory::PAGE_BITS);
        // Exclude MMIO, unmapped and rasterizer-cached pages. This diagnostic
        // deliberately declines reads that could invoke a device or GPU flush.
        if (pages.attributes[page]!=Memory::PageType::Memory ||
            !Memory::IsValidVirtualAddress(*process,static_cast<u32>(byte)))
            return @"not_ordinary_mapped_ram";
    }
    std::array<u8,4> bytes{};
    system.Memory().ReadBlock(*process,address,bytes.data(),bytes.size());
    value=u32(bytes[0]) | (u32(bytes[1])<<8) | (u32(bytes[2])<<16) | (u32(bytes[3])<<24);
    return nil;
}

static NSDictionary* CaptureProfileMemoryU32(Core::System& system, NSArray* probes,
                                             unsigned frame, NSString* phase) {
    NSMutableArray* values=[NSMutableArray arrayWithCapacity:probes.count];
    const auto process=system.Kernel().GetCurrentProcess();
    for (id item in probes) {
        NSMutableDictionary* entry=[@{@"address":NSNull.null,@"address_mapped":@NO,
            @"field_address":NSNull.null,@"mapped":@NO,@"raw_u32":NSNull.null} mutableCopy];
        u32 address=0,offset=0;
        NSDictionary* probe=[item isKindOfClass:NSDictionary.class]?item:nil;
        const bool indirect=probe && probe[@"pointer_offset"]!=nil;
        if (!probe || probe.count!=(indirect?2u:1u) ||
            !ProfileMemoryU32Integer(probe[@"address"],address) ||
            (indirect && !ProfileMemoryU32Integer(probe[@"pointer_offset"],offset))) {
            entry[@"status"]=@"invalid_probe"; [values addObject:entry]; continue;
        }
        entry[@"address"]=@(address);
        if (indirect) { entry[@"pointer_offset"]=@(offset); entry[@"pointer"]=NSNull.null; }
        u32 word=0;
        NSString* error=ProfileMemoryU32Read(system,process.get(),address,word);
        entry[@"address_mapped"]=@(error==nil);
        if (!error && indirect) {
            entry[@"pointer"]=@(word);
            const u64 field=u64(word)+offset;
            if (field>4294967292ULL) error=@"pointer_offset_overflow";
            else {
                entry[@"field_address"]=@(static_cast<u32>(field));
                error=ProfileMemoryU32Read(system,process.get(),static_cast<u32>(field),word);
            }
        } else if (!indirect) entry[@"field_address"]=@(address);
        entry[@"mapped"]=@(error==nil);
        entry[@"status"]=error?:@"ok";
        if (!error) entry[@"raw_u32"]=@(word);
        [values addObject:entry];
    }
    return @{@"frame":@(frame),@"phase":phase,@"probes":values};
}

// Only the diagnostic checkpoint is scoped here. Normal saves and their
// validation remain owned by the core, including checks on replacement.
static std::string ComparisonCheckpointFilename(const Core::System& system) {
    const char* mode = std::getenv("CARA_PROFILE_PER_TITLE");
    if (!mode || std::strcmp(mode, "1") != 0)
        return "profile-comparison.carastate";

    const auto title = system.GetTitleID();
    if (!title)
        throw std::runtime_error("Comparison checkpoint requires a valid title ID");
    char name[sizeof("profile-comparison-0000000000000000.carastate")];
    std::snprintf(name, sizeof(name), "profile-comparison-%016llX.carastate",
                  static_cast<unsigned long long>(title));
    return name;
}

static bool CaptureBurst(unsigned frame, const char* start_key = "CARA_CAPTURE_BURST_START",
                         const char* count_key = "CARA_CAPTURE_BURST_COUNT") {
    const char* start_env = std::getenv(start_key);
    if (!start_env) return false;
    const unsigned start = unsigned(std::max(0L, std::strtol(start_env, nullptr, 10)));
    const char* count_env = std::getenv(count_key);
    const unsigned count = count_env ? unsigned(std::clamp(std::strtol(count_env, nullptr, 10), 1L, 120L)) : 36;
    return frame >= start && frame - start < count;
}

static NSString* GraphicsLabel() {
#ifdef CARA_IOS_GLES
    return @"GPU GLES3";
#else
    return @"software graphics";
#endif
}
static Cara::ButtonState buttons;
static std::atomic<float> circleX{0},circleY{0},cstickX{0},cstickY{0};
static std::atomic<bool> digitalToCircle{false};
static std::atomic<bool> paused{false};
// Commands are consumed between guest slices, on the emulation/GL owner thread.
static std::atomic<int> stateCommand{0};
static std::atomic<unsigned> rewindBudgetMiB{0};
static std::atomic<bool> purgeRewind{false};
static bool CaraRequestRewind() {
    int idle=0;
    return rewindBudgetMiB.load() && stateCommand.compare_exchange_strong(idle,102);
}
class Button final : public Input::ButtonDevice {
    unsigned index;
public:
    explicit Button(unsigned i) : index(i) {}
    bool GetStatus() const override {
        const bool pressed = buttons.Poll(index);
        if (pressed && std::getenv("CARA_INPUT_TRACE"))
            LOG_INFO(Frontend, "Guest HID read button {}", index);
        return pressed;
    }
};
class ButtonFactory final : public Input::Factory<Input::ButtonDevice> {
    std::unique_ptr<Input::ButtonDevice> Create(const Common::ParamPackage& p) override {
        return std::make_unique<Button>(p.Get("code", 0));
    }
};
class Stick final : public Input::AnalogDevice {
    unsigned index;
public:
    explicit Stick(unsigned value) : index(value) {}
    std::tuple<float, float> GetStatus() const override {
        if (index==Settings::NativeAnalog::CStick) return {cstickX.load(),cstickY.load()};
        const float x=circleX.load(),y=circleY.load();
        if (x!=0 || y!=0) return {x,y};
        if (!digitalToCircle.load()) return {0,0};
        auto b = buttons.Held();
        return {float(bool(b & (1u << Settings::NativeButton::Right))) - float(bool(b & (1u << Settings::NativeButton::Left))),
                float(bool(b & (1u << Settings::NativeButton::Up))) - float(bool(b & (1u << Settings::NativeButton::Down)))};
    }
};
class StickFactory final : public Input::Factory<Input::AnalogDevice> {
    std::unique_ptr<Input::AnalogDevice> Create(const Common::ParamPackage& p) override {
        return std::make_unique<Stick>(unsigned(p.Get("index",0)));
    }
};
class IOSWindow final : public Frontend::EmuWindow {
public:
    std::function<void(unsigned, unsigned, unsigned, const std::vector<u8>&, unsigned)> present;
    Cara::Reports::History reportHistory;
    std::function<void(unsigned)> frame_presented;
    unsigned frames = 0;
    // Emulation-thread policy, independent of guest CPU underclocking.
    Cara::PresentationGuard presentation_guard;
    std::atomic<bool> adaptiveFrameSkip{true};
    bool presentation_paced = true;
    unsigned presentation_speed = 100;
    u64 presentation_submissions = 0;
    u64 presentation_coalesced = 0;
    double last_presentation_start = 0;
    double minimum_presentation_interval = 0;
    void RecordPresentation() {
        const double now=std::chrono::duration<double>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        if (presentation_submissions) {
            const double interval=now-last_presentation_start;
            minimum_presentation_interval=minimum_presentation_interval>0?
                std::min(minimum_presentation_interval,interval):interval;
        }
        last_presentation_start=now; ++presentation_submissions;
    }

    std::string graphics_error;
#ifdef CARA_IOS_GLES
    EAGLContext* __strong graphics_context = nil;
    GLuint framebuffer = 0;
    GLuint renderbuffer = 0;
    CAEAGLLayer* __strong drawable_layer = nil;
    GLuint drawable_framebuffer = 0;
    GLuint drawable_renderbuffer = 0;
    GLint drawable_width = 0, drawable_height = 0;
#ifdef CARA_PRIVATE_MOTION
    CaraMotionView* __strong motion = nil;
#endif
    GLuint lossless_framebuffer = 0;
    GLuint lossless_renderbuffer = 0;
    unsigned lossless_storage_scale = 0;
    unsigned output_scale = 1;
    u64 gles_lossless_presentations = 0;
    std::mutex display_mutex;
    CGRect display_rects[2]={CGRectMake(0,0,1,.5),CGRectMake(.1,.5,.8,.5)};
    int display_width=0,display_height=0;
#ifdef CARA_PRIVATE_IOS_METAL_LCD
    CaraNativeMetalLcdView* __strong metal_lcd_view = nil; // UIKit layout owner only.
    CAMetalLayer* __strong metal_lcd_layer = nil;
    id<MTLDevice> __strong metal_lcd_device = nil;
    bool native_metal_only = false;
    unsigned metal_renderer_generation = 0; // Emulation worker only.
    std::atomic<bool> metal_lcd_foreground{false};
    std::function<void()> show_metal_lcd;
    std::optional<Layout::FramebufferLayout> metal_lcd_layout;
    unsigned metal_lcd_upscale = 1;
    Cara::PresentationGuard metal_presentation_guard;
    bool metal_presentation_was_adaptive = false;

    bool AdmitMetalPresentation(bool capturing) {
        const bool enabled = adaptiveFrameSkip.load();
        if (enabled != metal_presentation_was_adaptive) {
            metal_presentation_guard = {};
            metal_presentation_was_adaptive = enabled;
        }
        if (!enabled || capturing)
            return true;
        const bool admit = metal_presentation_guard.Admit(
            displayLinkSequence.load(std::memory_order_relaxed));
        if (!admit)
            ++presentation_coalesced;
        return admit;
    }

    void PrepareNativeMetal() {
        id<MTLDevice> device = metal_lcd_device;
        CAMetalLayer* layer = metal_lcd_layer;
        if (!device || !layer) {
            graphics_error = "Metal rendering requires a supported Metal device";
            return;
        }
        if (std::getenv("CARA_VERTEX_SELF_TEST") || std::getenv("CARA_DEPTH_SELF_TEST") ||
            std::getenv("CARA_GPU_WAIT_TIMING") || std::getenv("CARA_CAPTURE_FRAMES") ||
            std::getenv("CARA_CAPTURE_BURST_START")) {
            graphics_error = "These GLES diagnostics require the GLES renderer";
            return;
        }
        NSError* error = nil;
        NSURL* shaders = [NSBundle.mainBundle URLForResource:@"cara-pica" withExtension:@"metallib"];
        auto resources = Cara::LoadPicaMetalResources(
            device, shaders, layer.pixelFormat, &error);
        if (!resources) {
            graphics_error = error.localizedDescription.UTF8String ?: "Missing Metal resources";
            return;
        }
        resources->texture_filter = Cara::ParseMetalTextureFilter((int)[NSUserDefaults.standardUserDefaults integerForKey:@"metalTextureFilter"]);
        resources->internal_scale = [NSUserDefaults.standardUserDefaults boolForKey:@"metalSupersampling"] ? 2u : 1u;
        VideoCore::SetNativeRendererFactory([this, layer, resources = *resources](
                                                Frontend::EmuWindow& window, Memory::MemorySystem& memory) {
            auto native = Cara::MakeNativeMetalRenderer(window, memory, layer, resources,
                [this]() -> std::optional<Cara::NativeLcdTarget> {
                    if (!metal_lcd_foreground.load())
                        return std::nullopt;
                    std::lock_guard<std::mutex> lock(display_mutex);
                    if (!metal_lcd_layout)
                        return std::nullopt;
                    return Cara::NativeLcdTarget{*metal_lcd_layout, metal_lcd_upscale};
                }, [this](bool submitted) {
                    if (submitted) {
                        if (presentation_submissions == 0 && show_metal_lcd)
                            show_metal_lcd();
                        RecordPresentation();
                    }
                    ++frames;
                    if (frame_presented)
                        frame_presented(frames);
                }, [this]() {
                    const auto* target = std::getenv("CARA_BENCHMARK_FRAMES");
                    if (!target || !std::getenv("CARA_BENCHMARK_CAPTURE"))
                        return false;
                    const auto end = static_cast<unsigned>(
                        std::clamp(std::strtol(target, nullptr, 10), 1L, 18000L));
                    return frames + 1 == end ||
                           CaptureBurst(frames + 1, "CARA_METAL_PARITY_START",
                                        "CARA_METAL_PARITY_COUNT");
                }, [this](bool capturing) { return AdmitMetalPresentation(capturing); });
            if (native.renderer)
                ++metal_renderer_generation;
            return native;
        });
    }
#endif
    void SetDisplayLayout(CGRect upper, CGRect lower, CGSize size, CGFloat pixelScale, unsigned upscale) {
        if (size.width<=0 || size.height<=0) return;
        std::lock_guard<std::mutex> lock(display_mutex);
#ifdef CARA_PRIVATE_MOTION
        const auto previousTop=display_rects[0], previousBottom=display_rects[1];
#endif
        CGRect rects[]={upper,lower};
        for (unsigned i=0;i<2;++i) display_rects[i]=CGRectMake(rects[i].origin.x/size.width,rects[i].origin.y/size.height,rects[i].size.width/size.width,rects[i].size.height/size.height);
#ifdef CARA_PRIVATE_MOTION
        if (motion && (output_scale!=upscale || !CGRectEqualToRect(previousTop,display_rects[0]) ||
                       !CGRectEqualToRect(previousBottom,display_rects[1])))
            [motion resetHistory];
#endif
        output_scale = upscale;
        display_width=int(std::lround(size.width*pixelScale)); display_height=int(std::lround(size.height*pixelScale));
#ifdef CARA_PRIVATE_IOS_METAL_LCD
        if (native_metal_only && metal_lcd_view) {
            metal_lcd_upscale = upscale;
            metal_lcd_layout = Cara::iOS::MakeMetalLcdLayout(upper, lower, size, pixelScale);
            if (metal_lcd_layout)
                [metal_lcd_view setDrawablePixelWidth:metal_lcd_layout->width
                                               height:metal_lcd_layout->height];
        }
#endif
    }
#endif
    std::atomic<int> touch{-1};
    unsigned presentation_scale;
    explicit IOSWindow(unsigned scale) : presentation_scale(scale) {
        UpdateFramebufferLayout(400 * scale, 480 * scale);
    }
    ~IOSWindow() override {
#ifdef CARA_IOS_GLES
        if (graphics_context && framebuffer) {
            EAGLContext* previous = EAGLContext.currentContext;
            if (![EAGLContext setCurrentContext:graphics_context]) return;
#ifdef CARA_PRIVATE_MOTION
            [motion closeProducer];
#endif
            glDeleteFramebuffers(1, &lossless_framebuffer);
            glDeleteRenderbuffers(1, &lossless_renderbuffer);
            glDeleteFramebuffers(1, &drawable_framebuffer);
            glDeleteRenderbuffers(1, &drawable_renderbuffer);
            glDeleteFramebuffers(1, &framebuffer);
            glDeleteRenderbuffers(1, &renderbuffer);
            [EAGLContext setCurrentContext:previous];
        }
#endif
    }
    void PollEvents() override {
        const int value = touch.load();
        if (value < 0) TouchReleased();
        else TouchPressed(((value & 0xffff) + 40) * presentation_scale, ((value >> 16) + 240) * presentation_scale);
    }
    void MakeCurrent() override {
#ifdef CARA_PRIVATE_IOS_METAL_LCD
        if (native_metal_only) {
            PrepareNativeMetal();
            return;
        }
#endif
#ifdef CARA_IOS_GLES
        if (!graphics_context) {
            graphics_context = [[EAGLContext alloc] initWithAPI:kEAGLRenderingAPIOpenGLES3];
            // Driver-owned workers preserve command order; the application still
            // accesses this context exclusively from its emulation thread.
            const char* threaded = std::getenv("CARA_EAGL_THREADED");
            graphics_context.multiThreaded = threaded && std::strcmp(threaded, "1") == 0;
        }
        if (!graphics_context || ![EAGLContext setCurrentContext:graphics_context]) {
            graphics_error = "Unable to create an iOS GLES3 context"; return;
        }
        if (!framebuffer) {
            static void* library = dlopen("/System/Library/Frameworks/OpenGLES.framework/OpenGLES", RTLD_LAZY | RTLD_LOCAL);
            if (!gladLoadGLES2Loader([](const char* name) { return dlsym(library, name); })) {
                graphics_error = "Unable to load iOS GLES3 functions"; return;
            }
            Cara::Reports::ObserveGLES();
            glGenFramebuffers(1, &framebuffer);
            glGenRenderbuffers(1, &renderbuffer);
            glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
            glBindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
            GLint maxTexture=0, maxBuffer=0;
            glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxTexture);
            glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE,&maxBuffer);
            const auto allocate=[&](unsigned factor) {
                if (480*int(factor)>std::min(maxTexture,maxBuffer)) return false;
                glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, 400*factor, 480*factor);
                glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, renderbuffer);
                const auto status=glCheckFramebufferStatus(GL_FRAMEBUFFER);
                return glGetError()==GL_NO_ERROR && status==GL_FRAMEBUFFER_COMPLETE;
            };
            if (!allocate(presentation_scale)) {
                if (presentation_scale==1 || !allocate(1)) {
                    graphics_error = "Unable to create iOS GPU presentation framebuffer";
                    return;
                }
                LOG_WARNING(Frontend,"Falling back from {}x to 1x internal resolution",presentation_scale);
                presentation_scale=1;
                UpdateFramebufferLayout(400,480);
            }
            if (drawable_layer) {
                glGenRenderbuffers(1, &drawable_renderbuffer);
                glBindRenderbuffer(GL_RENDERBUFFER, drawable_renderbuffer);
                if (![graphics_context renderbufferStorage:GL_RENDERBUFFER fromDrawable:drawable_layer])
                    graphics_error = "Unable to allocate iOS screen drawable";
                glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &drawable_width);
                glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &drawable_height);
                glGenFramebuffers(1, &drawable_framebuffer);
                glBindFramebuffer(GL_FRAMEBUFFER, drawable_framebuffer);
                glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, drawable_renderbuffer);
                if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                    graphics_error = "Unable to create iOS screen framebuffer";
                glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
                glBindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
            }
            std::ofstream capabilities(FileUtil::GetUserPath(FileUtil::UserPath::UserDir) + "gpu-capabilities.txt");
            capabilities << "vendor=" << reinterpret_cast<const char*>(glGetString(GL_VENDOR))
                         << "\nrenderer=" << reinterpret_cast<const char*>(glGetString(GL_RENDERER))
                         << "\nversion=" << reinterpret_cast<const char*>(glGetString(GL_VERSION)) << "\n";
        }
#endif
    }
    void DoneCurrent() override {
#ifdef CARA_PRIVATE_IOS_METAL_LCD
        if (native_metal_only) {
            VideoCore::SetNativeRendererFactory({});
            return;
        }
#endif
#ifdef CARA_IOS_GLES
        Cara::Movie::DrainReadback();
        [EAGLContext setCurrentContext:nil];
#endif
    }
    // Owner-thread only. Call after diagnostic readback, while the context is current.
    void ClearDisplay() {
#ifdef CARA_IOS_GLES
#ifdef CARA_PRIVATE_MOTION
        if (graphics_context && EAGLContext.currentContext==graphics_context) [motion closeProducer];
#endif
        if (!framebuffer || [EAGLContext currentContext] != graphics_context) return;
        const auto previous_draw=OpenGL::OpenGLState::BindDrawFramebuffer(framebuffer);
        const auto previous_renderbuffer=OpenGL::OpenGLState::BindRenderbuffer(renderbuffer);
        const bool scissor=glIsEnabled(GL_SCISSOR_TEST);
        const bool discard=glIsEnabled(GL_RASTERIZER_DISCARD);
        GLboolean mask[4]; GLfloat clear[4];
        glGetBooleanv(GL_COLOR_WRITEMASK,mask); glGetFloatv(GL_COLOR_CLEAR_VALUE,clear);
        glDisable(GL_SCISSOR_TEST); glDisable(GL_RASTERIZER_DISCARD);
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        glClearColor(0,0,0,1); glClear(GL_COLOR_BUFFER_BIT);
        if (drawable_framebuffer) {
            OpenGL::OpenGLState::BindDrawFramebuffer(drawable_framebuffer);
            OpenGL::OpenGLState::BindRenderbuffer(drawable_renderbuffer);
            glClear(GL_COLOR_BUFFER_BIT);
            [graphics_context presentRenderbuffer:GL_RENDERBUFFER];
        }
        glClearColor(clear[0],clear[1],clear[2],clear[3]);
        glColorMask(mask[0],mask[1],mask[2],mask[3]);
        if (scissor) glEnable(GL_SCISSOR_TEST);
        if (discard) glEnable(GL_RASTERIZER_DISCARD);
        OpenGL::OpenGLState::BindRenderbuffer(previous_renderbuffer);
        OpenGL::OpenGLState::BindDrawFramebuffer(previous_draw);
#endif
    }
    unsigned GetDefaultFramebuffer() const override {
#ifdef CARA_IOS_GLES
        return framebuffer;
#else
        return 0;
#endif
    }
    void SwapBuffers() override {
#ifdef CARA_IOS_GLES
        if (drawable_framebuffer) {
            if (presentation_guard.Admit(displayLinkSequence.load(std::memory_order_relaxed), adaptiveFrameSkip.load())) {
            CGRect destinations[2]; int desired_width,desired_height; unsigned upscale;
#ifdef CARA_PRIVATE_MOTION
            uint64_t layoutEpoch=0;
#endif
            {
                std::lock_guard<std::mutex> lock(display_mutex);
                destinations[0]=display_rects[0]; destinations[1]=display_rects[1];
#ifdef CARA_PRIVATE_MOTION
                if (motion) layoutEpoch=[motion historyEpoch];
#endif
                desired_width=display_width; desired_height=display_height; upscale=output_scale;
            }
            {
#ifdef CARA_PRIVATE_MOTION
                const bool eligible = presentation_scale>=1 && presentation_scale<=4 &&
                    presentation_paced && presentation_speed==100 && !adaptiveFrameSkip.load() &&
                    !Cara::Movie::Recording();
                if (motion && !eligible) [motion fallback];
                if (motion && eligible && [motion submit:framebuffer epoch:layoutEpoch scale:presentation_scale upscale:upscale top:destinations[0] bottom:destinations[1]]) {
                    Cara::Movie::DrainReadback();
                } else {
                    if (motion && graphics_context && EAGLContext.currentContext==graphics_context)
                        [motion closeProducerIfFailed];
#endif
                Common::FrameTiming::Scope timing(Common::FrameTiming::Phase::Present);
                const auto previous_read = OpenGL::OpenGLState::BindReadFramebuffer(framebuffer);
                const auto previous_draw = OpenGL::OpenGLState::BindDrawFramebuffer(drawable_framebuffer);
                const auto previous_renderbuffer = OpenGL::OpenGLState::BindRenderbuffer(drawable_renderbuffer);
                if (desired_width>0 && desired_height>0 && (drawable_width!=desired_width || drawable_height!=desired_height)) {
                    if (![graphics_context renderbufferStorage:GL_RENDERBUFFER fromDrawable:drawable_layer]) return;
                    glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_WIDTH,&drawable_width);
                    glGetRenderbufferParameteriv(GL_RENDERBUFFER,GL_RENDERBUFFER_HEIGHT,&drawable_height);
                }
                const bool scissor = glIsEnabled(GL_SCISSOR_TEST);
                glDisable(GL_SCISSOR_TEST);
                GLboolean mask[4]; glGetBooleanv(GL_COLOR_WRITEMASK,mask);
                glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE); glClearColor(0,0,0,1); glClear(GL_COLOR_BUFFER_BIT);
                glColorMask(mask[0],mask[1],mask[2],mask[3]);
                struct ScreenBounds { GLint left, bottom, right, top; };
                std::array<ScreenBounds, 2> bounds{};
                bool needs_staging = false;
                for (unsigned screen = 0; screen < bounds.size(); ++screen) {
                    const CGRect rect = destinations[screen];
                    bounds[screen] = {
                        GLint(std::lround(rect.origin.x * drawable_width)),
                        GLint(std::lround((1 - CGRectGetMaxY(rect)) * drawable_height)),
                        GLint(std::lround(CGRectGetMaxX(rect) * drawable_width)),
                        GLint(std::lround((1 - rect.origin.y) * drawable_height))};
                    const auto& [left, bottom, right, top] = bounds[screen];
                    const auto& source = Cara::LCDPresentationRects[screen];
                    needs_staging |= !Cara::FinalScaleIsIntegral(source.width * presentation_scale,
                        source.height * presentation_scale, right - left, top - bottom);
                }
                unsigned source_scale = presentation_scale;
                // The movie has its own layout. Even an integral on-device fit can
                // require the lossless intermediate for the 1080p composition.
                const bool recording = Cara::Movie::Recording();
                if (upscale > presentation_scale && (needs_staging || recording)) {
                    if (!lossless_framebuffer) {
                        glGenFramebuffers(1, &lossless_framebuffer);
                        glGenRenderbuffers(1, &lossless_renderbuffer);
                    }
                    OpenGL::OpenGLState::BindDrawFramebuffer(lossless_framebuffer);
                    if (lossless_storage_scale != upscale) {
                        OpenGL::OpenGLState::BindRenderbuffer(lossless_renderbuffer);
                        glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, 400 * upscale, 480 * upscale);
                        glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                                  GL_RENDERBUFFER, lossless_renderbuffer);
                        if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE)
                            lossless_storage_scale = upscale;
                    }
                    if (lossless_storage_scale == upscale) {
                        glBlitFramebuffer(0, 0, 400 * presentation_scale, 480 * presentation_scale,
                                          0, 0, 400 * upscale, 480 * upscale,
                                          GL_COLOR_BUFFER_BIT, GL_NEAREST);
                        OpenGL::OpenGLState::BindReadFramebuffer(lossless_framebuffer);
                        source_scale = upscale;
                        ++gles_lossless_presentations;
                    }
                    OpenGL::OpenGLState::BindDrawFramebuffer(drawable_framebuffer);
                    OpenGL::OpenGLState::BindRenderbuffer(drawable_renderbuffer);
                }
                for (unsigned screen = 0; screen < bounds.size(); ++screen) {
                    const auto& src = Cara::LCDPresentationRects[screen];
                    const auto& [left, bottom, right, top] = bounds[screen];
                    const bool integral = Cara::FinalScaleIsIntegral(src.width * source_scale,
                        src.height * source_scale, right - left, top - bottom);
                    const GLenum filter = upscale > 1 && !integral ? GL_LINEAR : GL_NEAREST;
                    glBlitFramebuffer(src.x * source_scale, src.y * source_scale,
                        (src.x + src.width) * source_scale, (src.y + src.height) * source_scale,
                        left, bottom, right, top, GL_COLOR_BUFFER_BIT, filter);
                    Cara::RepairLCDEdges(Cara::stereo_atlas, screen, filter == GL_LINEAR,
                        source_scale, right - left, top - bottom,
                        [&](int sx0, int sy0, int sx1, int sy1, int dx0, int dy0, int dx1, int dy1) {
                            glBlitFramebuffer(sx0, sy0, sx1, sy1, left + dx0, bottom + dy0,
                                left + dx1, bottom + dy1, GL_COLOR_BUFFER_BIT, GL_LINEAR);
                        });
                }
                if (scissor) glEnable(GL_SCISSOR_TEST);
                if (recording) {
                    // The read binding still holds the scaled, overlay-free LCD pair.
                    Cara::Movie::ReadLCDs(400 * source_scale, 480 * source_scale);
                } else Cara::Movie::DrainReadback();
                RecordPresentation();
                const auto presentStart=Cara::Reports::Clock::now();
                if (![graphics_context presentRenderbuffer:GL_RENDERBUFFER])
                    graphics_error = "iOS screen presentation failed";
                Cara::Reports::costs.present_ms+=std::chrono::duration<double,std::milli>(
                    Cara::Reports::Clock::now()-presentStart).count();
                OpenGL::OpenGLState::BindRenderbuffer(previous_renderbuffer);
                OpenGL::OpenGLState::BindDrawFramebuffer(previous_draw);
                OpenGL::OpenGLState::BindReadFramebuffer(previous_read);
#ifdef CARA_PRIVATE_MOTION
                }
#endif
            }
            } else { ++presentation_coalesced; }
            if (Common::FrameTiming::counters.enabled && std::getenv("CARA_GPU_WAIT_TIMING")) {
                Common::FrameTiming::Scope timing(Common::FrameTiming::Phase::GPUWait);
                glFinish();
            }
            ++frames;
            if (frame_presented) frame_presented(frames);
            // Readback is only used for explicitly requested diagnostic screen captures.
            if (!std::getenv("CARA_CAPTURE_FRAMES") || (frames % 60 != 0 && !CaptureBurst(frames))) return;
        }
        const auto previous = OpenGL::OpenGLState::BindReadFramebuffer(framebuffer);
        const unsigned width_px = 400 * presentation_scale, height_px = 480 * presentation_scale;
        std::vector<u8> image(width_px * height_px * 4);
        {
            Common::FrameTiming::Scope timing(Common::FrameTiming::Phase::Readback);
            glReadPixels(0, 0, width_px, height_px, GL_RGBA, GL_UNSIGNED_BYTE, image.data());
        }
        OpenGL::OpenGLState::BindReadFramebuffer(previous);
        for (unsigned screen = 0; screen < 2; ++screen) {
            const unsigned width = (screen == 0 ? 400 : 320) * presentation_scale;
            const unsigned height = 240 * presentation_scale;
            const unsigned x = screen == 0 ? 0 : 40 * presentation_scale;
            const unsigned top = screen == 0 ? 0 : height;
            std::vector<u8> pixels(width * height * 4);
            for (unsigned y = 0; y < height; ++y)
                std::copy_n(image.data() + ((height_px - 1 - top - y) * width_px + x) * 4, width * 4, pixels.data() + y * width * 4);
            if (drawable_framebuffer) {
                if (present) present(screen, width, height, pixels, frames);
            } else {
                PresentSoftwareFrame(screen, width, height, pixels);
            }
        }
#endif
    }
    void PresentSoftwareFrame(unsigned s, unsigned w, unsigned h, const std::vector<u8>& p) override {
        if (s == 0) ++frames;
        if (present) present(s, w, h, p, frames);
    }
};

static const char* CaraSelectedCPUBackend() {
    const char* backend=std::getenv("CARA_CPU_BACKEND");
    return backend && std::strcmp(backend,"dyncom")==0 ? "dyncom" : "fastinterp";
}

#ifdef CARA_IOS_GLES
static bool WriteGlesCapture(const IOSWindow& window, const std::string& directory) {
    const auto previous = OpenGL::OpenGLState::BindReadFramebuffer(window.framebuffer);
    GLint pack_buffer=0, pack_row_length=0, pack_alignment=0;
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pack_buffer);
    glGetIntegerv(GL_PACK_ROW_LENGTH, &pack_row_length);
    glGetIntegerv(GL_PACK_ALIGNMENT, &pack_alignment);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    const unsigned width = 400 * window.presentation_scale, height = 480 * window.presentation_scale;
    std::vector<u8> pixels(width * height * 4);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    const GLenum capture_error = glGetError();
    glBindBuffer(GL_PIXEL_PACK_BUFFER, pack_buffer);
    glPixelStorei(GL_PACK_ROW_LENGTH, pack_row_length);
    glPixelStorei(GL_PACK_ALIGNMENT, pack_alignment);
    OpenGL::OpenGLState::BindReadFramebuffer(previous);
    if (capture_error == GL_NO_ERROR) {
        std::ofstream raw(directory + "benchmark-frame.rgba", std::ios::binary);
        raw.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
    }
    std::ofstream(directory + "benchmark-frame.json")
        << "{\"width\":" << width << ",\"height\":" << height << ",\"origin\":\"bottom_left\",\"format\":\"RGBA8\",\"gl_error\":"
        << capture_error << ",\"frame\":" << window.frames << "}\n";
    return capture_error == GL_NO_ERROR;
}
#endif

static BOOL CaraCanTuneEmulation() {
    return !std::getenv("CARA_BENCHMARK_FRAMES") && !std::getenv("CARA_ADAPTIVE_GUEST_CPU") && !std::getenv("CARA_MAX_SPEED_PERCENT");
}
#ifdef CARA_PRIVATE_IOS_METAL_LCD
static NSString* const CaraFirstUseShadersKey = @"firstUseShaderFallback";
static NSString* const CaraAsyncShadersKey = @"asyncMetalShaders";

static bool CaraAsyncShadersPreference(id playMode) {
    NSUserDefaults* defaults = NSUserDefaults.standardUserDefaults;
    const bool performance = ![playMode isEqual:@"accuracy"];
    return performance && (![defaults objectForKey:CaraAsyncShadersKey] ||
                           [defaults boolForKey:CaraAsyncShadersKey]);
}

static bool CaraMetalRendererRequested() {
    if (const auto* override = std::getenv("CARA_PRIVATE_IOS_METAL_ONLY"))
        return std::strcmp(override, "1") == 0;
    return false;
}
#endif

static NSDictionary* CaraGameOverrides;
#ifdef CARA_PRIVATE_MOTION
// Latch preferences once per game. The ordinary settings remain intact.
static bool CaraMotionSession=false;
static bool CaraMotionRequested() {
    if (const char* flag=std::getenv("CARA_MOTION")) return std::strcmp(flag,"1")==0;
    NSNumber* value=[NSUserDefaults.standardUserDefaults objectForKey:@"caraMotionEnabled"];
    return value ? value.boolValue :
        [[NSBundle.mainBundle objectForInfoDictionaryKey:@"CaraMotionTestDefault"] boolValue];
}
#endif
#ifdef CARA_IOS_GLES
static NSString* CaraDisplayFooter() {
#ifdef CARA_PRIVATE_MOTION
    if (CaraMotionRequested())
        return @"Motion keeps your resolution, filtering and scaling. Reopen the game after changes. Higher resolutions can reduce the number of extra frames.";
#endif
    return @"Reopen the game to apply resolution and texture changes. Higher resolutions can slow play.";
}
#endif
static id CaraEmulationValue(NSString* key) { return CaraGameOverrides[key]?:[NSUserDefaults.standardUserDefaults objectForKey:key]; }
static Cara::GPUCompletionPolicy CaraSessionGPUCompletionPolicy(id playMode) {
    return Cara::GetGPUCompletionPolicy(CaraCanTuneEmulation() && ![playMode isEqual:@"accuracy"]);
}
static NSURL* CaraSuspendDirectory() {
    NSURL* support=[NSFileManager.defaultManager URLsForDirectory:NSApplicationSupportDirectory
                                                       inDomains:NSUserDomainMask].firstObject;
    return [support URLByAppendingPathComponent:@"Cara/Suspended" isDirectory:YES];
}
static bool CaraAdaptiveFrameSkipAvailable() {
#ifdef CARA_PRIVATE_MOTION
    if (CaraMotionSession) return false;
#endif
#ifndef CARA_IOS_GLES
    return false;
#else
    return ![CaraEmulationValue(@"playMode") isEqual:@"accuracy"] &&
        !std::getenv("CARA_BENCHMARK_FRAMES") && !std::getenv("CARA_CAPTURE_FRAMES") &&
        !std::getenv("CARA_CAPTURE_BURST_START") && !std::getenv("CARA_GPU_WAIT_TIMING") &&
        !std::getenv("CARA_PROFILE_NO_ADAPTIVE_PRESENTATION");
#endif
}
static bool CaraAdaptiveFrameSkipEnabled() {
    NSNumber* stored = CaraEmulationValue(@"adaptiveFrameSkipEnabled");
    return CaraAdaptiveFrameSkipAvailable() && (!stored || stored.boolValue);
}
static Cara::PlayPolicy CaraSavedPlayPolicy() {
#ifdef CARA_PRIVATE_MOTION
    if (CaraMotionSession) return Cara::MakePlayPolicy(Cara::PlayMode::Accuracy,100);
#endif
    const NSInteger saved=[CaraEmulationValue(@"maximumSpeedPercent") integerValue];
    const unsigned maximum=saved>=50 && saved<=200?unsigned(saved):100;
    const char* override=std::getenv("CARA_ADAPTIVE_GUEST_CPU");
    auto policy=Cara::MakePlayPolicy([CaraEmulationValue(@"playMode") isEqual:@"accuracy"]?Cara::PlayMode::Accuracy:Cara::PlayMode::Performance,
        maximum,std::getenv("CARA_BENCHMARK_FRAMES")!=nullptr,override?(std::strcmp(override,"1")==0?1:0):-1,
        [CaraEmulationValue(@"fixedGuestClockEnabled") boolValue],unsigned(std::clamp<NSInteger>([CaraEmulationValue(@"fixedGuestClockPercent") integerValue],25,200)),
        [CaraEmulationValue(@"speedLimitEnabled") boolValue]);
    // Explicit diagnostic only: normal tests retain 100%, independent of saved settings.
    if (const char* clock=std::getenv("CARA_PROFILE_GUEST_CPU_PERCENT")) {
        char* end=nullptr;
        const long value=std::strtol(clock,&end,10);
        if (end!=clock && *end=='\0' && (value==50 || value==100))
            policy=Cara::DiagnosticGuestClock(policy,std::getenv("CARA_BENCHMARK_FRAMES")!=nullptr,unsigned(value));
    }
    return policy;
}

@interface EmulatorController : UIViewController <UIDocumentPickerDelegate>
- (NSUInteger)maximumSpeedPercent;
- (void)setMaximumSpeedPercent:(NSUInteger)percent;
- (void)showMaximumSpeed;
- (void)presentGuestKeyboard:(UIAlertController*)keyboard;
@end
static NSString* SkinPreferenceKey(NSString* orientation,BOOL physicalController) {
    return [(physicalController?@"physicalControllerSkin":@"controllerSkin") stringByAppendingString:orientation];
}

@implementation EmulatorController {
    NSString* pendingLibraryState;
    NSData* expectedSlotHeader; // Published by the stateCommand release/acquire pair.
    NSString* expectedSlotName;
    UIImageView* top;
    UIImageView* bottom;
#ifdef CARA_IOS_GLES
    UIView* displayContainer;
    CaraGPUView* gpuSurface;
#ifdef CARA_PRIVATE_MOTION
    CaraMotionView* motionSurface;
#endif
#ifdef CARA_PRIVATE_IOS_METAL_LCD
    CaraNativeMetalLcdView* metalLcdSurface;
#endif
#endif
    UILabel* status;
    UIStackView* archivePanel;
    UILabel* archiveLabel;
    UIProgressView* archiveProgress;
    UIImageView* skinArt;
    UIView* skinBorder;
    CaraSkinControls* skinControls;
    CaraInputHub* inputHub;
    CaraMenuNavigation* menuNavigation;
    UIView* stylusCursor;
    CADisplayLink* stylusLink;
    CaraActionControls* actionControls;
    NSDictionary* actionLayout;
    NSString* actionVariant;
    CaraSkin* activeSkin;
    CaraSkin* portraitSkin;
    CaraSkin* landscapeSkin;
    CaraSkin* controllerPortraitSkin;
    CaraSkin* controllerLandscapeSkin;
    CaraStatsView* performanceHUD;
    CaraDeviceStatusView* deviceStatusHUD;
    std::atomic<unsigned> fastForwardPercent;
    NSArray<UISwipeGestureRecognizer*>* handheldSwipes;
    NSInteger hapticStrength;
    NSSet* previousActionButtons;
    NSSet* previousSkinButtons;
    UIButton* fastForwardButton;
    std::atomic<bool> fastForwardToggled;
    std::atomic<bool> fastForwardHeld;
    CaraSessionIndicator* statusIndicator;
    NSString* pickingSkinOrientation;
    NSDictionary* currentRepresentation;
    UIButton* menuFallback;
    BOOL pickingSkin;
    BOOL pickingControllerSkin;
    BOOL pickingSaveFolder;
    BOOL openingGame;
    BOOL confirmingArchive;
    BOOL recordNextGame;
    UIButton* movieButton;
    BOOL launchingOffline;
    CaraSaveSync* saveSync;
    CaraSaveSync* stateSync;
    CaraLibraryStore* libraryStore;
    CaraLibraryController* libraryController;
    UINavigationController* libraryNavigation;
    __weak CaraSettingsController* settingsController;
    NSTimer* cloudFeedbackTimer;
    BOOL libraryVisible;
    CaraNearbyStreetPass* nearbyPass;
    BOOL pickingROMsFolder;
    BOOL pickingTextures;
    BOOL pickingStreetPass, exportingStreetPass;
    NSURL* gameURL;
    BOOL gameScoped;
    BOOL modalPaused;
    BOOL menuVisible;
    uint32_t uiButtonMask;
    CGSize lastSkinSize;
    std::unique_ptr<IOSWindow> emuWindow;
    std::thread worker;
    NSDictionary<NSString*, NSString*>* onlineGameIdentity;
    std::shared_ptr<Network::RelayClient> relayClient;
    CADisplayLink* presentationLink;
    std::atomic<bool> stop;
    std::atomic<bool> running;
    std::atomic<bool> gameLoaded;
    std::atomic<unsigned> reportRequest;
    unsigned reportSerial;
    __weak UIViewController* reportPresenter;
    UIBackgroundTaskIdentifier suspendTask; // Main thread.
    std::atomic<UIBackgroundTaskIdentifier> pendingSuspendTask;
    dispatch_semaphore_t suspendGraphicsReady;
    NSString* sessionFailure;
    NSString* sessionNotice;
    std::atomic<bool> stretchAudio;
    std::atomic<bool> stretchAudioDirty;
    std::atomic<bool> instantResumeEnabled;
    std::atomic<bool> multiplayerSession;
    std::atomic<bool> adaptiveCPU;
    std::atomic<bool> adaptiveCPUDirty;
    std::atomic<unsigned> guestClock;
    std::atomic<unsigned> maximumSpeedLimit;
    std::atomic<bool> speedLimitEnabled;
    std::atomic<unsigned> fixedGuestClock;
    std::atomic<bool> framePending[2];
    unsigned frameCount;
    unsigned sessionGeneration;
    CaraFigureReader* figureReader;
    std::atomic<int> figureCommand;
    Cara::iOS::FigureIdentity pendingFigure;
    std::mutex figureLock;
    CFTimeInterval startedAt;
    CFTimeInterval backgroundAt;
    CFTimeInterval lastHUDTime;
    unsigned lastHUDFrame;
    bool autoStarted;
}
- (BOOL)prefersStatusBarHidden { return !libraryVisible; }
- (UIInterfaceOrientationMask)supportedInterfaceOrientations {
    return UIInterfaceOrientationMaskAllButUpsideDown;
}
- (NSURL*)defaultSkinURL {
    return [NSBundle.mainBundle URLForResource:@"CarbonDuo" withExtension:@"deltaskin"];
}
- (void)resetSkinInput {
    [skinControls reset]; [actionControls reset];
    // Discard pending short-tap latches, then restore any hardware-owned holds.
    buttons.Clear(); uiButtonMask=0; [inputHub clearSurfaces];
}
- (void)displayChanged:(NSNotification*)notification { [self.view setNeedsLayout]; }
- (void)editScreenLayout:(UINavigationController*)navigation {
    CaraScreenEditor* editor=[CaraScreenEditor new];
    editor.deviceSize=self.view.safeAreaLayoutGuide.layoutFrame.size;
    editor.initialMode=CaraExternalHost?2:(inputHub.controllerConnected?1:0);
    __weak EmulatorController* owner=self;
    editor.saved=^{ [owner.view setNeedsLayout]; };
    editor.skinFrames=^CaraScreenPair(NSInteger mode,BOOL wide,CGRect area) {
        EmulatorController* c=owner;
        if (!c) return CaraDefaultPair(area);
        BOOL physical=mode==1 && [NSUserDefaults.standardUserDefaults boolForKey:@"physicalControllerAutoSkin"];
        CaraSkin* skin=physical?(wide?c->controllerLandscapeSkin:c->controllerPortraitSkin):(wide?c->landscapeSkin:c->portraitSkin);
        NSDictionary* rep=[skin representationForPad:UIDevice.currentDevice.userInterfaceIdiom==UIUserInterfaceIdiomPad landscape:wide];
        if (!rep && physical) rep=CaraControllerSkinRepresentation(wide);
        if (!rep) return CaraDefaultPair(area);
        CGSize size=CGSizeMake([rep[@"mappingSize"][@"width"] doubleValue],[rep[@"mappingSize"][@"height"] doubleValue]);
        CGRect art=CaraAspectFit(size,area);
        auto frame=[&](int i) {
            CGRect r=CaraAspectFit(CGSizeMake(i?320:400,240),CaraSkinRect(rep[@"screens"][i][@"outputFrame"]));
            CGFloat scale=art.size.width/size.width;
            return CGRectMake(art.origin.x+r.origin.x*scale,art.origin.y+r.origin.y*scale,r.size.width*scale,r.size.height*scale);
        };
        return CaraScreenPair{frame(0),frame(1)};
    };
    [navigation pushViewController:editor animated:YES];
}
- (void)reloadActionLayout {
    NSDictionary* saved=gameURL?[libraryStore metadataForGame:gameURL][@"actionLayout"]:nil;
    actionLayout=CaraValidateActionLayout(saved,nil)?saved:nil; actionVariant=nil;
    [self resetSkinInput]; currentRepresentation=nil; [self.view setNeedsLayout];
}
- (void)editActionLayout:(NSURL*)url navigation:(UINavigationController*)navigation {
    CaraActionLayoutEditor* editor=[CaraActionLayoutEditor new]; editor.layout=[libraryStore metadataForGame:url][@"actionLayout"]; editor.skin=portraitSkin?:[CaraSkin loadURL:[self defaultSkinURL] error:nil]; editor.landscapeSkin=landscapeSkin;
    __weak EmulatorController* owner=self;
    editor.saved=^(NSDictionary* layout) { EmulatorController* c=owner; if (!c) return; [c->libraryStore setMetadata:@{@"actionLayout":layout} forGame:url]; if ([c->gameURL.URLByStandardizingPath isEqual:url.URLByStandardizingPath]) [c reloadActionLayout]; };
    [navigation pushViewController:editor animated:YES];
}
- (void)applySkin:(CaraSkin*)skin {
    activeSkin=skin; currentRepresentation=nil; skinControls.skin=skin;
    [self.view setNeedsLayout]; [self.view layoutIfNeeded];
    if (@available(iOS 16.0,*)) [self setNeedsUpdateOfSupportedInterfaceOrientations];
    else [UIViewController attemptRotationToDeviceOrientation];
}
- (void)moveStylus:(CADisplayLink*)clock {
    [inputHub advanceStylus:clock.targetTimestamp-clock.timestamp];
}
- (void)refreshStylus {
    const BOOL visible=inputHub.stylusVisible && !libraryVisible && !CGRectIsEmpty(bottom.frame);
    stylusCursor.hidden=!visible;
    // Keep a stationary cursor visible without driving a second display link.
    if (!visible || !inputHub.stylusMoving) { [stylusLink invalidate]; stylusLink=nil; }
    if (!visible) return;
    if (!stylusLink && inputHub.stylusMoving) {
        stylusLink=[CADisplayLink displayLinkWithTarget:self selector:@selector(moveStylus:)];
        stylusLink.preferredFramesPerSecond=60;
        [stylusLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    }
    CGPoint p=inputHub.stylusPosition;
    stylusCursor.center=CGPointMake(CGRectGetMinX(bottom.frame)+(p.x+.5)*bottom.frame.size.width/320.,
                                  CGRectGetMinY(bottom.frame)+(p.y+.5)*bottom.frame.size.height/240.);
    stylusCursor.backgroundColor=inputHub.stylusDown?UIColor.systemTealColor:UIColor.clearColor;
    [self.view bringSubviewToFront:stylusCursor];
}
- (BOOL)usesPhysicalControllerSkin {
    return
           !std::getenv("CARA_BENCHMARK_FRAMES") && !std::getenv("CARA_TEST_SKIN") &&
           !std::getenv("CARA_SKIN_SELF_TEST") && inputHub.controllerConnected &&
           [NSUserDefaults.standardUserDefaults boolForKey:@"physicalControllerAutoSkin"];
}
- (void)controllerInputChanged:(NSNotification*)note {
    [self.view setNeedsLayout];
    [self updateSyncFeedback];
}
- (void)reloadSelectedSkins {
    NSUserDefaults* defaults=NSUserDefaults.standardUserDefaults;
    NSString* documents=NSSearchPathForDirectoriesInDomains(NSDocumentDirectory,NSUserDomainMask,YES).firstObject;
    CaraSkin* builtIn=[CaraSkin loadURL:[self defaultSkinURL] error:nil];
    const BOOL pad=UIDevice.currentDevice.userInterfaceIdiom==UIUserInterfaceIdiomPad;
    NSString* legacy=[defaults stringForKey:@"controllerSkin"];
    if (![defaults boolForKey:@"orientationSkinPreferencesMigrated"]) {
        CaraSkin* old=legacy?[CaraSkin loadURL:[NSURL fileURLWithPath:[documents stringByAppendingPathComponent:legacy]] error:nil]:nil;
        for (NSString* orientation in @[@"Portrait",@"Landscape"]) {
            if ([old strictRepresentationForPad:pad landscape:[orientation isEqual:@"Landscape"]]) [defaults setObject:legacy forKey:[@"controllerSkin" stringByAppendingString:orientation]];
        }
        [defaults setBool:YES forKey:@"orientationSkinPreferencesMigrated"];
    }
    for (NSString* orientation in @[@"Portrait",@"Landscape"]) {
        NSString* file=[defaults stringForKey:SkinPreferenceKey(orientation,NO)];
        const char* test=std::getenv("CARA_TEST_SKIN"); if (test) file=[NSString stringWithUTF8String:test].lastPathComponent;
        CaraSkin* skin=file?[CaraSkin loadURL:[NSURL fileURLWithPath:[documents stringByAppendingPathComponent:file]] error:nil]:nil;
        const BOOL landscape=[orientation isEqual:@"Landscape"];
        if (![skin strictRepresentationForPad:pad landscape:landscape]) skin=builtIn;
        if (landscape) landscapeSkin=skin; else portraitSkin=skin;
        NSString* physicalFile=[defaults stringForKey:SkinPreferenceKey(orientation,YES)];
        CaraSkin* physicalSkin=(pad && physicalFile.length)?[CaraSkin loadURL:
            [NSURL fileURLWithPath:[documents stringByAppendingPathComponent:physicalFile.lastPathComponent]] error:nil]:nil;
        if (![physicalSkin strictRepresentationForPad:pad landscape:landscape]) physicalSkin=nil;
        if (landscape) controllerLandscapeSkin=physicalSkin; else controllerPortraitSkin=physicalSkin;
    }
    [self applySkin:self.view.bounds.size.width>self.view.bounds.size.height?landscapeSkin:portraitSkin];
}
- (void)resetSkinForOrientation:(NSString*)orientation controller:(BOOL)physicalController {
    [NSUserDefaults.standardUserDefaults removeObjectForKey:SkinPreferenceKey(orientation,physicalController)];
    [self reloadSelectedSkins]; [self resumeFromMenu];
}
- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
#ifdef CARA_PRIVATE_DLP
    if (!autoStarted && !running && std::getenv("CARA_DLP_ROOM")) {
        autoStarted = true;
        [self joinDownloadPlay:[NSString stringWithUTF8String:std::getenv("CARA_DLP_ROOM")]];
        return;
    }
#endif
    NSString* rom=[[NSUserDefaults.standardUserDefaults volatileDomainForName:NSArgumentDomain] objectForKey:@"rom"];
    if (!autoStarted && !running && std::getenv("CARA_OPEN_RECENT")) {
        autoStarted=true; [self openRecentGame]; return;
    }
    if (!autoStarted && rom.length && !running) {
        autoStarted=true;
        [self ensureLibrary];
        NSString* documents=NSSearchPathForDirectoriesInDomains(NSDocumentDirectory,NSUserDomainMask,YES).firstObject;
        NSURL* url=[NSURL fileURLWithPath:[documents stringByAppendingPathComponent:rom.lastPathComponent]];
        if (![NSFileManager.defaultManager fileExistsAtPath:url.path])
            url=[libraryStore.defaultFolder URLByAppendingPathComponent:rom.lastPathComponent];
        if ([NSFileManager.defaultManager fileExistsAtPath:url.path]) [self openGameURL:url];
        else status.text=@"Game file not found.";
    }
}
- (void)viewDidLoad {
    // Crypto/header previews can precede the first emulation session. Initialize
    // their normal profile path before dispatching library work.
    FileUtil::SetUserPath(CaraCoreUserPath());
    [super viewDidLoad]; self.view.backgroundColor=UIColor.blackColor;
    relayClient=Network::RelayClient::Create();
    Network::InstallRelaySession(relayClient);
#ifdef CARA_IOS_GLES
    // Explicit launch overrides retain reproducible renderer comparisons.
    if (!std::getenv("CARA_GPU_PACKED_INPUTS")) setenv("CARA_GPU_PACKED_INPUTS","1",0);
    // Keep eligible tiled/linear RGBA8 aliases on the GPU; other layouts fall back.
    if (!std::getenv("CARA_GPU_SURFACE_REMAP")) setenv("CARA_GPU_SURFACE_REMAP","1",0);
    if (!std::getenv("CARA_GPU_DEPTH_REINTERPRET")) setenv("CARA_GPU_DEPTH_REINTERPRET","1",0);
    if (!std::getenv("CARA_VS_UNIFORM_REUSE")) setenv("CARA_VS_UNIFORM_REUSE","1",0);
    if (!std::getenv("CARA_FASTINTERP_ALU_OPERANDS")) setenv("CARA_FASTINTERP_ALU_OPERANDS","1",0);
    if (!std::getenv("CARA_FASTINTERP_ALU_PAIRS")) setenv("CARA_FASTINTERP_ALU_PAIRS","1",0);
    if (!std::getenv("CARA_FASTINTERP_TICK_BUCKETS")) setenv("CARA_FASTINTERP_TICK_BUCKETS","1",0);
    if (!std::getenv("CARA_FASTINTERP_CHAIN_BUDGET")) setenv("CARA_FASTINTERP_CHAIN_BUDGET","1",0);
    if (!std::getenv("CARA_FASTINTERP_CACHE_WAYS")) setenv("CARA_FASTINTERP_CACHE_WAYS","8",0);
    // A larger decoded working set reduces repeated interpretation setup on
    // devices with enough RAM. Explicit diagnostic overrides remain intact.
    if (!std::getenv("CARA_FASTINTERP_CACHE_ENTRIES") &&
        NSProcessInfo.processInfo.physicalMemory>=6ULL*1024*1024*1024)
        setenv("CARA_FASTINTERP_CACHE_ENTRIES","32768",0);
    if (!std::getenv("CARA_GL_STATE_REUSE")) setenv("CARA_GL_STATE_REUSE","1",0);
    if (!std::getenv("CARA_FASTINTERP_RAM_BURST")) setenv("CARA_FASTINTERP_RAM_BURST","1",0);
    if (!std::getenv("CARA_FASTINTERP_AL_DISPATCH")) setenv("CARA_FASTINTERP_AL_DISPATCH","1",0);
    if (!std::getenv("CARA_VERTEX_UPLOAD_BANK_MIB") &&
        std::strcmp(std::getenv("CARA_GPU_PACKED_INPUTS"),"1")==0 &&
        NSProcessInfo.processInfo.physicalMemory>=6ULL*1024*1024*1024)
        setenv("CARA_VERTEX_UPLOAD_BANK_MIB","80",0);
    // Exact upload shadows trade bounded host memory for fewer driver writes.
    if (!std::getenv("CARA_VERTEX_UPLOAD_REUSE") &&
        std::strcmp(std::getenv("CARA_GPU_PACKED_INPUTS"),"1")==0 &&
        NSProcessInfo.processInfo.physicalMemory>=6ULL*1024*1024*1024)
        setenv("CARA_VERTEX_UPLOAD_REUSE","1",0);
    if (!std::getenv("CARA_VERTEX_UPLOAD_ORDER_REUSE")) {
        const char* reuse = std::getenv("CARA_VERTEX_UPLOAD_REUSE");
        if (reuse && std::strcmp(reuse,"1")==0)
            setenv("CARA_VERTEX_UPLOAD_ORDER_REUSE","1",0);
    }
    if (!std::getenv("CARA_VERTEX_INDEX_CACHE") &&
        std::strcmp(std::getenv("CARA_GPU_PACKED_INPUTS"),"1")==0 &&
        NSProcessInfo.processInfo.physicalMemory>=6ULL*1024*1024*1024)
        setenv("CARA_VERTEX_INDEX_CACHE","1",0);
#endif
    const bool benchmarkMute=std::getenv("CARA_BENCHMARK_FRAMES") && !std::getenv("CARA_BENCHMARK_AUDIO");
    AudioCore::SetIOSAudioMuted(benchmarkMute || [NSUserDefaults.standardUserDefaults boolForKey:@"audioMuted"]);
    stretchAudio=[NSUserDefaults.standardUserDefaults boolForKey:@"audioStretching"]; stretchAudioDirty=false;
    NSString* mode=[NSUserDefaults.standardUserDefaults stringForKey:@"playMode"];
    if (![@[@"accuracy",@"performance"] containsObject:mode]) mode=@"performance";
    [NSUserDefaults.standardUserDefaults setObject:mode forKey:@"playMode"];
    // Keep the recorder lighter on phones. Explicit choices override registered defaults.
    [NSUserDefaults.standardUserDefaults registerDefaults:@{
        @"movieLimit30": @(UIDevice.currentDevice.userInterfaceIdiom == UIUserInterfaceIdiomPhone)
    }];
    [NSUserDefaults.standardUserDefaults registerDefaults:@{@"instantResume":@YES,@"adaptiveFrameSkipEnabled":@YES,@"maximumSpeedPercent":@100,@"audioStretching":@NO,@"fixedGuestClockEnabled":@NO,@"fixedGuestClockPercent":@100,@"speedLimitEnabled":@YES,@"physicalControllerAutoSkin":@YES,@"fastForwardButtonEnabled":@NO}];
    instantResumeEnabled=[CaraEmulationValue(@"instantResume") boolValue];
    const auto policy=CaraSavedPlayPolicy();
    adaptiveCPU=policy.adaptive; fixedGuestClock=policy.guest_clock; maximumSpeedLimit=policy.maximum_speed; speedLimitEnabled=policy.limit_speed;
    adaptiveCPUDirty=false; guestClock=policy.guest_clock;
    NSURL* saveDocuments=[NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].firstObject;
    saveSync=[[CaraSaveSync alloc] initWithRoot:[saveDocuments URLByAppendingPathComponent:@"cara" isDirectory:YES]];
    stateSync=[[CaraSaveSync alloc] initWithRoot:[saveDocuments URLByAppendingPathComponent:@"cara" isDirectory:YES] statesOnly:YES];
    reportRequest=0;
    NSUserDefaults* reportDefaults=NSUserDefaults.standardUserDefaults;
    NSString* interrupted=[reportDefaults stringForKey:@"reportActiveTitle"];
    if (interrupted) {
        [reportDefaults setObject:interrupted forKey:@"reportInterruptedTitle"];
        [reportDefaults removeObjectForKey:@"reportActiveTitle"];
    }
    stop=false; running=false; gameLoaded=false; sessionGeneration=0; framePending[0]=false; framePending[1]=false;
    fastForwardToggled=false; fastForwardHeld=false;
    top=[UIImageView new]; bottom=[UIImageView new];
    top.backgroundColor=bottom.backgroundColor=UIColor.blackColor;
    top.contentMode=bottom.contentMode=UIViewContentModeScaleAspectFit;
    [self.view addSubview:top]; [self.view addSubview:bottom];
#ifdef CARA_IOS_GLES
    gpuSurface=[[CaraGPUView alloc] initWithFrame:self.view.bounds];
    displayContainer=[[UIView alloc] initWithFrame:self.view.bounds];
    displayContainer.userInteractionEnabled=NO;
    [self.view addSubview:displayContainer];
    [displayContainer addSubview:gpuSurface];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(displayChanged:) name:CaraDisplayChanged object:nil];
    presentationLink=[CADisplayLink displayLinkWithTarget:[CaraDisplayClock new] selector:@selector(tick:)];
    if (@available(iOS 15.0,*)) presentationLink.preferredFrameRateRange=CAFrameRateRangeMake(60,60,60);
    else presentationLink.preferredFramesPerSecond=60;
    [presentationLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
#endif
    skinArt=[UIImageView new]; skinArt.opaque=NO; skinArt.userInteractionEnabled=NO; [self.view addSubview:skinArt];
    skinBorder=[UIView new];
    skinBorder.userInteractionEnabled=NO;
    skinBorder.layer.borderColor=[UIColor colorWithRed:23./255 green:35./255 blue:27./255 alpha:1].CGColor;
    skinBorder.layer.borderWidth=1;
    skinBorder.layer.cornerRadius=40;
    skinBorder.layer.cornerCurve=kCACornerCurveContinuous;
    [self.view addSubview:skinBorder];
    skinControls=[[CaraSkinControls alloc] initWithFrame:CGRectZero]; [self.view addSubview:skinControls];
    __weak EmulatorController* weakSelf=self;
    const char* inputLock=std::getenv("CARA_BENCHMARK_INPUT_LOCK");
    const bool benchmarkInputLock=std::getenv("CARA_BENCHMARK_FRAMES") && inputLock && std::strcmp(inputLock,"1")==0;
    inputHub=[[CaraInputHub alloc] initWithDefaults:NSUserDefaults.standardUserDefaults];
    menuNavigation=[CaraMenuNavigation new];
    inputHub.navigationPressed=^(NSString* button) {
        EmulatorController* c=weakSelf;
        if (!c || c->backgroundAt>0 || c->openingGame) return;
        UIViewController* root=c.presentedViewController;
        if (!root && c->libraryVisible) root=c->libraryNavigation;
        if (root) [c->menuNavigation press:button from:root];
    };
    stylusCursor=[[UIView alloc] initWithFrame:CGRectMake(0,0,16,16)];
    stylusCursor.hidden=YES;
    stylusCursor.userInteractionEnabled=NO;
    stylusCursor.layer.cornerRadius=8;
    stylusCursor.layer.borderColor=UIColor.whiteColor.CGColor;
    stylusCursor.layer.borderWidth=2;
    stylusCursor.layer.shadowOpacity=1;
    stylusCursor.layer.shadowRadius=2;
    stylusCursor.layer.shadowOffset=CGSizeZero;
    [self.view addSubview:stylusCursor];
    inputHub.stylusEnabled=[NSUserDefaults.standardUserDefaults boolForKey:@"rightStickStylus"];
    inputHub.inputChanged=^(NSSet<NSString*>* pressed,CGPoint circle,CGPoint cstick) {
        EmulatorController* controller=weakSelf; if (!controller) return;
        [controller refreshStylus];
        if (controller->libraryVisible) {
            if (controller->emuWindow) controller->emuWindow->touch=-1;
            return;
        }
        // Scripted benchmarks own game inputs; the menu remains available.
        if (benchmarkInputLock && controller->running) return;
        static NSDictionary<NSString*,NSNumber*>* codes;
        static dispatch_once_t once;
        dispatch_once(&once,^{ codes=@{@"a":@(Settings::NativeButton::A),@"b":@(Settings::NativeButton::B),@"x":@(Settings::NativeButton::X),@"y":@(Settings::NativeButton::Y),@"up":@(Settings::NativeButton::Up),@"down":@(Settings::NativeButton::Down),@"left":@(Settings::NativeButton::Left),@"right":@(Settings::NativeButton::Right),@"l":@(Settings::NativeButton::L),@"r":@(Settings::NativeButton::R),@"zl":@(Settings::NativeButton::ZL),@"zr":@(Settings::NativeButton::ZR),@"start":@(Settings::NativeButton::Start),@"select":@(Settings::NativeButton::Select)}; });
        uint32_t mask=0;
        for (NSString* name in pressed) if (codes[name]) mask|=uint32_t(1)<<[codes[name] unsignedIntValue];
        const uint32_t before=controller->uiButtonMask;
        for (unsigned i=0;i<Settings::NativeButton::NumButtons;++i) {
            if ((mask & ~before) & (uint32_t(1)<<i)) buttons.Press(i);
            if ((before & ~mask) & (uint32_t(1)<<i)) buttons.Release(i);
        }
        controller->uiButtonMask=mask;
        circleX=float(circle.x); circleY=float(circle.y); cstickX=float(cstick.x); cstickY=float(cstick.y);
        CGPoint touch=controller->inputHub.touchPoint;
        if (controller->emuWindow) controller->emuWindow->touch=touch.x<0 ? -1 : int(unsigned(touch.x) | (unsigned(touch.y)<<16));
    };
    skinControls.inputChanged=^(NSSet<NSString*>* pressed,CGPoint circle,CGPoint cstick,CGPoint touch) { EmulatorController* c=weakSelf; [c touchFeedback:pressed actions:NO]; if(c) [c->inputHub updateSurface:@"skin" buttons:pressed circle:circle cstick:cstick touch:touch]; };
    [self installHandheldOptions];
    skinControls.menuPressed=^{ [weakSelf showMenu]; };
    actionControls=[[CaraActionControls alloc] initWithFrame:CGRectZero]; [self.view addSubview:actionControls];
    actionControls.inputChanged=^(NSSet<NSString*>* pressed,CGPoint circle,CGPoint cstick) { EmulatorController* c=weakSelf; [c touchFeedback:pressed actions:YES]; if(c) [c->inputHub updateSurface:@"actions" buttons:pressed circle:circle cstick:cstick touch:CGPointMake(-1,-1)]; };
    inputHub.commandChanged=^(NSString* command,BOOL down) {
        EmulatorController* controller=weakSelf;
        if (!controller) return;
        if (down && [command isEqual:@"menu"]) [controller showMenu];
        if ([command isEqual:@"fastForward"]) {
            controller->fastForwardHeld=down;
            dispatch_async(dispatch_get_main_queue(), ^{ [controller updateFastForwardButton]; });
        }
    };
    performanceHUD=[[CaraStatsView alloc] initWithFrame:CGRectZero]; [self.view addSubview:performanceHUD];
    deviceStatusHUD=[CaraDeviceStatusView new];
    deviceStatusHUD.hidden=YES;
    [self.view addSubview:deviceStatusHUD];
    fastForwardButton=[UIButton buttonWithType:UIButtonTypeSystem];
    fastForwardButton.configuration=[UIButtonConfiguration tintedButtonConfiguration];
    [fastForwardButton setTitle:@"FF" forState:UIControlStateNormal];
    fastForwardButton.titleLabel.font=[UIFont monospacedSystemFontOfSize:13 weight:UIFontWeightBold];
    fastForwardButton.accessibilityIdentifier=@"fast-forward-button";
    fastForwardButton.hidden=YES;
    [fastForwardButton addTarget:self action:@selector(toggleFastForward) forControlEvents:UIControlEventTouchUpInside];
    [self.view addSubview:fastForwardButton];
#ifdef CARA_IOS_GLES
    movieButton=[UIButton buttonWithType:UIButtonTypeSystem];
    movieButton.accessibilityIdentifier=@"gameplay-record-button";
    movieButton.hidden=YES;
    [movieButton addTarget:self action:@selector(toggleMovie) forControlEvents:UIControlEventTouchUpInside];
    [self.view addSubview:movieButton];
#endif
    status=[UILabel new]; status.text=@"Stopped";
    status.font=[UIFont monospacedDigitSystemFontOfSize:13 weight:UIFontWeightMedium]; status.textColor=[UIColor colorWithRed:.7 green:.8 blue:.7 alpha:1];
    status.numberOfLines=2; status.userInteractionEnabled=NO; status.hidden=YES;
    statusIndicator=[CaraSessionIndicator new]; [self.view addSubview:statusIndicator];
    menuFallback=[UIButton buttonWithType:UIButtonTypeSystem]; menuFallback.configuration=[UIButtonConfiguration filledButtonConfiguration];
    [menuFallback setTitle:@"Menu" forState:UIControlStateNormal]; [menuFallback addTarget:self action:@selector(showMenu) forControlEvents:UIControlEventTouchUpInside]; [self.view addSubview:menuFallback];
    [self reloadSelectedSkins];
    suspendTask = UIBackgroundTaskInvalid;
    pendingSuspendTask = UIBackgroundTaskInvalid;
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(syncFeedbackChanged:) name:CaraSaveSyncDidChangeNotification object:nil];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(controllerInputChanged:)
        name:CaraInputHubDidChangeNotification object:inputHub];
    NSString* launchROM=[[NSUserDefaults.standardUserDefaults volatileDomainForName:NSArgumentDomain] objectForKey:@"rom"];
    if (!launchROM.length && !std::getenv("CARA_OPEN_RECENT") && !std::getenv("CARA_BENCHMARK_FRAMES")) {
        [self showLibrary];
    }
    if (!std::getenv("CARA_BENCHMARK_FRAMES")) {
        __weak EmulatorController* owner=self;
        cloudFeedbackTimer=[NSTimer scheduledTimerWithTimeInterval:15 repeats:YES block:^(NSTimer* timer) {
            EmulatorController* controller=owner; if (!controller) { [timer invalidate]; return; }
            [controller->saveSync refreshCloudStatus]; [controller->stateSync refreshCloudStatus];
            if (controller->libraryVisible && !controller->running && !controller->openingGame &&
                !controller->backgroundAt && !controller->stateSync.busy && !controller.presentedViewController &&
                controller.view.window.windowScene.activationState==UISceneActivationStateForegroundActive)
                [controller->saveSync checkIdleSaves];
        }];
    }
}
- (void)scanLibraryFigure {
    if (running || openingGame) { [self resumeFromMenu]; return; }
    if (!figureReader) figureReader=[CaraFigureReader new];
    __weak EmulatorController* owner=self;
    [figureReader begin:^(const Cara::iOS::FigureIdentity* figure,NSString* error){
        if (!figure) {
            if (error.length) [owner shellError:@"Reader unavailable" message:error];
            else [owner resumeFromMenu];
            return;
        }
        CaraFigureCard* card=[CaraFigureCard new];
        card.modelKey=CaraModelKey(figure->model);
        card.modalInPresentation=YES;
        card.finished=^(BOOL again){
            if (again) [owner scanLibraryFigure]; else [owner resumeFromMenu];
        };
        [owner presentViewController:card animated:YES completion:nil];
    }];
}
- (void)scanFigure {
    if (!figureReader) figureReader=[CaraFigureReader new];
    __weak EmulatorController* owner=self;
    const auto generation=sessionGeneration;
    [figureReader begin:^(const Cara::iOS::FigureIdentity* figure,NSString* error){
        EmulatorController* c=owner;
        if (!c || generation!=c->sessionGeneration || c->stop || !c->gameLoaded) return;
        if (figure) {
            std::lock_guard lock(c->figureLock);
            c->pendingFigure=*figure;
            c->figureCommand.store(1,std::memory_order_release);
        }
        if (error.length) {
            UIAlertController* alert=[UIAlertController alertControllerWithTitle:@"Scan unavailable" message:error preferredStyle:UIAlertControllerStyleAlert];
            [alert addAction:[UIAlertAction cara_actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:^(UIAlertAction*){ [owner resumeFromMenu]; }]];
            [c presentViewController:alert animated:YES completion:nil];
        } else [c resumeFromMenu];
    }];
}
#include "handheld_controls.inc"

- (void)updateFastForwardButton {
    const BOOL active=fastForwardToggled.load() || fastForwardHeld.load();
    fastForwardButton.selected=active;
    fastForwardButton.tintColor=active?[UIColor colorWithRed:1 green:.55 blue:.18 alpha:1]:
        [UIColor colorWithRed:.77 green:.79 blue:.70 alpha:1];
    fastForwardButton.accessibilityLabel=active?@"Fast Forward on":@"Fast Forward off";
    fastForwardButton.accessibilityHint=@"Double tap to toggle fast forward.";
}
- (void)toggleFastForward {
    if (!running || stop || !gameLoaded || !speedLimitEnabled.load()) return;
    fastForwardToggled=!fastForwardToggled.load();
    [self updateFastForwardButton];
}
- (void)layoutFastForwardButton {
    const CGRect safe=UIEdgeInsetsInsetRect(self.view.bounds,self.view.safeAreaInsets);
    const CGRect badge=deviceStatusHUD.frame;
    const CGRect button=CGRectMake(CGRectGetMinX(badge)-46,CGRectGetMidY(badge)-18,40,36);
    fastForwardButton.frame=button;
    fastForwardButton.hidden=libraryVisible || menuVisible ||
        [self sessionPresentation]!=Cara::SessionPresentation::Running ||
        (deviceStatusHUD.hidden && deviceStatusHUD.preferredWidth>0) ||
        ![NSUserDefaults.standardUserDefaults boolForKey:@"fastForwardButtonEnabled"] ||
        !running || stop || !gameLoaded || !speedLimitEnabled.load() ||
        !CGRectContainsRect(safe,button) || CGRectIntersectsRect(button,top.frame) ||
        CGRectIntersectsRect(button,bottom.frame) ||
        (!performanceHUD.hidden && CGRectIntersectsRect(button,performanceHUD.frame)) ||
        (!menuFallback.hidden && CGRectIntersectsRect(button,menuFallback.frame));
    [self updateFastForwardButton];
}
- (void)layoutPadDeviceStatusForMetrics:(CGRect)metrics indicator:(CGRect)indicator {
    const CGRect safe=UIEdgeInsetsInsetRect(self.view.bounds,self.view.safeAreaInsets);
    const CGFloat width=MIN(deviceStatusHUD.preferredWidth,MAX(0,CGRectGetWidth(safe)-16));
    CGRect badge=CGRectMake(CGRectGetMaxX(safe)-8-width,CGRectGetMinY(safe)+6,width,26);
    if (!CGRectIsNull(metrics) && !CGRectIsEmpty(metrics)) {
        // Mirror the outside edge of the complete FPS panel, including its status light.
        const CGFloat inset=MAX(0,CGRectGetMinX(CGRectUnion(indicator,metrics))-CGRectGetMinX(safe));
        badge.origin.x=MAX(CGRectGetMinX(safe),CGRectGetMaxX(safe)-inset-width);
        badge.origin.y=CGRectGetMinY(metrics);
        badge.size.height=CGRectGetHeight(metrics);
    }
    if (!menuFallback.hidden && CGRectIntersectsRect(badge,menuFallback.frame)) {
        const CGFloat left=CGRectGetMinX(menuFallback.frame)-8-width;
        if (left>=CGRectGetMinX(safe) && (CGRectIsNull(metrics) || left>=CGRectGetMaxX(metrics)+8))
            badge.origin.x=left;
        else
            badge.origin.y=CGRectGetMaxY(menuFallback.frame)+4;
    }
    deviceStatusHUD.frame=badge;
    deviceStatusHUD.hidden=width<=0 || libraryVisible || menuVisible ||
        [self sessionPresentation]!=Cara::SessionPresentation::Running;
    deviceStatusHUD.monitoring=!deviceStatusHUD.hidden;
    [self layoutFastForwardButton];
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    [self updateDeviceSensors];
    [deviceStatusHUD reloadPreferences];
    statusIndicator.hidden=[NSUserDefaults.standardUserDefaults boolForKey:@"hideStatusLight"];
    libraryNavigation.view.frame=self.view.bounds;
#ifdef CARA_IOS_GLES
    UIView* external=CaraExternalHost;
    if (CGRectIsEmpty(external.safeAreaLayoutGuide.layoutFrame)) external=nil;
    UIView* host=external?:self.view;
    if (displayContainer.superview!=host) {
        if (external) [external addSubview:displayContainer];
        else [self.view insertSubview:displayContainer belowSubview:skinArt];
    }
    displayContainer.frame=host.bounds;
    gpuSurface.frame=displayContainer.bounds;
#ifdef CARA_PRIVATE_MOTION
    motionSurface.frame=displayContainer.bounds;
#endif
    gpuSurface.contentScaleFactor=host.window.windowScene.screen.scale?:UIScreen.mainScreen.scale;
#ifdef CARA_PRIVATE_IOS_METAL_LCD
    metalLcdSurface.frame=displayContainer.bounds;
    metalLcdSurface.contentScaleFactor=gpuSurface.contentScaleFactor;
#endif
#endif
    const BOOL landscape=self.view.bounds.size.width>self.view.bounds.size.height;
    const BOOL physicalSkin=[self usesPhysicalControllerSkin];
    CaraSkin* selected=physicalSkin?(landscape?controllerLandscapeSkin:controllerPortraitSkin):
        (landscape?landscapeSkin:portraitSkin);
    if (selected!=activeSkin) { activeSkin=selected; skinControls.skin=selected; currentRepresentation=nil; }
    NSDictionary* rep=[activeSkin representationForPad:UIDevice.currentDevice.userInterfaceIdiom==UIUserInterfaceIdiomPad landscape:landscape];
    const BOOL defaultControllerSkin=physicalSkin && !rep;
    if (defaultControllerSkin) rep=CaraControllerSkinRepresentation(landscape);
    BOOL actionsEnabled=!physicalSkin && [actionLayout[@"enabled"] boolValue];
    menuFallback.hidden=rep && !actionsEnabled && CaraSkinHasTouchMenu(rep);
    if (actionsEnabled) menuFallback.frame=CGRectMake(self.view.safeAreaInsets.left+16,self.view.safeAreaInsets.top+8,100,44);
    skinBorder.hidden=actionsEnabled || ![rep[@"caraViewportBorder"] isEqual:@YES];
    skinBorder.frame=CGRectInset(self.view.bounds,4,4);
    skinArt.hidden=actionsEnabled; actionControls.hidden=!actionsEnabled;
    if (!rep) {
        menuFallback.frame=CGRectMake(24,48,120,44);
        if (self.traitCollection.userInterfaceIdiom==UIUserInterfaceIdiomPad)
            [self layoutPadDeviceStatusForMetrics:CGRectNull indicator:CGRectNull];
        else {
            deviceStatusHUD.hidden=YES;
            deviceStatusHUD.monitoring=NO;
        }
        fastForwardButton.hidden=YES;
        return;
    }
    if (rep!=currentRepresentation) {
        currentRepresentation=rep;
        if (actionsEnabled) {
            NSMutableDictionary* touchRepresentation=[rep mutableCopy]; NSMutableArray* items=[NSMutableArray new];
            for (NSDictionary* item in rep[@"items"]) if ([item[@"inputs"] isKindOfClass:NSDictionary.class] && [item[@"inputs"][@"x"] isEqual:@"touchScreenX"]) [items addObject:item];
            touchRepresentation[@"items"]=items; skinControls.representation=touchRepresentation;
        } else skinControls.representation=rep;
        skinArt.image=skinControls.artwork;
        BOOL circle=NO;
        for (NSDictionary* item in rep[@"items"]) if ([item[@"inputs"] isKindOfClass:NSDictionary.class] && [item[@"inputs"][@"x"] isEqual:@"circlePadX"]) circle=YES;
        digitalToCircle=actionsEnabled?NO:!circle;
    }
    if (physicalSkin) digitalToCircle=!inputHub.controllerHasCirclePad;
    CGSize mapping=CGSizeMake([rep[@"mappingSize"][@"width"] doubleValue],[rep[@"mappingSize"][@"height"] doubleValue]);
    CGRect safe=UIEdgeInsetsInsetRect(self.view.bounds,self.view.safeAreaInsets);
    CGRect canvas=CaraAspectFit(mapping,safe);
    if (!menuFallback.hidden && !actionsEnabled) menuFallback.frame=CGRectMake(CGRectGetMaxX(safe)-108,CGRectGetMinY(safe)+12,92,44);
    if (!CGSizeEqualToSize(lastSkinSize,canvas.size)) { [self resetSkinInput]; lastSkinSize=canvas.size; }
    actionControls.frame=canvas;
    NSString* variant=actionsEnabled?(landscape?@"landscape":@"portrait"):nil;
    if (actionVariant!=variant && ![actionVariant isEqual:variant]) {
        actionVariant=variant; actionControls.controls=variant?actionLayout[variant]:@[];
    }
    skinArt.frame=canvas; skinControls.frame=canvas; [skinControls setNeedsDisplay];
    const auto convert=[&](CGRect r) { return CGRectMake(canvas.origin.x+r.origin.x/mapping.width*canvas.size.width,canvas.origin.y+r.origin.y/mapping.height*canvas.size.height,r.size.width/mapping.width*canvas.size.width,r.size.height/mapping.height*canvas.size.height); };
    CaraScreenPair pair={convert(skinControls.upperScreen),convert(skinControls.lowerScreen)};
    BOOL custom=CaraDecodePair([NSUserDefaults.standardUserDefaults arrayForKey:CaraScreenKey(inputHub.controllerConnected?1:0,landscape)],safe,pair);
    top.frame=pair.upper; bottom.frame=pair.lower;
    CGRect touchFrame=CGRectZero;
    if (custom && !CGRectIsEmpty(canvas)) {
        UIBezierPath* path=[UIBezierPath bezierPathWithRect:skinArt.bounds];
        for (CGRect screen : (CGRect[]){pair.upper,pair.lower})
            [path appendPath:[UIBezierPath bezierPathWithRect:CGRectOffset(screen,-canvas.origin.x,-canvas.origin.y)]];
        CAShapeLayer* mask=[CAShapeLayer layer]; mask.path=path.CGPath; mask.fillRule=kCAFillRuleEvenOdd;
        skinArt.layer.mask=mask;
        CGFloat sx=mapping.width/canvas.size.width,sy=mapping.height/canvas.size.height;
        touchFrame=CGRectMake((pair.lower.origin.x-canvas.origin.x)*sx,(pair.lower.origin.y-canvas.origin.y)*sy,
            pair.lower.size.width*sx,pair.lower.size.height*sy);
    } else skinArt.layer.mask=nil;
    if (!CGRectEqualToRect(touchFrame,skinControls.customTouchScreen)) {
        [skinControls reset]; skinControls.customTouchScreen=touchFrame;
    }
    [self refreshStylus];
    const BOOL phone=self.traitCollection.userInterfaceIdiom==UIUserInterfaceIdiomPhone;
    const CGRect skinMenu=phone?CaraSkinTouchMenuFrame(rep):CGRectNull;
    const CGRect phoneMenu=CGRectIsNull(skinMenu)?CGRectNull:convert(skinMenu);
    if (actionsEnabled && !CGRectIsNull(phoneMenu)) menuFallback.frame=phoneMenu;

    CGRect statsFrame=CaraSkinRect(rep[@"caraStatsFrame"]);
    if (statsFrame.size.width<=0 || statsFrame.size.height<=0) statsFrame=CGRectMake(52,50,430,102);
    const CaraHUDLayout hud=CaraSkinHUDLayout(rep,canvas);
    performanceHUD.frame=hud.metrics;
    NSString* statsKey=landscape?@"landscapeStatsVisible":@"portraitStatsVisible";
    performanceHUD.hidden=[NSUserDefaults.standardUserDefaults objectForKey:statsKey] && ![NSUserDefaults.standardUserDefaults boolForKey:statsKey];
    if (self.traitCollection.userInterfaceIdiom==UIUserInterfaceIdiomPad) {
        [self layoutPadDeviceStatusForMetrics:hud.metrics indicator:hud.indicator];
    } else if (deviceStatusHUD) {
        CGRect visibleMenu=menuFallback.hidden?phoneMenu:menuFallback.frame;
        const CGFloat right=CGRectIsNull(visibleMenu)?CGRectGetMaxX(canvas)-12:CGRectGetMinX(visibleMenu)-8;
        const CGFloat width=MIN(124,deviceStatusHUD.preferredWidth);
        CGRect badge=CGRectMake(right-width,MAX(CGRectGetMinY(canvas)+12,CGRectGetMinY(hud.metrics)),width,26);
        const BOOL fits=CGRectContainsRect(safe,badge) &&
            !CGRectIntersectsRect(badge,top.frame) && !CGRectIntersectsRect(badge,bottom.frame) &&
            (performanceHUD.hidden || !CGRectIntersectsRect(badge,hud.metrics));
        deviceStatusHUD.frame=badge;
        deviceStatusHUD.hidden=width<=0 || !fits || [self sessionPresentation]!=Cara::SessionPresentation::Running;
        deviceStatusHUD.monitoring=!deviceStatusHUD.hidden;
        [self layoutFastForwardButton];
    }
    const CGFloat portraitStatusY=mapping.height-(defaultControllerSkin?90:170);
    const CGRect messageFrame=CaraSkinRect(rep[@"caraMessageFrame"]);
    const BOOL hasMessageFrame=!CGRectIsNull(messageFrame) && !CGRectIsEmpty(messageFrame) &&
        CGRectContainsRect(CGRectMake(0,0,mapping.width,mapping.height),messageFrame);
    status.frame=hasMessageFrame ? convert(messageFrame) :
        landscape ? convert(CGRectMake(statsFrame.origin.x,CGRectGetMaxY(statsFrame)+8,statsFrame.size.width,54)) :
                    convert(CGRectMake((mapping.width-600)/2,portraitStatusY,600,48));
    status.numberOfLines=landscape && !hasMessageFrame ? 2 : 1;
    statusIndicator.frame=hud.indicator;
    status.adjustsFontSizeToFitWidth=YES; status.minimumScaleFactor=0.7;
#ifdef CARA_IOS_GLES
    [self layoutMovieButton];
    const auto upscale =
        Cara::LCDUpscaleFactor(
        [CaraEmulationValue(@"losslessScreenScale") integerValue]);
    if (external) {
        CGRect area=external.safeAreaLayoutGuide.layoutFrame;
        pair=CaraDefaultPair(area);
        CaraDecodePair([NSUserDefaults.standardUserDefaults arrayForKey:CaraScreenKey(2,area.size.width>area.size.height)],area,pair);
    }
    if (emuWindow) emuWindow->SetDisplayLayout(pair.upper, pair.lower, host.bounds.size,
                                              gpuSurface.contentScaleFactor, upscale);
#endif
}
- (NSUInteger)maximumSpeedPercent { return maximumSpeedLimit.load(); }
- (void)setMaximumSpeedPercent:(NSUInteger)percent {
    if (!CaraCanTuneEmulation() || [[NSUserDefaults.standardUserDefaults stringForKey:@"playMode"] isEqual:@"accuracy"]) return;
    const unsigned value=unsigned(std::clamp<NSUInteger>(percent,Cara::FramePacer::MinSpeedPercent,Cara::FramePacer::MaxSpeedPercent));
    [NSUserDefaults.standardUserDefaults setInteger:value forKey:@"maximumSpeedPercent"];
    [self applySavedPlayPolicy];
}
- (void)showMaximumSpeed {
    UIAlertController* limits=[UIAlertController alertControllerWithTitle:@"Maximum speed" message:@"Limits game speed. 100% is the default." preferredStyle:UIAlertControllerStyleAlert];
    for (NSUInteger percent : {100u,105u,125u,150u,200u}) {
        NSString* title=[NSString stringWithFormat:@"%@%lu%%%@",maximumSpeedLimit.load()==percent?@"✓ ":@"",(unsigned long)percent,percent==100?@" (Default)":@""];
        [limits addAction:[UIAlertAction cara_actionWithTitle:title style:UIAlertActionStyleDefault handler:^(UIAlertAction* action) {
            [self setMaximumSpeedPercent:percent]; [self resumeFromMenu];
        }]];
    }
    [limits addAction:[UIAlertAction cara_actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:^(UIAlertAction* action) { [self resumeFromMenu]; }]];
    [self presentViewController:limits animated:YES completion:nil];
}
- (Cara::SessionPresentation)sessionPresentation {
    return Cara::ResolveSessionPresentation(openingGame,running.load(),gameLoaded.load(),stop.load(),paused.load(),sessionFailure!=nil);
}
- (void)updateDeviceSensors {
    if (std::getenv("CARA_BENCHMARK_FRAMES")) return;
    UIWindowScene* scene=self.view.window.windowScene;
    if (!scene) {
        Cara::SetIOSDeviceSensorContext(false,UIInterfaceOrientationUnknown);
        return;
    }
    UIInterfaceOrientation orientation;
    if (@available(iOS 26.0,*)) orientation=scene.effectiveGeometry.interfaceOrientation;
    else orientation=scene.interfaceOrientation;
    Cara::SetIOSDeviceSensorContext([self sessionPresentation]==Cara::SessionPresentation::Running &&
        !menuVisible && !libraryVisible && scene.activationState==UISceneActivationStateForegroundActive,orientation);
}
- (void)trackCurrentGame {
    if (!libraryStore || std::getenv("CARA_BENCHMARK_FRAMES")) return;
    BOOL active=running && gameLoaded && !stop && !paused && backgroundAt<=0 && !libraryVisible && !menuVisible;
    [libraryStore trackPlayingGame:active?gameURL:nil uptime:NSProcessInfo.processInfo.systemUptime];
}
- (void)updateSessionPresentation {
    [self trackCurrentGame];
    const auto state=[self sessionPresentation];
    [self updateDeviceSensors];
    if (deviceStatusHUD) {
        if (state!=Cara::SessionPresentation::Running) {
            deviceStatusHUD.hidden=YES;
            deviceStatusHUD.monitoring=NO;
            fastForwardButton.hidden=YES;
        } else {
            [self.view setNeedsLayout];
        }
    }
    const auto overlay=Cara::OverlayPolicy(state==Cara::SessionPresentation::Running,libraryVisible,menuVisible,backgroundAt>0,[self relayKeepsRunning]);
    if (!overlay.accept_game_input) movieButton.hidden=YES;
    const BOOL acceptsInput=overlay.accept_game_input;
    BOOL wasAcceptingInput=inputHub.active; inputHub.active=acceptsInput;
    if (acceptsInput || backgroundAt>0) [menuNavigation reset];
    if (wasAcceptingInput && !acceptsInput) [self resetSkinInput];
    actionControls.userInteractionEnabled=overlay.accept_game_input;
    NSString* label=[NSString stringWithUTF8String:Cara::SessionPresentationLabel(state)];
    if (state==Cara::SessionPresentation::Failed) label=sessionFailure;
    else if (sessionNotice && !Cara::ClearSessionPresentation(state)) label=[label stringByAppendingFormat:@" · %@",sessionNotice];
    status.text=label;
    const auto light=state==Cara::SessionPresentation::Running?CaraStatusLightGreen:
        state==Cara::SessionPresentation::Failed?CaraStatusLightRed:
        state==Cara::SessionPresentation::Stopped?CaraStatusLightDim:CaraStatusLightAmber;
    [statusIndicator updateLight:light accessibilityStatus:label];
    if (Cara::ClearSessionPresentation(state)) {
        top.image=nil; bottom.image=nil;
        [performanceHUD showInactiveGuestClock:fixedGuestClock.load() adaptive:adaptiveCPU.load()];
    }
#ifdef CARA_IOS_GLES
    gpuSurface.hidden=Cara::ClearSessionPresentation(state);
#ifdef CARA_PRIVATE_MOTION
    [motionSurface setPlaying:state==Cara::SessionPresentation::Running];
    if (gpuSurface.hidden) motionSurface.hidden=YES;
#endif
#ifdef CARA_PRIVATE_IOS_METAL_LCD
    metalLcdSurface.hidden = gpuSurface.hidden;
#endif
    presentationLink.paused=state!=Cara::SessionPresentation::Running;
#endif
}
- (BOOL)relayKeepsRunning {
    if(!relayClient) return NO;
    const auto state=relayClient->GetStatus().state;
    return state==Network::RelayClient::State::Connecting || state==Network::RelayClient::State::Connected;
}
- (void)applyInterfacePausePolicy {
    const auto policy=Cara::OverlayPolicy(running,libraryVisible,menuVisible,backgroundAt>0,[self relayKeepsRunning]);
    modalPaused=policy.pause_guest; paused=modalPaused;
    AudioCore::SetIOSAudioPaused(modalPaused || stop || !running);
    [self updateSessionPresentation];
}
- (void)resumeFromMenu {
    menuVisible=NO;
    [self applyInterfacePausePolicy];
}
- (void)presentViewController:(UIViewController*)controller animated:(BOOL)animated completion:(void (^)(void))completion {
    menuVisible=YES;
    [self applyInterfacePausePolicy];
    [self resetSkinInput];
    [super presentViewController:controller animated:animated completion:completion];
}
- (void)presentGuestKeyboard:(UIAlertController*)keyboard {
    // The ordinary modal path pauses the guest. SWKBD must keep its applet
    // polling until the player chooses an answer, so bypass that pause here.
    if (stop || !running) return;
    UIViewController* current=self.presentedViewController;
    if ([current isKindOfClass:UIAlertController.class]) {
        [current dismissViewControllerAnimated:NO completion:^{
            if (!stop && running)
                [super presentViewController:keyboard animated:YES completion:nil];
        }];
    } else if (current) {
        [current presentViewController:keyboard animated:YES completion:nil];
    } else {
        [super presentViewController:keyboard animated:YES completion:nil];
    }
}
- (void)ensureLibrary {
    if (libraryStore) return;
    NSURL* documents=[NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].firstObject;
    libraryStore=[[CaraLibraryStore alloc] initWithDocuments:documents defaults:NSUserDefaults.standardUserDefaults];
    libraryStore.playableCiaID=^NSString*(NSURL* file) {
        const auto game = Frontend::Apple::InspectCia(file.fileSystemRepresentation);
        if (game.kind != Frontend::Apple::CiaKind::Game || !game.title) return nil;
        return [NSString stringWithFormat:@"%016llX", (unsigned long long)game.title];
    };
}
- (void)showLibrary {
    if (openingGame) return;
    [self ensureLibrary];

    if (!libraryController) {
        libraryController=[CaraLibraryController new]; libraryController.store=libraryStore;
        __weak EmulatorController* owner=self;
        libraryController.checkGameFile=^(NSURL* url, UIViewController* presenter) {
            if (!presenter || presenter.presentedViewController) return;
            UIAlertController* alert=[UIAlertController alertControllerWithTitle:@"Checking file…"
                message:url.lastPathComponent preferredStyle:UIAlertControllerStyleAlert];
            [presenter presentViewController:alert animated:YES completion:^{
                EmulatorController* c=owner;
                CaraInspectGameFile(c ? c->libraryStore : nil,url,NO,nullptr,^(NSString* issue) {
                    if (!issue && c) {
                        if ([presenter isKindOfClass:CaraSettingsController.class]) [(CaraSettingsController*)presenter refresh];
                        [c->libraryController reloadLibrary];
                    }
                    alert.title=issue ? @"Game file issue" : @"File recognized";
                    alert.message=issue ?: @"The game headers passed inspection. This check doesn’t test gameplay.";
                    [alert addAction:[UIAlertAction cara_actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:nil]];
                });
            }];
        };
        libraryController.startFresh=^(NSURL* url) {
            EmulatorController* c=owner;
            if (!c || c->openingGame || c->confirmingArchive) return;
            c->pendingLibraryState=CaraFreshStartSelection;
            [c openGameURL:url];
        };
        libraryController.openGame=^(NSURL* url) { EmulatorController* c=owner; if(c) c->pendingLibraryState=nil; [owner openGameURL:url]; };
        libraryController.addGame=^{ EmulatorController* controller=owner; if (!controller) return; controller->pickingSkin=NO; [controller openROM]; };
        libraryController.chooseFolder=^{ [owner chooseROMsFolder]; };
        libraryController.showSettings=^{ [owner showFullSettings]; };
        libraryController.statesForGame=^NSArray*(NSURL* url) { return [owner libraryStatesForGame:url]; };
#if defined(CARA_IOS_ONLINE_ROOMS) && !defined(CARA_IOS_DISABLE_PUBLIC_SHARING)
        libraryController.onlineRooms=^(NSURL* url, UINavigationController* navigation) {
            [owner showOnlineRoomsForGame:url navigation:navigation];
        };
#endif
        libraryController.startFromState=^(NSURL* url,NSString* filename) { EmulatorController* c=owner; if(!c) return; c->pendingLibraryState=filename; [c openGameURL:url]; };
        libraryController.gameSettings=^(NSURL* url) { EmulatorController* c=owner; if (c) [c showGameSettings:url navigation:(UINavigationController*)c->libraryController.presentedViewController]; };
        libraryController.clearGameSettings=^(NSURL* url) { EmulatorController* c=owner; if(!c) return; [c->libraryStore setMetadata:@{@"overrides":@{},@"actionLayout":CaraNewActionLayout()} forGame:url]; if([c->gameURL.URLByStandardizingPath isEqual:url.URLByStandardizingPath]) { [c reloadActionLayout]; CaraGameOverrides=nil; [c applySavedPlayPolicy]; c->stretchAudio=[CaraEmulationValue(@"audioStretching") boolValue]; c->stretchAudioDirty=true; } };
        libraryController.gameFileInUse=^BOOL(NSURL* url) { EmulatorController* c=owner; return c && (c->running || c->openingGame) && [url.URLByStandardizingPath isEqual:c->gameURL.URLByStandardizingPath]; };
        libraryController.resumeGame=^{ [owner hideLibrary]; };
        libraryNavigation=[[UINavigationController alloc] initWithRootViewController:libraryController];
        [self addChildViewController:libraryNavigation]; libraryNavigation.view.frame=self.view.bounds;
        libraryNavigation.view.autoresizingMask=UIViewAutoresizingFlexibleWidth|UIViewAutoresizingFlexibleHeight;
        [self.view addSubview:libraryNavigation.view]; [libraryNavigation didMoveToParentViewController:self];
    }
    libraryVisible=YES; [self applyInterfacePausePolicy]; [self resetSkinInput];
    [self updateSessionPresentation];
    libraryNavigation.view.hidden=NO; [self.view bringSubviewToFront:libraryNavigation.view]; libraryController.canResume=running && !stop; libraryController.activeGameURL=gameURL;
    [libraryController reloadLibrary]; [self updateSyncFeedback];
    [self setNeedsStatusBarAppearanceUpdate];
    if (@available(iOS 16.0,*)) [self setNeedsUpdateOfSupportedInterfaceOrientations];
}
- (void)hideLibrary {
    inputHub.active=NO;
    libraryVisible=NO; [nearbyPass stop];
    libraryNavigation.view.hidden=YES; [libraryController suspendArtwork];
    [self resumeFromMenu]; [self setNeedsStatusBarAppearanceUpdate];
    if (@available(iOS 16.0,*)) [self setNeedsUpdateOfSupportedInterfaceOrientations];
}
- (void)shellError:(NSString*)title message:(NSString*)message {
    status.text=message;
    UIAlertController* alert=[UIAlertController alertControllerWithTitle:title message:message preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction cara_actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:^(UIAlertAction* action) { [self resumeFromMenu]; }]];
    [self presentViewController:alert animated:YES completion:nil];
}
- (void)chooseROMsFolder {
    if (running || saveSync.busy || stateSync.busy) { [self shellError:@"ROMs folder" message:@"Stop the game and wait for syncing to finish before changing folders."]; return; }
    pickingROMsFolder=YES;
    UIDocumentPickerViewController* picker=[[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeFolder] asCopy:NO]; picker.delegate=self;
    [self presentViewController:picker animated:YES completion:nil];
}
- (void)syncFeedbackChanged:(NSNotification*)notification {
    if (notification.object==saveSync || notification.object==stateSync) [self updateSyncFeedback];
}
- (void)updateSyncFeedback {
    if (!NSThread.isMainThread) { dispatch_async(dispatch_get_main_queue(),^{ [self updateSyncFeedback]; }); return; }
    [self refreshNearbyStreetPass];
    BOOL busy=saveSync.busy || stateSync.busy;
    CaraSaveSync* attention=nil;
    for (CaraSaveSync* channel in @[saveSync,stateSync]) if ([channel.phase isEqual:@"error"] || [channel.phase isEqual:@"conflict"]) { attention=channel; break; }
    libraryController.syncing=busy;
    if (attention) {
        libraryController.syncTitle=[NSString stringWithFormat:@"%@: %@",attention.statesOnly?@"States":@"Saves",attention.status]; libraryController.syncDetail=attention.detail;
    } else if (busy) {
        libraryController.syncTitle=@"Syncing your progress…";
        libraryController.syncDetail=[NSString stringWithFormat:@"Saves: %@ · States: %@",saveSync.status,stateSync.status];
    } else if (!saveSync.enabled && !stateSync.enabled) {
        libraryController.syncTitle=@"Your progress, kept close";
        libraryController.syncDetail=@"Connect iCloud Drive in Settings to sync saves and states.";
    } else {
        libraryController.syncTitle=(saveSync.cloudUploadVerified && stateSync.cloudUploadVerified)?@"Uploaded to iCloud":@"Saves & states";
        libraryController.syncDetail=[NSString stringWithFormat:@"Saves: %@ · States: %@",saveSync.status,stateSync.status];
    }
    [settingsController refresh];
}
// The guest RTC uses civil hours; preserve the local date across timezone offsets.
static uint32_t PedometerHour(NSCalendar* calendar, NSDate* date) {
    using namespace std::chrono;
    const auto c = [calendar components:NSCalendarUnitYear | NSCalendarUnitMonth |
        NSCalendarUnitDay | NSCalendarUnitHour fromDate:date];
    const auto days = sys_days{year{int(c.year)}/unsigned(c.month)/unsigned(c.day)} -
                      sys_days{year{2000}/January/1};
    return uint32_t(days.count() * 24 + c.hour);
}
static std::filesystem::path PedometerHistoryPath() {
    NSURL* documents = [NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory
        inDomains:NSUserDomainMask].firstObject;
    return std::filesystem::path(documents.fileSystemRepresentation) / "cara/nand/cara-steps.txt";
}
- (void)refreshNearbyStreetPass {
#ifndef CARA_IOS_DISABLE_PUBLIC_SHARING
    if (libraryVisible && !backgroundAt && !running && !openingGame && !saveSync.busy && !stateSync.busy &&
        self.view.window.windowScene.activationState == UISceneActivationStateForegroundActive &&
        [NSUserDefaults.standardUserDefaults boolForKey:@"nearbyStreetPass"]) {
        if (!nearbyPass) nearbyPass = [CaraNearbyStreetPass new];
        [nearbyPass startWithNand:[NSURL fileURLWithFileSystemRepresentation:
            PedometerHistoryPath().parent_path().c_str() isDirectory:YES relativeToURL:nil]];
    } else [nearbyPass stop];
#endif
}
- (void)exportStreetPass {
    NSURL* packet = [[NSURL fileURLWithPath:NSTemporaryDirectory() isDirectory:YES]
        URLByAppendingPathComponent:@"Cara StreetPass.carapass"];
    try {
        const auto count = Service::CECD::ExportStreetPass(PedometerHistoryPath().parent_path(),
            packet.fileSystemRepresentation);
        if (!count) {
            [self shellError:@"StreetPass" message:@"Enable StreetPass inside a game and prepare a public message before exporting."];
            return;
        }
        exportingStreetPass = YES;
        UIDocumentPickerViewController* picker = [[UIDocumentPickerViewController alloc]
            initForExportingURLs:@[packet] asCopy:YES];
        picker.delegate = self;
        [self presentViewController:picker animated:YES completion:nil];
    } catch (const std::exception& e) {
        [self shellError:@"StreetPass export failed" message:[NSString stringWithUTF8String:e.what()]];
    }
}
- (void)chooseStreetPass {
    pickingStreetPass = YES;
    UIDocumentPickerViewController* picker = [[UIDocumentPickerViewController alloc]
        initForOpeningContentTypes:@[UTTypeData] asCopy:NO];
    picker.delegate = self;
    [self presentViewController:picker animated:YES completion:nil];
}
- (void)importStreetPass:(NSURL*)url {
    if (running || openingGame || saveSync.busy || stateSync.busy) {
        [self shellError:@"StreetPass" message:@"Stop the game and let the save sync finish first."];
        return;
    }
    [nearbyPass stop]; openingGame = YES;
    const BOOL access = [url startAccessingSecurityScopedResource];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0), ^{
        NSError* failure = nil;
        __block NSString* detail = nil;
        [[[NSFileCoordinator alloc] initWithFilePresenter:nil] coordinateReadingItemAtURL:url
            options:0 error:&failure byAccessor:^(NSURL* file) {
                try {
                    const auto count = Service::CECD::ImportStreetPass(PedometerHistoryPath().parent_path(),
                        file.fileSystemRepresentation, std::time(nullptr));
                    detail = count ? [NSString stringWithFormat:@"%u new messages delivered.", count]
                                   : @"No new messages for your registered games.";
                } catch (const std::exception& e) {
                    detail = [NSString stringWithUTF8String:e.what()];
                }
            }];
        if (access) [url stopAccessingSecurityScopedResource];
        dispatch_async(dispatch_get_main_queue(), ^{
            self->openingGame = NO; [self refreshNearbyStreetPass];
            [self shellError:@"StreetPass" message:detail ?: failure.localizedDescription];
        });
    });
}
- (void)recordPedometerSteps {
    NSCalendar* calendar = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    try {
        Service::PTM::StepHistory::Record(PedometerHistoryPath(), PedometerHour(calendar, NSDate.date), 100);
        [self shellError:@"Steps recorded" message:@"100 simulated steps will be available on the next game launch."];
    } catch (const std::exception& e) {
        [self shellError:@"Steps unavailable" message:[NSString stringWithUTF8String:e.what()]];
    }
}
- (void)importPedometerSteps {
    CMPedometer* sensor = [CMPedometer new];
    NSCalendar* calendar = [[NSCalendar alloc] initWithCalendarIdentifier:NSCalendarIdentifierGregorian];
    NSDate* now = NSDate.date;
    NSDate* start = [calendar startOfDayForDate:now];
    dispatch_group_t group = dispatch_group_create();
    NSMutableDictionary<NSNumber*,NSNumber*>* counts = [NSMutableDictionary new];
    __block NSError* failure = nil;
    while ([start compare:now] == NSOrderedAscending) {
        NSDate* end = [[start dateByAddingTimeInterval:3600] earlierDate:now];
        NSNumber* hour = @(PedometerHour(calendar, start));
        dispatch_group_enter(group);
        [sensor queryPedometerDataFromDate:start toDate:end withHandler:^(CMPedometerData* sample, NSError* error) {
            dispatch_async(dispatch_get_main_queue(), ^{
                if (error) failure = error;
                else if (sample) counts[hour] = @([counts[hour] unsignedIntValue] + sample.numberOfSteps.unsignedIntValue);
                dispatch_group_leave(group);
            });
        }];
        start = end;
    }
    dispatch_group_notify(group,dispatch_get_main_queue(), ^{
        (void)sensor; // Keep the pedometer alive through all hourly queries.
        if (failure) { [self shellError:@"Steps unavailable" message:failure.localizedDescription]; return; }
        try {
            const auto path = PedometerHistoryPath();
            Common::ProfileActivityLock lock(path.parent_path());
            auto history = Service::PTM::StepHistory::Load(path);
            uint32_t added = 0;
            for (NSNumber* hour in counts) {
                const unsigned count = std::min(65535u, counts[hour].unsignedIntValue);
                if (!count) continue;
                auto& previous = history.hours[hour.unsignedIntValue];
                if (count > previous) { added += count - previous; previous = count; }
            }
            if (added > UINT32_MAX - history.total) throw std::runtime_error("Step total is full");
            if (added) history.Save(path);
            [self shellError:@"Pedometer" message:[NSString stringWithFormat:@"%u new steps for your next game launch.", added]];
        } catch (const std::exception& e) {
            [self shellError:@"Steps unavailable" message:[NSString stringWithUTF8String:e.what()]];
        }
    });
}
#ifdef CARA_IOS_GLES
- (BOOL)movieAvailable {
    return running && gameLoaded && !stop
#ifdef CARA_PRIVATE_IOS_METAL_LCD
        && emuWindow && !emuWindow->native_metal_only
#endif
        && !Cara::Movie::Finishing();
}
- (void)layoutMovieButton {
    movieButton.hidden=YES;
    if (![NSUserDefaults.standardUserDefaults boolForKey:@"recordButtonEnabled"] ||
        menuVisible || libraryVisible || ![self movieAvailable] ||
        [self sessionPresentation]!=Cara::SessionPresentation::Running) return;
    const CGRect safe=CGRectInset(self.view.safeAreaLayoutGuide.layoutFrame,4,4);
    // Prefer an empty spot near the top edge. Allow a translucent overlap on
    // the upper LCD only if the skin leaves no room for a full touch target.
    CGRect fallback=CGRectNull;
    for (int row=0; row<3 && movieButton.hidden; ++row) {
        CGFloat y=row==2?CGRectGetMaxY(safe)-44:CGRectGetMinY(safe)+row*48;
        for (CGFloat x=CGRectGetMaxX(safe)-44; x>=CGRectGetMinX(safe); x-=24) {
            CGRect rect=CGRectMake(x,y,44,44);
            if (!CGRectContainsRect(safe,rect) || CGRectIntersectsRect(rect,bottom.frame)) continue;
            BOOL occupied=NO;
            for (UIView* view in @[fastForwardButton,menuFallback,performanceHUD,deviceStatusHUD,statusIndicator])
                if (!view.hidden && CGRectIntersectsRect(rect,view.frame)) { occupied=YES; break; }
            if (occupied) continue;
            for (UIView* controls in @[skinControls,actionControls]) {
                if (controls.hidden) continue;
                for (int i=0;i<9;++i) {
                    CGPoint point=CGPointMake(x+2+20*(i%3),y+2+20*(i/3));
                    if ([controls pointInside:[controls convertPoint:point fromView:self.view] withEvent:nil]) { occupied=YES; break; }
                }
                if (occupied) break;
            }
            if (occupied) continue;
            if (CGRectIntersectsRect(rect,top.frame)) {
                if (CGRectIsNull(fallback)) fallback=rect;
                continue;
            }
            movieButton.frame=rect; movieButton.hidden=NO; break;
        }
    }
    if (movieButton.hidden && !CGRectIsNull(fallback)) { movieButton.frame=fallback; movieButton.hidden=NO; }
    BOOL active=Cara::Movie::Recording();
    UIButtonConfiguration* style=[UIButtonConfiguration filledButtonConfiguration];
    style.cornerStyle=UIButtonConfigurationCornerStyleCapsule;
    style.contentInsets=NSDirectionalEdgeInsetsZero;
    style.baseBackgroundColor=active?UIColor.systemRedColor:[UIColor.blackColor colorWithAlphaComponent:.72];
    style.baseForegroundColor=active?UIColor.whiteColor:UIColor.systemRedColor;
    style.image=[UIImage systemImageNamed:active?@"stop.fill":@"record.circle"];
    movieButton.configuration=style;
    movieButton.accessibilityLabel=active?@"Stop recording and share MP4":@"Record gameplay";
}
- (void)shareMovie:(NSURL*)url {
    if (!url || ![url checkResourceIsReachableAndReturnError:nil]) {
        [self shellError:@"Recording unavailable" message:@"The recording was moved or deleted."]; return;
    }
    UIActivityViewController* sheet=[[UIActivityViewController alloc] initWithActivityItems:@[url] applicationActivities:nil];
    sheet.popoverPresentationController.sourceView=self.view;
    sheet.popoverPresentationController.sourceRect=movieButton.hidden?
        CGRectMake(CGRectGetMidX(self.view.bounds),CGRectGetMidY(self.view.bounds),1,1):movieButton.frame;
    __weak EmulatorController* owner=self;
    sheet.completionWithItemsHandler=^(UIActivityType type,BOOL completed,NSArray* items,NSError* error) {
        EmulatorController* c=owner; if (!c) return;
        [c resumeFromMenu];
        if (error) c->status.text=@"Sharing failed · MP4 saved in Cara → Recordings";
    };
    [self presentViewController:sheet animated:YES completion:nil];
}
- (void)toggleMovie {
    if (![self movieAvailable]) return;
    if (Cara::Movie::Recording()) { [self finishMovieAndShare:YES]; return; }
    if (NSString* failure=Cara::Movie::StartRecording()) {
        [self shellError:@"Recording unavailable" message:failure]; return;
    }
    sessionNotice=@"Recording MP4";
    [self updateSessionPresentation];
}
#endif
- (void)finishMovie { [self finishMovieAndShare:NO]; }
- (void)finishMovieAndShare:(BOOL)share {
#ifdef CARA_IOS_GLES
    if (!Cara::Movie::Recording()) return;
    movieButton.hidden=YES;
    const auto generation=sessionGeneration;
    __weak EmulatorController* owner=self;
    Cara::Movie::Finish(^(NSString* failure,NSURL* output) {
        EmulatorController* c=owner;
        if (!c || c->sessionGeneration!=generation) return;
        c->sessionNotice=nil;
        [c updateSessionPresentation];
        if (UIApplication.sharedApplication.applicationState!=UIApplicationStateActive || c.presentedViewController) return;
        if (share && output && !c->libraryVisible && !c->stop) [c shareMovie:output];
        else [c shellError:failure ? @"Recording failed" : @"Recording saved"
                   message:failure ?: @"Find the MP4 in Files → On My iPad or On My iPhone → Cara → Recordings."];
    });
#endif
}
- (void)confirmClearShaderCache {
    if (running || openingGame) return;
    UIAlertController* prompt = [UIAlertController alertControllerWithTitle:@"Clear the shader cache for all games?"
        message:@"Games may pause while shaders rebuild. This won’t affect your games or saves."
        preferredStyle:UIAlertControllerStyleAlert];
    [prompt addAction:[UIAlertAction cara_actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    [prompt addAction:[UIAlertAction cara_actionWithTitle:@"Clear Cache" style:UIAlertActionStyleDestructive
        handler:^(UIAlertAction*) {
            if (self->running || self->openingGame) return;
            const auto result = Cara::AppleShaderStorage::Inspect(CaraCoreUserPath(), true);
            [self updateSyncFeedback];
            if (result.failed) [self shellError:@"Couldn’t clear all shader files" message:@"Try again after restarting Cara."];
        }]];
    [self.presentedViewController presentViewController:prompt animated:YES completion:nil];
}
- (void)presentGameReport:(NSString*)key details:(NSString*)details photo:(NSData*)photo game:(NSString*)game {
    UINavigationController* menu=settingsController.navigationController;
    if (!menu || menu!=reportPresenter || menu!=self.presentedViewController ||
        menu.isBeingDismissed || menu.topViewController!=settingsController) return;
    __weak EmulatorController* owner=self;
    const unsigned session=sessionGeneration;
    NSString* title=game.length ? game : [libraryController reportTitleForURL:gameURL];
    CaraShowReport(menu,key,details,photo,title,^{
        EmulatorController* c=owner;
        if (c && c->sessionGeneration==session) [c resumeFromMenu];
    });
}
- (NSArray*)settingsSections {
    __weak EmulatorController* owner=self;
    const BOOL stopped=!running && !openingGame;
    const BOOL available=stopped && !saveSync.busy && !stateSync.busy;
    const auto action=[](NSString* title,NSString* symbol,BOOL enabled,void(^block)(void)) { return @{@"title":title,@"symbol":symbol,@"enabled":@(enabled),@"action":block}; };
    NSMutableArray* sections=[NSMutableArray new];
    if (running) {
        NSMutableArray* game=[NSMutableArray arrayWithArray:@[
            action(@"Game library",@"square.grid.2x2",YES,^{ [owner showLibrary]; }),
            action(@"Save state…",@"square.and.arrow.down",YES,^{ [owner showStateSlots:YES]; }),
            action(@"Load state…",@"arrow.counterclockwise",YES,^{ [owner showStateSlots:NO]; }),
        ]];
        if (gameURL) {
            NSURL* url=gameURL;
            [game insertObject:@{@"title":@"Game settings",@"symbol":@"gamecontroller",@"keepOpen":@YES,
                @"action":^{ [owner showGameSettings:url navigation:(UINavigationController*)owner.presentedViewController]; }} atIndex:0];
        }
        if (NFCTagReaderSession.readingAvailable) {
            [game addObject:action(@"Scan amiibo",@"wave.3.right",gameLoaded,^{ [owner scanFigure]; })];
            [game addObject:action(@"Remove amiibo",@"eject",gameLoaded,^{
                EmulatorController* c=owner;
                if (!c) return;
                { std::lock_guard lock(c->figureLock); c->figureCommand=2; }
                [c resumeFromMenu];
            })];
        }
        [game insertObject:@{@"title":@"Report a problem",@"symbol":@"text.bubble",@"keepOpen":@YES,
            @"subtitle":@"Review both screens and diagnostics before sending.",
            @"action":^{
                EmulatorController* c=owner;
                if (!c || !c->gameURL) return;
                NSString* key=[c->libraryStore metadataForGame:c->gameURL][@"titleID"];
                c->reportPresenter=c.presentedViewController;
                if (!c->gameLoaded || !c->running || c->stop) {
                    [c presentGameReport:key details:nil photo:nil game:nil];
                    return;
                }
                const unsigned ticket=++c->reportSerial;
                c->reportRequest.store(ticket);
                // A stalled emulation thread must not prevent opening a report.
                dispatch_after(dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC),dispatch_get_main_queue(),^{
                    if (c->reportSerial!=ticket || !c->reportPresenter) return;
                    ++c->reportSerial;
                    c->reportRequest=0;
                    [c presentGameReport:key details:@"Session capture timed out" photo:nil game:nil];
                });
            }} atIndex:0];
        if (rewindBudgetMiB.load() && !multiplayerSession.load())
            [game addObject:action(@"Rewind",@"gobackward",gameLoaded,^{ [owner rewindOnce]; [owner resumeFromMenu]; })];
        if (std::getenv("CARA_PROFILE_CHECKPOINT")) [game addObject:action(@"Capture comparison checkpoint",@"camera.viewfinder",YES,^{ EmulatorController* controller=owner; if (controller) stateCommand.store(101,std::memory_order_release); })];
        NSMutableDictionary* stopRow=[action(@"Stop game",@"stop.circle",YES,^{ [owner stopGame]; [owner showLibrary]; }) mutableCopy]; stopRow[@"destructive"]=@YES; [game addObject:stopRow];
        [sections addObject:@{@"title":@"Current game",@"rows":game,@"footer":@"Keep using in-game saves. Save states require a matching Cara engine build, game revision, and system mode."}];
    }
    NSMutableArray* network=[NSMutableArray arrayWithObject:@{
        @"title":@"Private room",@"subtitle":@"Connect both players, then use local wireless in the game.",
        @"symbol":@"antenna.radiowaves.left.and.right",@"keepOpen":@YES,
        @"action":^{ [owner showNetworkSettings]; }
    }];
#if defined(CARA_IOS_ONLINE_ROOMS) && !defined(CARA_IOS_DISABLE_PUBLIC_SHARING)
    if (gameLoaded && running && !stop) {
        [network addObject:@{@"title":@"Online Rooms",@"symbol":@"globe",@"keepOpen":@YES,
            @"action":^{ [owner showOnlineRoomsInNavigation:(UINavigationController*)owner.presentedViewController]; }}];
    }
#endif
#ifdef CARA_PRIVATE_DLP
    if (!running && !openingGame) {
        [network insertObject:@{@"title":@"Download Play", @"subtitle":@"Join a nearby host without adding a game.",
            @"symbol":@"arrow.down.circle", @"keepOpen":@YES,
            @"action":^{ [owner askDownloadPlayCode]; }} atIndex:0];
    }
#endif
    [sections addObject:@{@"title":@"Local multiplayer",@"rows":network}];
    NSMutableArray* activity = [NSMutableArray arrayWithObjects:
        action(@"Export StreetPass messages…", @"square.and.arrow.up", available, ^{ [owner exportStreetPass]; }),
        action(@"Import StreetPass messages…", @"square.and.arrow.down", available, ^{ [owner chooseStreetPass]; }), nil];
    if (CMPedometer.isStepCountingAvailable) {
        [activity addObject:action(@"Import today’s device steps", @"figure.walk", available, ^{ [owner importPedometerSteps]; })];
    }
    NSString* activityFooter = @"Earn one coin per 100 steps, up to 10 per day and 300 in your wallet.";
#ifndef CARA_IOS_DISABLE_PUBLIC_SHARING
    [activity insertObject:@{@"title":@"Nearby StreetPass", @"symbol":@"antenna.radiowaves.left.and.right",
        @"subtitle":nearbyPass.statusText ?: @"Off",
        @"value":@([NSUserDefaults.standardUserDefaults boolForKey:@"nearbyStreetPass"]),
        @"change":^(BOOL on) {
            [NSUserDefaults.standardUserDefaults setBool:on forKey:@"nearbyStreetPass"];
            [owner refreshNearbyStreetPass];
        }} atIndex:0];
    activityFooter = [@"Nearby StreetPass shares registered title IDs and public game messages with other enabled Cara libraries while this library is open. " stringByAppendingString:activityFooter];
#endif
    [activity addObject:action(@"Record 100 simulated steps", @"shoeprints.fill", available, ^{ [owner recordPedometerSteps]; })];
    [sections addObject:@{@"title":@"3DS activity", @"rows":activity,
        @"footer":activityFooter}];
    NSMutableArray* locations=[NSMutableArray arrayWithObject:@{@"title":@"ROMs folder",@"subtitle":libraryStore.folderName?:@"Roms",@"symbol":@"folder",@"enabled":@(available),@"action":^{ [owner chooseROMsFolder]; }}];
#ifdef CARA_IOS_GLES
    const auto shaderCache = Cara::AppleShaderStorage::Inspect(CaraCoreUserPath());
    NSString* shaderSize = [NSByteCountFormatter stringFromByteCount:shaderCache.bytes countStyle:NSByteCountFormatterCountStyleFile];
    [locations addObject:@{@"title":@"Clear Shader Cache…", @"symbol":@"trash",
        @"subtitle":shaderCache.failed ? @"Cache unavailable" : stopped ?
            [NSString stringWithFormat:@"All games · %@", shaderSize] : @"Stop the game to clear cached shaders.",
        @"enabled":@(available && shaderCache.files && !shaderCache.failed),
        @"action":^{ [owner confirmClearShaderCache]; }}];
#endif
    [locations addObject:@{@"title":@"Texture packs",@"symbol":@"photo.on.rectangle.angled",
        @"subtitle":@"Use installed PNG replacements when opening games.",
        @"value":@([NSUserDefaults.standardUserDefaults boolForKey:@"customTextures"]),
        @"change":^(BOOL on) { [NSUserDefaults.standardUserDefaults setBool:on forKey:@"customTextures"]; }}];
    [locations addObject:@{@"title":@"Import texture pack…",@"symbol":@"folder.badge.plus",
        @"enabled":@(available),@"subtitle":@"Choose an extracted folder named with the game’s 16-digit title ID.",
        @"action":^{
            EmulatorController* c=owner; if (!c) return;
            c->pickingTextures=YES;
            UIDocumentPickerViewController* picker=[[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeFolder] asCopy:NO];
            picker.delegate=c;
            [c presentViewController:picker animated:YES completion:nil];
        }}];
    [locations addObject:action(@"Open game from Files…",@"doc.badge.plus",!openingGame,^{ EmulatorController* c=owner; if (c) { c->pickingSkin=NO; [c openROM]; } })];
    if (libraryStore.hasCustomFolder) [locations addObject:action(@"Use Cara’s Roms folder",@"folder.fill",available,^{ EmulatorController* c=owner; if (c) { [c->libraryStore useDefaultFolder]; [c->libraryController reloadLibrary]; [c resumeFromMenu]; } })];
    [sections addObject:@{@"title":@"Game library",@"rows":locations,@"footer":@"Cara creates Roms in its own Files folder. You can also choose a folder elsewhere; games stay in their original locations. Stop the game before changing folders."}];
    NSMutableArray* cloud=[NSMutableArray new];
    for (CaraSaveSync* channel in @[saveSync,stateSync]) {
        NSString* label=channel.statesOnly?@"Save states":@"In-game saves";
        NSString* last=channel.lastFolderWrite?[NSDateFormatter localizedStringFromDate:channel.lastFolderWrite dateStyle:NSDateFormatterShortStyle timeStyle:NSDateFormatterShortStyle]:nil;
        NSString* detail=[NSString stringWithFormat:@"%@\n%@%@",channel.status,channel.detail,last?[@"\nFolder updated " stringByAppendingString:last]:@""];
        [cloud addObject:@{@"title":label,@"subtitle":detail,@"symbol":[channel.phase isEqual:@"error"]?@"exclamationmark.icloud":@"icloud"}];
    }
    [cloud addObject:action(@"Choose iCloud Drive folder…",@"folder.badge.gearshape",available,^{ EmulatorController* c=owner; if (!c) return; c->pickingSaveFolder=YES; UIDocumentPickerViewController* picker=[[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeFolder] asCopy:NO]; picker.delegate=c; [c presentViewController:picker animated:YES completion:nil]; })];
    [cloud addObject:action(@"Sync now / resolve conflicts",@"arrow.triangle.2.circlepath.icloud",available && (saveSync.enabled||stateSync.enabled),^{ [owner syncSaves:nil completion:nil]; })];
    if (saveSync.enabled || stateSync.enabled) [cloud addObject:action(@"Disconnect sync folder",@"icloud.slash",!saveSync.busy && !stateSync.busy,^{ EmulatorController* c=owner; if (!c) return; [c->saveSync disconnect]; [c->stateSync disconnect]; [c resumeFromMenu]; })];
    [sections addObject:@{@"title":@"iCloud & Files",@"rows":cloud,@"footer":@"Choose the same iCloud Drive folder on each device. Stop the game to restore data or change folders. Save states need a matching Cara build."}];
#ifdef CARA_IOS_GLES
    NSUserDefaults* displayDefaults = NSUserDefaults.standardUserDefaults;
    NSMutableArray* display = [NSMutableArray array];
    [display addObject:@{@"title":@"Edit screen layout",@"symbol":@"rectangle.3.group",
        @"subtitle":@"Move and resize each screen for touch, a controller or a second display.",
        @"keepOpen":@YES,@"action":^{ [owner editScreenLayout:(UINavigationController*)owner.presentedViewController]; }}];
    CaraDisplayPickers(display, CaraResolution(nil,displayDefaults),
        ^id(NSString* key) { return [displayDefaults objectForKey:key]; },
        ^(NSString* key, NSNumber* value) {
            [displayDefaults setInteger:value.integerValue forKey:key];
            if ([key isEqual:@"losslessScreenScale"]) [owner.view setNeedsLayout];
            [owner updateSyncFeedback];
        });
#ifdef CARA_IOS
    const BOOL automatic=[displayDefaults objectForKey:@"predictiveGLES"]==nil;
    [display addObject:@{@"title":@"Automatic game tuning", @"symbol":@"wand.and.stars",
        @"subtitle":@"Use tested graphics settings for this game and device. Reopen the game after changes.",
        @"value":@(automatic),@"change":^(BOOL enabled) {
            if (enabled) [displayDefaults removeObjectForKey:@"predictiveGLES"];
            else [displayDefaults setBool:NO forKey:@"predictiveGLES"];
        }}];
    if (!automatic) [display addObject:@{@"title":@"Predictive Shader Compilation", @"symbol":@"clock.arrow.circlepath",
        @"subtitle":@"Prepare shaders from previous sessions between frames. Reopen the game to apply.",
        @"value":@([displayDefaults boolForKey:@"predictiveGLES"]),
        @"change":^(BOOL enabled) { [displayDefaults setBool:enabled forKey:@"predictiveGLES"]; }}];
#endif
    [display addObject:@{@"title":@"Original LCD (approx.)",@"symbol":@"display",@"subtitle":@"A softer color palette inspired by the 3DS display. Reopen to apply.",
        @"value":@([displayDefaults boolForKey:@"lcd_color"]),@"change":^(BOOL enabled) { [displayDefaults setBool:enabled forKey:@"lcd_color"]; }}];
    [display addObject:@{@"title":@"Smooth edges",@"symbol":@"display",@"subtitle":@"Blend nearby pixels to soften jagged edges. Reopen to apply.",
        @"value":@([displayDefaults boolForKey:@"smooth_edges"]),@"change":^(BOOL enabled) { [displayDefaults setBool:enabled forKey:@"smooth_edges"]; }}];
    [display addObject:@{@"title":@"Side-by-side 3D",@"symbol":@"display",@"subtitle":@"For displays that combine left and right views. Requires a game with 3D support. Reopen to apply.",
        @"value":@([displayDefaults boolForKey:@"stereo_sbs"]),@"change":^(BOOL enabled) { [displayDefaults setBool:enabled forKey:@"stereo_sbs"]; }}];
#ifdef CARA_PRIVATE_MOTION
    {
        // Keep the preference accessible even when the window has no 120 Hz screen.
        NSString* hint=@"Add frames between top screen updates on ProMotion displays.";
        if (NSProcessInfo.processInfo.lowPowerModeEnabled)
            hint=@"Turn off Low Power Mode and reopen the game to use Motion.";
        else if (NSProcessInfo.processInfo.thermalState>=NSProcessInfoThermalStateSerious)
            hint=@"Let the device cool down, then reopen the game to use Motion.";
        else if (self.view.window.screen.maximumFramesPerSecond<120)
            hint=@"Motion needs a 120 Hz display. Check Limit Frame Rate in Accessibility → Motion.";
        [sections addObject:@{@"title":@"Cara Motion",@"rows":@[
            @{@"title":@"Smooth motion",@"symbol":@"waveform.path.ecg",
              @"subtitle":hint,
              @"value":@(CaraMotionRequested()),@"change":^(BOOL on) {
                  [NSUserDefaults.standardUserDefaults setBool:on forKey:@"caraMotionEnabled"];
              }}],
            @"footer":@"Reopen the game after changing this setting. The switch saves your preference. On the performance bar, Motion with a Hz reading confirms extra frames were displayed. Native means originals only. Enable the bar in Controls for your current orientation. Motion keeps 100% speed and guest clock with no frame skipping."}];
    }
#endif
    [sections addObject:@{@"title":@"Display", @"rows":display,
                          @"footer":CaraDisplayFooter()}];
#endif
    NSMutableArray* general=[NSMutableArray array];
    [general addObject:@{@"title":@"Sound",@"symbol":@"speaker.wave.2",@"value":@(!AudioCore::IsIOSAudioMuted()),@"change":^(BOOL on) { AudioCore::SetIOSAudioMuted(!on); [NSUserDefaults.standardUserDefaults setBool:!on forKey:@"audioMuted"]; }}];
    [general addObject:@{@"title":@"Instant Resume",@"symbol":@"play.circle",
        @"subtitle":@"Save when you stop or switch games. Periodic recovery saves can briefly pause play.",
        @"value":@([NSUserDefaults.standardUserDefaults boolForKey:@"instantResume"]),
        @"change":^(BOOL on) {
            [NSUserDefaults.standardUserDefaults setBool:on forKey:@"instantResume"];
            [owner applySavedPlayPolicy];
        }}];
    [general addObject:@{@"title":@"Fast Forward button",@"symbol":@"forward.fill",
        @"subtitle":@"Show FF beside the time and battery. Tap it to switch speeds.",
        @"value":@([NSUserDefaults.standardUserDefaults boolForKey:@"fastForwardButtonEnabled"]),
        @"change":^(BOOL on) {
            EmulatorController* c=owner;
            if (!c) return;
            [NSUserDefaults.standardUserDefaults setBool:on forKey:@"fastForwardButtonEnabled"];
            if (!on) c->fastForwardToggled=false;
            [c updateFastForwardButton];
            [c.view setNeedsLayout];
        }}];
#ifdef CARA_IOS_GLES
    NSMutableArray* recordingRows=[NSMutableArray array];
    [recordingRows addObject:@{@"title":@"Recording button",@"symbol":@"record.circle",
        @"subtitle":@"Tap once to record both screens and game audio. Tap again to save and share the MP4.",
        @"value":@([NSUserDefaults.standardUserDefaults boolForKey:@"recordButtonEnabled"]),
        @"change":^(BOOL on) {
            [NSUserDefaults.standardUserDefaults setBool:on forKey:@"recordButtonEnabled"];
            [owner.view setNeedsLayout];
        }}];
    NSUserDefaults* moviePrefs=NSUserDefaults.standardUserDefaults;
    [recordingRows addObject:@{@"title":@"Record in 1080p PiP",@"symbol":@"pip",
        @"subtitle":@"Make a widescreen MP4 with the touch screen in the corner. Turn off for stacked screens.",
        @"value":@(![moviePrefs boolForKey:@"movieStacked"]),
        @"change":^(BOOL on) { [moviePrefs setBool:!on forKey:@"movieStacked"]; }}];
    [recordingRows addObject:@{@"title":@"Limit PiP video to 30 fps",@"symbol":@"film",
        @"subtitle":@"Record fewer frames to keep gameplay smooth. This only limits the video.",
        @"value":@([moviePrefs boolForKey:@"movieLimit30"]),
        @"change":^(BOOL on) { [moviePrefs setBool:on forKey:@"movieLimit30"]; }}];
    [recordingRows addObject:@{@"title":@"PiP on the left",@"symbol":@"rectangle.inset.bottomleft.filled",
        @"subtitle":@"Move the recording inset from the bottom right to the bottom left.",
        @"value":@([moviePrefs boolForKey:@"movieInsetLeft"]),
        @"change":^(BOOL on) { [moviePrefs setBool:on forKey:@"movieInsetLeft"]; }}];
    [recordingRows addObject:@{@"title":@"FPS bar in PiP recordings",@"symbol":@"chart.bar",
        @"subtitle":@"Include game FPS, speed and guest clock in the video.",
        @"value":@([moviePrefs boolForKey:@"movieShowFPS"]),
        @"change":^(BOOL on) { [moviePrefs setBool:on forKey:@"movieShowFPS"]; }}];
    if (NSURL* latest=Cara::Movie::LatestMovie()) {
        [recordingRows addObject:@{@"title":@"Share latest recording",@"symbol":@"square.and.arrow.up",
            @"subtitle":latest.lastPathComponent,@"action":^{ [owner shareMovie:latest]; }}];
    }
    const BOOL canRecord=[self movieAvailable];
    const BOOL recording=Cara::Movie::Recording();
    [recordingRows addObject:@{@"title":recording?@"Stop Recording and Share":@"Start Recording",
        @"subtitle":canRecord?@"Save both screens and game audio as an MP4 in Cara → Recordings.":@"Open a game to record an MP4.",
        @"symbol":recording?@"stop.circle.fill":@"record.circle",@"enabled":@(canRecord),
        @"action":^{
            EmulatorController* c=owner;
            [c resumeFromMenu];
            [c toggleMovie];
        }}];
    if (!running && !openingGame) [recordingRows addObject:@{
        @"title":@"Record next game from first frame",@"symbol":@"record.circle",
        @"subtitle":@"Start recording before the next game presents its first frame.",
        @"value":@(recordNextGame),@"change":^(BOOL on) { EmulatorController* c=owner; if (c) c->recordNextGame=on; }
    }];
#endif
    if (@available(iOS 18.0,*)) {
        if (gameLoaded && running && !stop) [general addObject:@{@"title":@"Game Mode",@"symbol":@"speedometer",@"keepOpen":@YES,
            @"action":^{
                UIAlertController* alert=[UIAlertController alertControllerWithTitle:@"Game Mode"
                    message:@"In Control Center, open Game Overlay → Controls to change Game Mode."
                    preferredStyle:UIAlertControllerStyleAlert];
                [alert addAction:[UIAlertAction cara_actionWithTitle:@"Done" style:UIAlertActionStyleDefault handler:nil]];
                [owner.presentedViewController presentViewController:alert animated:YES completion:nil];
            }}];
    }
    if (stopped && NFCTagReaderSession.readingAvailable) {
        [general insertObject:@{@"title":@"Scan amiibo",@"symbol":@"wave.3.right",
            @"subtitle":@"See your figure and series. Artwork loads online by model number.",
            @"action":^{ [owner scanLibraryFigure]; }} atIndex:0];
    }
    [general addObjectsFromArray:[self handheldRows]];
    [sections addObject:@{@"title":@"General",@"rows":general}];
#ifdef CARA_IOS_GLES
    [sections addObject:@{@"title":@"Recording",@"rows":recordingRows,
        @"footer":@"Changes apply to your next recording. Your play layout stays the same."}];
#endif
    [sections addObject:@{@"title":@"Audio",@"rows":@[
        @{@"title":@"Audio stretching",@"subtitle":@"Adjust audio when emulation speed varies.",@"symbol":@"waveform",@"value":@(stretchAudio.load()),@"change":^(BOOL on) { EmulatorController* c=owner; if (!c) return; c->stretchAudio=on; c->stretchAudioDirty=true; [NSUserDefaults.standardUserDefaults setBool:on forKey:@"audioStretching"]; }},
    ]}];
    [sections addObject:@{@"title":@"Play mode",@"rows":@[@{@"title":@"Accuracy mode",@"subtitle":@"Locks game speed and guest clock at 100%.",@"symbol":@"scope",@"value":@([[NSUserDefaults.standardUserDefaults stringForKey:@"playMode"] isEqual:@"accuracy"]),@"change":^(BOOL on) { [owner setPlayMode:on?@"accuracy":@"performance"]; [owner updateSyncFeedback]; }}]}];
    const BOOL accuracy=[[NSUserDefaults.standardUserDefaults stringForKey:@"playMode"] isEqual:@"accuracy"];
    const BOOL tuning=CaraCanTuneEmulation() && !accuracy;
    const BOOL fixed=accuracy || [NSUserDefaults.standardUserDefaults boolForKey:@"fixedGuestClockEnabled"];
    [sections addObject:@{@"title":@"Emulation",@"rows":@[
        @{@"title":@"Use fixed guest clock",@"subtitle":@"Turn off to let Cara adjust the guest clock automatically.",@"symbol":@"cpu",@"value":@(fixed),@"enabled":@(tuning),@"change":^(BOOL on) { [owner setEmulationPreference:@"fixedGuestClockEnabled" value:@(on) refresh:YES]; }},
        @{@"title":@"Guest clock",@"subtitle":@"25–200% · Normal guest clock: 100%.",@"enabled":@(tuning && fixed),@"slider":@{@"min":@25,@"max":@200,@"step":@5,@"value":@(accuracy?100:std::clamp<NSInteger>([NSUserDefaults.standardUserDefaults integerForKey:@"fixedGuestClockPercent"],25,200))},@"sliderChange":^(double value) { [owner setEmulationPreference:@"fixedGuestClockPercent" value:@(std::lround(value)) refresh:NO]; }},
        @{@"title":@"Adaptive Frame Skip",@"subtitle":@"Coalesce host display updates while preserving all guest draws and transfers.",
          @"symbol":@"rectangle.on.rectangle",@"enabled":@(CaraAdaptiveFrameSkipAvailable()),
          @"value":@(CaraAdaptiveFrameSkipEnabled()),@"change":^(BOOL on) {
              EmulatorController* controller=owner;
              if (!controller || !CaraAdaptiveFrameSkipAvailable()) return;
              [NSUserDefaults.standardUserDefaults setBool:on forKey:@"adaptiveFrameSkipEnabled"];
              if (controller->emuWindow) controller->emuWindow->adaptiveFrameSkip=CaraAdaptiveFrameSkipEnabled();
          }},
        @{@"title":@"Limit game speed",@"subtitle":@"Turn off to run as fast as the device allows.",@"symbol":@"gauge.with.dots.needle.67percent",@"value":@(speedLimitEnabled.load()),@"enabled":@(tuning),@"change":^(BOOL on) { [owner setEmulationPreference:@"speedLimitEnabled" value:@(on) refresh:YES]; }},
        @{@"title":@"Maximum speed",@"subtitle":@"50–200% · Default limit: 100%.",@"enabled":@(tuning && speedLimitEnabled.load()),@"slider":@{@"min":@50,@"max":@200,@"step":@5,@"value":@(maximumSpeedLimit.load())},@"sliderChange":^(double value) { [owner setMaximumSpeedPercent:NSUInteger(std::lround(value))]; }},
        action(@"Reset emulation tuning",@"arrow.counterclockwise",tuning,^{ EmulatorController* c=owner; if (!c) return; for (NSString* key in @[@"fixedGuestClockEnabled",@"fixedGuestClockPercent",@"speedLimitEnabled",@"maximumSpeedPercent",@"adaptiveFrameSkipEnabled"]) [NSUserDefaults.standardUserDefaults removeObjectForKey:key]; [c applySavedPlayPolicy]; [c updateSyncFeedback]; [c resumeFromMenu]; }),
    ],@"footer":accuracy?@"Accuracy locks the guest clock at 100% and speed at 100%. Choose Performance to adjust these controls.":@"Guest clock and game speed apply when you resume. GPU timing follows your play mode the next time you open a game."}];
    for (NSString* orientation in @[@"Landscape",@"Portrait"]) {
        CaraSkin* current=[orientation isEqual:@"Landscape"]?landscapeSkin:portraitSkin;
        NSString* statsKey=[orientation isEqual:@"Landscape"]?@"landscapeStatsVisible":@"portraitStatsVisible";
        BOOL showStats=![NSUserDefaults.standardUserDefaults objectForKey:statsKey] || [NSUserDefaults.standardUserDefaults boolForKey:statsKey];
        NSString* title=[orientation stringByAppendingString:@" skin"];
        NSMutableArray* rows=[NSMutableArray array];
        for (NSString* name in @[@"Carbon Duo",@"Meadow",@"Rose Ink",@"Silverline",@"Tideweave",@"Grin Garden",@"Orbit Arcade"]) {
            NSString* resource=[name stringByReplacingOccurrencesOfString:@" " withString:@""];
            NSURL* url=[NSBundle.mainBundle URLForResource:resource withExtension:@"deltaskin"];
            if (!url) continue;
            const BOOL carbon=[resource isEqual:@"CarbonDuo"];
            const BOOL selected=[current.info[@"name"] isEqual:carbon?@"Cara Carbon Duo":name];
            [rows addObject:@{@"title":name,@"symbol":@"paintpalette",@"selected":@(selected),@"action":^{
                EmulatorController* c=owner;
                if (!c) return;
                if (carbon) { [c resetSkinForOrientation:orientation controller:NO]; return; }
                c->pickingSkinOrientation=orientation;
                c->pickingControllerSkin=NO;
                [c importSkin:url];
            }}];
        }
        [rows addObject:@{@"title":@"Import skin…",@"symbol":@"doc.badge.plus",@"action":^{ [owner pickSkinForOrientation:orientation controller:NO]; }}];
        [rows addObject:@{@"title":@"Performance bar",@"subtitle":@"Game FPS, emulation speed, and guest CPU clock.",@"symbol":@"chart.bar",@"value":@(showStats),@"change":^(BOOL on) { [NSUserDefaults.standardUserDefaults setBool:on forKey:statsKey]; [owner.view setNeedsLayout]; }}];
        [sections addObject:@{@"title":title,@"rows":rows,@"footer":@"Portrait and landscape keep their own skin and performance-bar settings."}];
    }
    NSMutableArray* controllerRows=[NSMutableArray arrayWithArray:@[
        @{@"title":@"Button mappings",@"subtitle":inputHub.controllerName,@"symbol":@"gamecontroller",
          @"action":^{ [owner showInputMappings:NO]; }},
        action(@"Keyboard mappings",@"keyboard",YES,^{ [owner showInputMappings:YES]; }),
    ]];
    {
        NSUserDefaults* preferences=NSUserDefaults.standardUserDefaults;
        [controllerRows insertObject:@{@"title":@"Hide controls with a gamepad",@"symbol":@"rectangle.on.rectangle",
            @"subtitle":@"Use the controller skin when connected. Touch still works.",
            @"value":@([preferences boolForKey:@"physicalControllerAutoSkin"]),@"change":^(BOOL on) {
                [preferences setBool:on forKey:@"physicalControllerAutoSkin"];
                [owner.view setNeedsLayout];
            }} atIndex:0];
        [controllerRows insertObject:@{@"title":@"Right stick as stylus",@"symbol":@"hand.tap",
            @"subtitle":inputHub.controllerConnected && !inputHub.controllerHasStylus ?
                    @"This gamepad has no clickable right stick. The C-stick stays available." :
                    @"Press the right stick (R3) to tap. Hold to drag. Turn off to use the C-stick.",
            @"value":@(inputHub.stylusEnabled),@"change":^(BOOL on) {
                [preferences setBool:on forKey:@"rightStickStylus"];
                EmulatorController* c=owner;
                if (c) c->inputHub.stylusEnabled=on;
            }} atIndex:1];
        for (NSString* orientation in @[@"Portrait",@"Landscape"]) {
            NSString* selected=[preferences stringForKey:SkinPreferenceKey(orientation,YES)];
            [controllerRows addObject:@{@"title":[NSString stringWithFormat:@"Controller Enabled Skin (%@)",orientation],
                @"subtitle":selected?:@"Built-in",@"symbol":@"doc.badge.plus",
                @"action":^{ [owner pickSkinForOrientation:orientation controller:YES]; }}];
            if (selected.length) [controllerRows addObject:action([NSString stringWithFormat:@"Reset %@ controller skin",orientation.lowercaseString],
                @"arrow.counterclockwise",YES,^{ [owner resetSkinForOrientation:orientation controller:YES]; })];
        }
    }
    [sections insertObject:@{@"title":@"Controllers",@"rows":controllerRows,
        @"footer":@"Pair a game controller in Settings. Controller skins are separate from touch skins."} atIndex:0];
    return sections;
}
- (void)showInputMappings:(BOOL)keyboard {
    CaraMappingController* mappings=[CaraMappingController new];
    mappings.hub=inputHub;
    mappings.keyboard=keyboard;
    NSMutableArray* actions=[inputHub.actions mutableCopy];
    [actions removeObjectsInArray:@[@"quickSave",@"quickLoad",@"fastForward"]];
    mappings.mappingActions=actions;
    UINavigationController* navigation=(UINavigationController*)self.presentedViewController;
    if ([navigation isKindOfClass:UINavigationController.class]) [navigation pushViewController:mappings animated:YES];
}
#if defined(CARA_IOS_ONLINE_ROOMS) && !defined(CARA_IOS_DISABLE_PUBLIC_SHARING)
- (void)showOnlineRoomsForGame:(NSURL*)url navigation:(UINavigationController*)navigation {
    if (!navigation.topViewController.viewIfLoaded.window || openingGame) return;
    if (gameLoaded && running && !stop && [gameURL.URLByStandardizingPath isEqual:url.URLByStandardizingPath]) {
        [self showOnlineRoomsInNavigation:navigation];
        return;
    }
    UIAlertController* alert=[UIAlertController alertControllerWithTitle:@"Open game for Online Rooms"
        message:@"Cara checks the game hash and installed version after the game loads."
        preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction cara_actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    __weak EmulatorController* owner=self;
    [alert addAction:[UIAlertAction cara_actionWithTitle:@"Open Game" style:UIAlertActionStyleDefault
                                          handler:^(UIAlertAction* action) {
        [navigation dismissViewControllerAnimated:YES completion:^{
            EmulatorController* c=owner;
            if (!c) return;
            c->pendingLibraryState=nil;
            [c openGameURL:url forOnlineRooms:YES];
        }];
    }]];
    [navigation.topViewController presentViewController:alert animated:YES completion:nil];
}

- (void)showOnlineRoomsInNavigation:(UINavigationController*)navigation {
    if (!gameLoaded || !running || stop) return;
    if (!onlineGameIdentity) {
        UIAlertController* alert=[UIAlertController alertControllerWithTitle:@"Game hash unavailable"
            message:@"Cara needs a Nintendo 3DS game with a readable game hash and version to use Online Rooms."
            preferredStyle:UIAlertControllerStyleAlert];
        [alert addAction:[UIAlertAction cara_actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:^(UIAlertAction* action) {
            if (!navigation) [self resumeFromMenu];
        }]];
        if (navigation) [navigation presentViewController:alert animated:YES completion:nil];
        else [self presentViewController:alert animated:YES completion:nil];
        return;
    }
    CaraOnlineRoomsController* controller=[CaraOnlineRoomsController new];
    NSDictionary<NSString*, NSString*>* identity=onlineGameIdentity;
    const unsigned generation=sessionGeneration;
    controller.gameIdentity=identity;
    __weak EmulatorController* owner=self;
    controller.connectionStatus=^NSDictionary* {
        EmulatorController* c=owner;
        if (!c || !c->relayClient || c->sessionGeneration!=generation) return @{};
        const auto state=c->relayClient->GetStatus();
        const BOOL active=state.state==Network::RelayClient::State::Connecting ||
                          state.state==Network::RelayClient::State::Connected;
        if (!active && (c->menuVisible || c->libraryVisible) && !c->modalPaused)
            [c applyInterfacePausePolicy];
        NSString* detail=state.failure==Network::RelayClient::Failure::AuthenticationRejected ?
            @"This room is no longer joinable. Browse Rooms again and compare the game hash and version." :
            [NSString stringWithUTF8String:Network::RelayClient::StatusText(state)];
        return @{@"detail":detail,@"active":@(active)};
    };
    controller.joinRoom=^NSString*(NSString* roomID) {
        EmulatorController* c=owner;
        if (!c || !c->relayClient || !c->running || !c->gameLoaded || c->stop ||
            c->sessionGeneration!=generation || c->backgroundAt>0 ||
            ![c->onlineGameIdentity isEqualToDictionary:identity])
            return @"Open this game again to verify its hash and version.";
        if ([c relayKeepsRunning]) return @"Disconnect from the current room first.";
        Network::RelayClient::Config config;
        config.room=roomID.UTF8String;
        config.game_hash=identity[@"game_hash"].UTF8String;
        config.game_version=identity[@"game_version"].UTF8String;
        config.title_id=identity[@"title_id"].UTF8String;
        if (!c->relayClient->Connect(std::move(config))) return @"The relay could not start this connection.";
        c->multiplayerSession=true;
        [c applyInterfacePausePolicy];
        return nil;
    };
    controller.leaveRoom=^{
        EmulatorController* c=owner;
        if (c && c->relayClient && c->sessionGeneration==generation) {
            c->relayClient->Disconnect();
            [c applyInterfacePausePolicy];
        }
    };
    if (navigation) {
        [navigation pushViewController:controller animated:YES];
        return;
    }
    UINavigationController* sheet=[[UINavigationController alloc] initWithRootViewController:controller];
    controller.finished=^{ [owner dismissViewControllerAnimated:YES completion:^{ [owner resumeFromMenu]; }]; };
    sheet.modalPresentationStyle=UIModalPresentationFormSheet;
    sheet.preferredContentSize=CGSizeMake(620,650);
    // The Done action clears the existing pause policy on dismissal.
    sheet.modalInPresentation=YES;
    [self presentViewController:sheet animated:YES completion:nil];
}
#endif
#ifdef CARA_PRIVATE_DLP
#include "ios/download_play.inc"
#endif
- (void)showNetworkSettings {
    CaraNetworkController* controller=[CaraNetworkController new];
    __weak EmulatorController* owner=self;
    controller.connectionStatus=^NSDictionary* {
        EmulatorController* c=owner;
        if(!c || !c->relayClient) return @{@"detail":@"Not connected",@"active":@NO};
        const auto state=c->relayClient->GetStatus();
        const BOOL active=state.state==Network::RelayClient::State::Connecting || state.state==Network::RelayClient::State::Connected;
        return @{@"detail":[NSString stringWithUTF8String:Network::RelayClient::StatusText(state)],@"active":@(active)};
    };
    controller.joinRoom=^(NSString* endpoint,NSString* room,NSString* password) {
        EmulatorController* c=owner;
        if(!c || !c->relayClient) return;
        Network::RelayClient::Config config;
        config.endpoint=endpoint.UTF8String; config.room=room.UTF8String; config.password=password.UTF8String;
        if(c->relayClient->Connect(std::move(config))) {
            c->multiplayerSession=true;
            // Local wireless must keep normal guest execution alive under menus.
            // Only the emulator worker drains incoming traffic and runs guest time.
            [c applyInterfacePausePolicy];
        }
    };
    controller.leaveRoom=^{
        EmulatorController* c=owner;
        if(c && c->relayClient) {
            c->relayClient->Disconnect(); [c applyInterfacePausePolicy];
        }
    };
    UINavigationController* navigation=(UINavigationController*)self.presentedViewController;
    if([navigation isKindOfClass:UINavigationController.class]) [navigation pushViewController:controller animated:YES];
}
- (void)setPlayMode:(NSString*)mode {
    if (!CaraCanTuneEmulation()) return;
    [NSUserDefaults.standardUserDefaults setObject:mode forKey:@"playMode"];
    [self applySavedPlayPolicy];
}
- (void)setEmulationPreference:(NSString*)key value:(NSNumber*)value refresh:(BOOL)refresh {
    if (!CaraCanTuneEmulation() || [[NSUserDefaults.standardUserDefaults stringForKey:@"playMode"] isEqual:@"accuracy"]) return;
    if (![@[@"fixedGuestClockEnabled",@"fixedGuestClockPercent",@"speedLimitEnabled"] containsObject:key]) return;
    [NSUserDefaults.standardUserDefaults setObject:value forKey:key]; [self applySavedPlayPolicy];
    if (refresh) [self updateSyncFeedback];
}
- (void)applySavedPlayPolicy {
    [self.view setNeedsLayout];
    instantResumeEnabled=[CaraEmulationValue(@"instantResume") boolValue];
    const auto policy=CaraSavedPlayPolicy();
    adaptiveCPU=policy.adaptive; fixedGuestClock=policy.guest_clock; maximumSpeedLimit=policy.maximum_speed; speedLimitEnabled=policy.limit_speed; adaptiveCPUDirty=true;
    if (!policy.limit_speed) fastForwardToggled=false;
    if (emuWindow) emuWindow->adaptiveFrameSkip=CaraAdaptiveFrameSkipEnabled();
#ifdef CARA_PRIVATE_MOTION
    if (!CaraMotionSession)
#endif
        [NSUserDefaults.standardUserDefaults setBool:policy.adaptive forKey:@"adaptiveGuestCPU"];
    [self updateSessionPresentation];
}
- (NSArray*)libraryStatesForGame:(NSURL*)url {
    NSDictionary* info=[libraryStore metadataForGame:url]; if(!info[@"stateID"] || !info[@"gameHash"]) return @[];
    NSURL* documents=[NSFileManager.defaultManager URLsForDirectory:NSDocumentDirectory inDomains:NSUserDomainMask].firstObject;
    CaraStateCatalog* catalog=[[CaraStateCatalog alloc] initWithDirectory:[documents URLByAppendingPathComponent:@"cara/states"] gameID:info[@"stateID"] fingerprint:[NSString stringWithUTF8String:Core::GetSaveStateBuildFingerprint()] gameHash:info[@"gameHash"] new3DS:[info[@"new3DS"] boolValue] backend:strcmp(CaraSelectedCPUBackend(),"dyncom")==0?1:0];
    BOOL access=[url startAccessingSecurityScopedResource]; NSDictionary* fileInfo=[url resourceValuesForKeys:@[NSURLContentModificationDateKey,NSURLFileSizeKey] error:nil]; if(access) [url stopAccessingSecurityScopedResource];
    BOOL sameRevision=info[@"romModified"] && [info[@"romModified"] isEqual:fileInfo[NSURLContentModificationDateKey]] && [info[@"romSize"] isEqual:fileInfo[NSURLFileSizeKey]];
    NSMutableArray* records=[NSMutableArray new];
    if (sameRevision) {
        const auto timing = CaraSessionGPUCompletionPolicy(info[@"overrides"][@"playMode"] ?:
            [NSUserDefaults.standardUserDefaults objectForKey:@"playMode"]);
        const auto checkpoint = CaraSuspendCheckpointURL(CaraSuspendDirectory(), info[@"gameHash"],
                                                         timing.render, timing.transfer);
        NSURL* resume=CaraInstantResumeURL(checkpoint,info[@"titleID"],[info[@"new3DS"] boolValue],
            std::strcmp(CaraSelectedCPUBackend(),"dyncom")==0 ? 1 : 0);
        NSNumber* enabled=info[@"overrides"][@"instantResume"] ?:
            [NSUserDefaults.standardUserDefaults objectForKey:@"instantResume"];
        NSMutableSet* listed=[NSMutableSet new];
        NSDictionary* automatic=nil;
        NSDate* imported=[saveSync lastImportForTitle:info[@"titleID"]];
        for (NSDictionary* entry in [catalog historyForResume:resume suspend:checkpoint]) {
            NSMutableDictionary* item=[entry mutableCopy];
            if (item[@"jpeg"]) item[@"preview"]=[UIImage imageWithData:item[@"jpeg"] scale:3];
            [item removeObjectForKey:@"jpeg"];
            NSString* kind=item[@"kind"];
            if ([kind isEqual:@"suspend"]) {
                NSMutableDictionary* shortcut=[item mutableCopy];
                shortcut[@"suspended"]=@YES;
                [shortcut removeObjectForKey:@"history"];
                [records addObject:shortcut];
            }
            if (enabled.boolValue && (!imported || [item[@"date"] compare:imported]==NSOrderedDescending) &&
                ([kind isEqual:@"latest"] || (!automatic && [kind isEqual:@"previous"])))
                automatic=item;
            // Suspend and Instant Resume can be two names for a single checkpoint.
            if (![listed containsObject:item[@"header"]]) {
                [records addObject:item];
                [listed addObject:item[@"header"]];
            }
        }
        if (automatic) {
            NSMutableDictionary* shortcut=[automatic mutableCopy];
            shortcut[@"automatic"]=@YES;
            [shortcut removeObjectForKey:@"history"];
            [records insertObject:shortcut atIndex:0];
        }
    }
    for (CaraStateRecord* state in catalog.records) {
        NSURL* file=[catalog urlForFilename:state.filename];
        NSString* slot=state.filename.stringByDeletingPathExtension.pathExtension;
        NSString* title=slot.integerValue && [state.name isEqual:@"Save state"]
            ? [NSString stringWithFormat:@"Slot %ld",(long)slot.integerValue] : state.name;
        NSMutableDictionary* item=[@{@"title":title,@"filename":state.filename,@"date":state.date,
            @"compatible":@(state.compatible && sameRevision),@"locked":@(state.locked),
            @"subtitle":[NSString stringWithFormat:@"%@ · %@",
                [NSDateFormatter localizedStringFromDate:state.date dateStyle:NSDateFormatterMediumStyle timeStyle:NSDateFormatterShortStyle],
                !sameRevision?@"Open the game again to verify its revision":state.compatible?@"Ready to load":@"Incompatible with this build or game"]} mutableCopy];
        NSData* jpeg=CaraReadPreview(file,CaraPreviewURL(file));
        if (jpeg) item[@"preview"]=[UIImage imageWithData:jpeg scale:3];
        [records addObject:item];
    }
    return records;
}
- (void)showFullSettings {
    if(self.presentedViewController) return;
    CaraSettingsController* settings=[CaraSettingsController new]; settings.categorized=YES;
    __weak EmulatorController* owner=self;
    settings.sectionsProvider=^NSArray* { return [owner settingsSections]; };
    settings.sections=settings.sectionsProvider();
    settingsController=settings; settings.finished=^{ EmulatorController* c=owner; if(c) [c->libraryController reloadLibrary]; [owner resumeFromMenu]; };
    UINavigationController* nav=[[UINavigationController alloc] initWithRootViewController:settings]; nav.modalPresentationStyle=menuVisible ? UIModalPresentationPageSheet : UIModalPresentationFullScreen;
    nav.preferredContentSize=CGSizeMake(900,780);
    nav.presentationController.delegate=settings;
    [self presentViewController:nav animated:YES completion:nil];
}
- (void)showGameSettings:(NSURL*)url navigation:(UINavigationController*)navigation {
    if (!url) return;
    [self ensureLibrary];
    CaraSettingsController* settings=[CaraSettingsController new]; settings.title=@"Game settings"; settings.usesLibraryAppearance=YES;
    __weak CaraSettingsController* weakSettings=settings;
    NSMutableDictionary* values=[[[libraryStore metadataForGame:url] objectForKey:@"overrides"] mutableCopy]?:[NSMutableDictionary new];
    __weak EmulatorController* owner=self;
    void(^save)(NSString*,id)=^(NSString* key,id value) { values[key]=value; EmulatorController* c=owner; if(!c) return; [c->libraryStore setMetadata:@{@"overrides":values} forGame:url]; if([c->gameURL.URLByStandardizingPath isEqual:url.URLByStandardizingPath]) { CaraGameOverrides=[values copy]; [c applySavedPlayPolicy]; c->stretchAudio=[CaraEmulationValue(@"audioStretching") boolValue]; c->stretchAudioDirty=true; } };
    id(^value)(NSString*)=^id(NSString* key) { return values[key]?:[NSUserDefaults.standardUserDefaults objectForKey:key]; };
    NSString* titleID=[libraryStore metadataForGame:url][@"titleID"];
    NSMutableArray* installed=[NSMutableArray new];
    unsigned long long base=0;
    if (titleID.length==16 && [[NSScanner scannerWithString:titleID] scanHexLongLong:&base] && (base>>32)==0x40000 && !openingGame) {
        for (u64 type : {0x4000eULL,0x4008cULL}) {
            u64 tid=(type<<32)|(base&0xffffffffULL);
            auto folder=Service::AM::GetTitlePath(Service::AM::GetTitleMediaType(tid),tid)+"content/";
            BOOL present=[NSFileManager.defaultManager fileExistsAtPath:[NSString stringWithUTF8String:folder.c_str()]];
            [installed addObject:@{@"title":type==0x4000e?@"Game update":@"DLC",@"symbol":@"shippingbox",@"subtitle":present?@"Installed":@"Not installed"}];
        }
    }
    settings.sectionsProvider=^NSArray* {
    BOOL accuracy=[value(@"playMode") isEqual:@"accuracy"];
#ifdef CARA_IOS_GLES
    NSMutableArray* display=[NSMutableArray new];
    CaraDisplayPickers(display, CaraResolution(values,NSUserDefaults.standardUserDefaults), value,
        ^(NSString* key, NSNumber* number) { save(key, number); [weakSettings refresh]; });
    [display addObject:@{@"title":@"Original LCD (approx.)",@"symbol":@"display",@"value":@([value(@"lcd_color") boolValue]),
        @"change":^(BOOL enabled) { save(@"lcd_color",@(enabled)); }}];
    [display addObject:@{@"title":@"Smooth edges",@"symbol":@"display",@"value":@([value(@"smooth_edges") boolValue]),
        @"change":^(BOOL enabled) { save(@"smooth_edges",@(enabled)); }}];
    [display addObject:@{@"title":@"Side-by-side 3D",@"symbol":@"display",@"value":@([value(@"stereo_sbs") boolValue]),
        @"change":^(BOOL enabled) { save(@"stereo_sbs",@(enabled)); }}];
#endif
    return @[
#ifdef CARA_IOS_GLES
    @{@"title":@"Display",@"rows":display,@"footer":CaraDisplayFooter()},
#endif
    @{@"title":@"Game content",@"rows":installed,@"footer":installed.count?@"Use Add Games to open an update or DLC package in Files. Install while the game is stopped.":@"Open the game once to check for installed updates and DLC."},
    @{@"title":@"Touch controls",@"rows":@[CaraActionLayoutSettingsRow(^{ EmulatorController* c=owner; if (c) [c editActionLayout:url navigation:weakSettings.navigationController]; })]},@{@"title":@"Emulation",@"rows":@[
        @{@"title":@"Instant Resume",@"value":@([value(@"instantResume") boolValue]),
          @"change":^(BOOL on) { save(@"instantResume",@(on)); }},
#ifdef CARA_IOS_GLES
        @{@"title":@"Adaptive Frame Skip",@"enabled":@(!accuracy),
          @"value":@(!accuracy && [value(@"adaptiveFrameSkipEnabled") boolValue]),
          @"change":^(BOOL on) { save(@"adaptiveFrameSkipEnabled",@(on)); }},
#endif
        @{@"title":@"Accuracy mode",@"subtitle":@"Use the standard game speed and guest clock.",@"value":@(accuracy),@"change":^(BOOL on) { save(@"playMode",on?@"accuracy":@"performance"); }},
        @{@"title":@"Fixed guest clock",@"value":@(accuracy || [value(@"fixedGuestClockEnabled") boolValue]),@"enabled":@(!accuracy),@"change":^(BOOL on) { save(@"fixedGuestClockEnabled",@(on)); }},
        @{@"title":@"Guest clock",@"enabled":@(!accuracy && [value(@"fixedGuestClockEnabled") boolValue]),@"slider":@{@"min":@25,@"max":@200,@"step":@5,@"value":@(accuracy?100:([value(@"fixedGuestClockPercent") integerValue]?:100))},@"sliderChange":^(double v) { save(@"fixedGuestClockPercent",@(lround(v))); }},
        @{@"title":@"Limit game speed",@"value":@(accuracy || [value(@"speedLimitEnabled") boolValue]),@"enabled":@(!accuracy),@"change":^(BOOL on) { save(@"speedLimitEnabled",@(on)); }},
        @{@"title":@"Maximum speed",@"enabled":@(!accuracy && [value(@"speedLimitEnabled") boolValue]),@"slider":@{@"min":@50,@"max":@200,@"step":@5,@"value":@(accuracy?100:([value(@"maximumSpeedPercent") integerValue]?:100))},@"sliderChange":^(double v) { save(@"maximumSpeedPercent",@(lround(v))); }},
    ],@"footer":@"Only this game uses these overrides. Clear game settings in Game details to use global preferences again."},@{@"title":@"Audio",@"rows":@[@{@"title":@"Audio stretching",@"value":@([value(@"audioStretching") boolValue]),@"change":^(BOOL on) { save(@"audioStretching",@(on)); }}]}];
    };
    // Keep the caller's navigation stack: Done closes the sheet, while editor Save/Cancel
    // return to these settings. The library stays paused; an in-game sheet resumes its game.
    settings.finished=^{ [owner resumeFromMenu]; };
    if ([navigation isKindOfClass:UINavigationController.class]) {
        [navigation pushViewController:settings animated:YES];
    } else {
        UINavigationController* nav=[[UINavigationController alloc] initWithRootViewController:settings];
        nav.modalPresentationStyle=UIModalPresentationPageSheet; nav.preferredContentSize=CGSizeMake(620,800);
        nav.presentationController.delegate=settings;
        [self presentViewController:nav animated:YES completion:nil];
    }
}
- (void)showMenu {
    if (openingGame || self.presentedViewController) return;
    fastForwardToggled=false; fastForwardHeld=false;
    [self ensureLibrary]; menuVisible=YES; [self applyInterfacePausePolicy]; [self resetSkinInput];
    [self updateSessionPresentation];
    [self showFullSettings];
}
- (void)showStateSlots:(BOOL)saving {
    NSDictionary* info=[libraryStore metadataForGame:gameURL];
    NSString* identity=info[@"stateID"];
    if (!gameLoaded || !identity.length || !running || stop) {
        [self shellError:@"Save states unavailable" message:@"Wait for your game to finish starting."];
        return;
    }
    NSMutableDictionary* records=[NSMutableDictionary new];
    NSArray* allStates=[self libraryStatesForGame:gameURL];
    for (NSDictionary* item in allStates)
        if (item[@"filename"]) records[item[@"filename"]]=item;
    NSURL* folder=[NSURL fileURLWithPath:[NSString stringWithUTF8String:FileUtil::GetUserPath(FileUtil::UserPath::StatesDir).c_str()] isDirectory:YES];
    CaraSettingsController* picker=[CaraSettingsController new];
    picker.title=saving?@"Save state":@"Load state";
    picker.usesLibraryAppearance=YES;
    __weak EmulatorController* owner=self;
    __weak CaraSettingsController* weakPicker=picker;
    const auto generation=sessionGeneration;
    NSMutableArray* rows=[NSMutableArray new];
    for (unsigned slot=1;slot<=Core::SaveStateSlotCount;++slot) {
        NSString* name=[NSString stringWithFormat:@"%@.%02u.carastate",identity,slot];
        NSURL* file=[folder URLByAppendingPathComponent:name];
        NSDictionary* item=records[name];
        const BOOL occupied=item || [NSFileManager.defaultManager fileExistsAtPath:file.path];
        NSData* expected=occupied ? CaraPreviewHeader(file) : nil;
        const BOOL compatible=expected && [item[@"compatible"] boolValue];
        const BOOL locked=[item[@"locked"] boolValue];
        const BOOL enabled=saving ? !occupied || (compatible && !locked) : compatible;
        NSString* title=[NSString stringWithFormat:@"Slot %u",slot];
        NSString* subtitle=occupied ? (item[@"subtitle"] ?: @"Unavailable · Choose another slot") :
            (saving ? @"Empty · Save here" : @"Empty");
        if (saving && compatible)
            subtitle=[subtitle stringByReplacingOccurrencesOfString:@"Ready to load" withString:locked?@"Locked":@"Replace…"];
        NSMutableDictionary* row=[@{@"title":title,@"subtitle":subtitle,@"enabled":@(enabled),
            @"symbol":occupied?@"clock.arrow.circlepath":@"square.dashed",@"keepOpen":@YES} mutableCopy];
        if (item[@"preview"]) row[@"preview"]=item[@"preview"];
        if (enabled) row[@"action"]=^{
            void (^submit)(void)=^{
                [weakPicker dismissViewControllerAnimated:YES completion:^{
                    EmulatorController* c=owner;
                    if (!c || generation!=c->sessionGeneration || !c->running || c->stop) return;
                    c->status.text=saving?@"Saving state…":@"Loading state…";
                    c->expectedSlotHeader=expected;
                    c->expectedSlotName=name;
                    stateCommand.store(saving?int(slot):-int(slot),std::memory_order_release);
                }];
            };
            if (!occupied) { submit(); return; }
            UIAlertController* alert=[UIAlertController alertControllerWithTitle:
                [NSString stringWithFormat:saving?@"Replace slot %u?":@"Load slot %u?",slot]
                message:saving?@"The current checkpoint in this slot will be replaced.":@"Your current progress will be kept in Save History until the next load. In-game saves stay unchanged."
                preferredStyle:UIAlertControllerStyleAlert];
            [alert addAction:[UIAlertAction cara_actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
            [alert addAction:[UIAlertAction cara_actionWithTitle:saving?@"Replace":@"Load"
                style:saving?UIAlertActionStyleDestructive:UIAlertActionStyleDefault
                handler:^(UIAlertAction*) { submit(); }]];
            [weakPicker presentViewController:alert animated:YES completion:nil];
        };
        [rows addObject:row];
    }
    NSMutableArray* sections=[NSMutableArray new];
    if (!saving) {
        NSMutableArray* history=[NSMutableArray new];
        for (NSDictionary* item in allStates) {
            if (![item[@"history"] boolValue]) continue;
            NSMutableDictionary* row=[@{@"title":item[@"title"],@"subtitle":item[@"subtitle"],
                @"symbol":@"clock.arrow.circlepath",@"keepOpen":@YES} mutableCopy];
            if (item[@"preview"]) row[@"preview"]=item[@"preview"];
            row[@"action"]=^{
                UIAlertController* confirm=[UIAlertController alertControllerWithTitle:item[@"title"]
                    message:@"Restore this checkpoint? Your current progress will be kept until the next load. In-game saves stay unchanged."
                    preferredStyle:UIAlertControllerStyleAlert];
                [confirm addAction:[UIAlertAction cara_actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
                [confirm addAction:[UIAlertAction cara_actionWithTitle:@"Restore" style:UIAlertActionStyleDefault handler:^(UIAlertAction*) {
                    [weakPicker dismissViewControllerAnimated:YES completion:^{
                        EmulatorController* c=owner;
                        if (!c || generation!=c->sessionGeneration || !c->running || c->stop) return;
                        c->status.text=@"Restoring checkpoint…";
                        c->expectedSlotName=item[@"filename"];
                        stateCommand.store(-103,std::memory_order_release);
                    }];
                }]];
                [weakPicker presentViewController:confirm animated:YES completion:nil];
            };
            [history addObject:row];
        }
        if (history.count) [sections addObject:@{@"title":@"Save History",@"rows":history,
            @"footer":@"Recovery points are stored on this device. Restoring leaves numbered slots intact."}];
    }
    [sections addObject:@{@"title":gameURL.lastPathComponent.stringByDeletingPathExtension,
        @"rows":rows,@"footer":@"In-game saves are separate. Older checkpoints may have no preview."}];
    picker.sections=sections;
    picker.finished=^{ [owner resumeFromMenu]; };
    UINavigationController* nav=[[UINavigationController alloc] initWithRootViewController:picker];
    nav.modalPresentationStyle=UIModalPresentationPageSheet;
    nav.preferredContentSize=CGSizeMake(520,740);
    nav.presentationController.delegate=picker;
    [self presentViewController:nav animated:YES completion:nil];
}
- (void)stopGame { [self finishMovie]; if(relayClient) relayClient->Disconnect(); stop=true; if ([self.presentedViewController.restorationIdentifier isEqualToString:@"CaraGuestKeyboard"]) [self dismissViewControllerAnimated:NO completion:nil]; fastForwardToggled=false; fastForwardHeld=false; sessionNotice=nil; AudioCore::SetIOSAudioPaused(true); [self resetSkinInput]; [self updateSessionPresentation]; }
- (void)sceneWillResignActive {
    [self finishMovie];
    fastForwardToggled=false; fastForwardHeld=false;
    [nearbyPass stop];
    if (backgroundAt > 0) return;
#ifdef CARA_PRIVATE_IOS_METAL_LCD
    if (emuWindow) emuWindow->metal_lcd_foreground = false;
#endif
    if(relayClient) relayClient->Disconnect(); backgroundAt = CFAbsoluteTimeGetCurrent(); paused = true;
    AudioCore::SetIOSAudioPaused(true); [self resetSkinInput]; [self updateSessionPresentation];
    [self checkpointSuspendedGame];
}
- (void)finishSuspendTask:(UIBackgroundTaskIdentifier)task {
    if (task == UIBackgroundTaskInvalid || task != suspendTask) return;
    auto pending = task;
    pendingSuspendTask.compare_exchange_strong(pending, UIBackgroundTaskInvalid);
    suspendTask = UIBackgroundTaskInvalid;
    [UIApplication.sharedApplication endBackgroundTask:task];
}
- (void)didReceiveMemoryWarning {
    [super didReceiveMemoryWarning];
#ifdef CARA_IOS_GLES
    OpenGL::IOSVertexMemoryPressure::Notify();
#endif
    purgeRewind=true;
}
- (void)checkpointSuspendedGame {
    if (!running || stop || std::getenv("CARA_BENCHMARK_FRAMES") ||
        suspendTask != UIBackgroundTaskInvalid) return;
    if (!gameLoaded || !paused) {
        LOG_INFO(Frontend, "Suspended session skipped before the guest reached a pausable state");
        return;
    }
    __weak EmulatorController* owner = self;
    __block UIBackgroundTaskIdentifier task = UIBackgroundTaskInvalid;
    task = [UIApplication.sharedApplication beginBackgroundTaskWithName:@"Save suspended game"
        expirationHandler:^{
            LOG_WARNING(Frontend, "Suspended session background time expired");
            [owner finishSuspendTask:task];
        }];
    if (task == UIBackgroundTaskInvalid) {
        LOG_WARNING(Frontend, "UIKit did not grant time to save the suspended session");
        return;
    }
    suspendTask = task;
    suspendGraphicsReady = dispatch_semaphore_create(0);
    pendingSuspendTask = task;

    // Metal and OpenGL ES cannot submit new work once UIKit backgrounds the
    // app. Wait for the worker's graphics handoff while the scene is resigning
    // active. Archive encoding and atomic disk publication happen afterward.
    // A cold shader compile can delay the worker beyond the usual frame time.
    constexpr int64_t workerStartBudget = 500 * NSEC_PER_MSEC;
    if (dispatch_semaphore_wait(suspendGraphicsReady,
                                dispatch_time(DISPATCH_TIME_NOW, workerStartBudget))) {
        auto pending = task;
        if (pendingSuspendTask.compare_exchange_strong(pending, UIBackgroundTaskInvalid)) {
            LOG_WARNING(Frontend, "Emulation worker did not reach the suspend boundary in time");
            [self finishSuspendTask:task];
            return;
        }
        // Once the worker claims the request it may already be issuing GPU
        // exports. Let it complete that phase before UIKit can background us.
        dispatch_semaphore_wait(suspendGraphicsReady, DISPATCH_TIME_FOREVER);
    }
}
- (void)sceneDidBecomeActive {
#ifdef CARA_PRIVATE_IOS_METAL_LCD
    if (emuWindow) emuWindow->metal_lcd_foreground = true;
#endif
    if (backgroundAt > 0 && running) {
        const double duration = CFAbsoluteTimeGetCurrent() - backgroundAt;
        startedAt += duration;
        lastHUDTime += duration;
    }
    backgroundAt = 0;
    menuVisible=self.presentedViewController && !self.presentedViewController.isBeingDismissed;
    [self applyInterfacePausePolicy];
    [saveSync refreshCloudStatus]; [stateSync refreshCloudStatus];
    if (libraryVisible) [libraryController reloadLibrary];
    [self refreshNearbyStreetPass];
}
- (void)openRecentGame {
    NSData* recent=[NSUserDefaults.standardUserDefaults dataForKey:@"recentGameBookmark"];
    BOOL stale=NO; NSError* error=nil;
    NSURL* url=recent?[NSURL URLByResolvingBookmarkData:recent options:NSURLBookmarkResolutionWithoutUI relativeToURL:nil bookmarkDataIsStale:&stale error:&error]:nil;
    if (url) [self openGameURL:url];
    else { status.text=@"Select the game again in Files."; [self resumeFromMenu]; }
}
- (void)openROM {
    UIDocumentPickerViewController* picker=[[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[UTTypeData] asCopy:pickingSkin];
    picker.delegate=self; [self presentViewController:picker animated:YES completion:nil];
}
- (void)pickSkinForOrientation:(NSString*)orientation controller:(BOOL)physicalController {
    pickingSkin=YES;
    pickingControllerSkin=physicalController;
    pickingSkinOrientation=orientation;
    [self openROM];
}
- (void)skinError:(NSString*)message {
    UIAlertController* alert=[UIAlertController alertControllerWithTitle:@"Could not import skin" message:message preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction cara_actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:^(UIAlertAction* action) { [self resumeFromMenu]; }]];
    [self presentViewController:alert animated:YES completion:nil];
}
- (void)importSkin:(NSURL*)url {
    NSString* orientation=pickingSkinOrientation?:((self.view.bounds.size.width>self.view.bounds.size.height)?@"Landscape":@"Portrait");
    const BOOL physicalController=pickingControllerSkin;
    pickingSkin=NO; pickingControllerSkin=NO; pickingSkinOrientation=nil;
    const BOOL scoped=[url startAccessingSecurityScopedResource];
    NSError* error=nil; CaraSkin* skin=[CaraSkin loadURL:url error:&error];
    if (!skin) { if (scoped) [url stopAccessingSecurityScopedResource]; [self skinError:error.localizedDescription?:@"Unsupported skin."]; return; }
    NSDictionary* rep=[skin strictRepresentationForPad:UIDevice.currentDevice.userInterfaceIdiom==UIUserInterfaceIdiomPad landscape:[orientation isEqual:@"Landscape"]];
    CaraSkinControls* check=[[CaraSkinControls alloc] initWithFrame:CGRectZero]; check.skin=skin;
    if (rep) check.representation=rep;
    if (!rep || !check.artwork) { if (scoped) [url stopAccessingSecurityScopedResource]; [self skinError:[NSString stringWithFormat:@"This skin has no usable %@ layout. Your other skin is unchanged.",orientation.lowercaseString]]; return; }
    NSString* documents=NSSearchPathForDirectoriesInDomains(NSDocumentDirectory,NSUserDomainMask,YES).firstObject;
    NSString* name=[NSString stringWithFormat:@"%@-%@.deltaskin",physicalController?@"physical-controller":@"controller",orientation.lowercaseString];
    if ([url.URLByDeletingLastPathComponent isEqual:NSBundle.mainBundle.resourceURL])
        name=[@"bundled-" stringByAppendingString:url.lastPathComponent];
    NSURL* destination=[NSURL fileURLWithPath:[documents stringByAppendingPathComponent:name]];
    NSData* data=[NSData dataWithContentsOfURL:url options:0 error:&error];
    BOOL saved=data && [data writeToURL:destination options:NSDataWritingAtomic error:&error];
    if (scoped) [url stopAccessingSecurityScopedResource];
    if (!saved) { [self skinError:error.localizedDescription]; return; }
    [NSUserDefaults.standardUserDefaults setObject:name forKey:SkinPreferenceKey(orientation,physicalController)];
    [self reloadSelectedSkins]; [self resumeFromMenu];
}
- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)picker { pickingTextures=NO; pickingStreetPass=NO; exportingStreetPass=NO; pickingSaveFolder=NO; pickingSkin=NO; pickingControllerSkin=NO; pickingROMsFolder=NO; pickingSkinOrientation=nil; [self resumeFromMenu]; }
- (void)documentPicker:(UIDocumentPickerViewController*)picker didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls {
    NSURL* url=urls.firstObject;
    if (!url) { [self documentPickerWasCancelled:picker]; return; }
    if (pickingTextures) {
        pickingTextures=NO;
        if (openingGame || running || saveSync.busy || stateSync.busy) {
            [self shellError:@"Texture packs" message:@"Stop the game and wait for syncing to finish first."];
            return;
        }
        openingGame=YES;
        status.text=@"Checking textures…";
        const BOOL scoped=[url startAccessingSecurityScopedResource];
        NSURL* root=[NSURL fileURLWithPath:[NSString stringWithUTF8String:CaraCoreUserPath().c_str()] isDirectory:YES];
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0), ^{
            __block NSString* problem=@"Make sure the entire folder is available in Files.";
            [[[NSFileCoordinator alloc] initWithFilePresenter:nil] coordinateReadingItemAtURL:url options:0 error:nil byAccessor:^(NSURL* selected) {
                try { problem=Cara::iOS::InstallTextures(selected,root); }
                catch (const std::exception&) { problem=@"Cara couldn't read this pack. Try a smaller pack."; }
            }];
            if (scoped) [url stopAccessingSecurityScopedResource];
            dispatch_async(dispatch_get_main_queue(), ^{
                self->openingGame=NO;
                if (!problem) [NSUserDefaults.standardUserDefaults setBool:YES forKey:@"customTextures"];
                [self shellError:problem?@"Texture pack not installed":@"Texture pack installed"
                    message:problem ?: @"Texture packs are on. Open the matching game to use these textures."];
            });
        });
        return;
    }
    if (exportingStreetPass) { exportingStreetPass=NO; [self resumeFromMenu]; return; }
    if (pickingStreetPass) { pickingStreetPass=NO; [self importStreetPass:url]; return; }
    if (pickingROMsFolder) {
        pickingROMsFolder=NO; [self ensureLibrary]; NSError* error=nil;
        if (![libraryStore chooseFolder:url error:&error]) { [self shellError:@"ROMs folder unavailable" message:error.localizedDescription]; return; }
        [libraryController reloadLibrary]; [self resumeFromMenu]; return;
    }
    if (pickingSaveFolder) {
        pickingSaveFolder=NO; NSError* error=nil;
        if (![saveSync connectFolder:url error:&error] || ![stateSync connectFolder:url error:&error]) { [self shellError:@"Sync folder unavailable" message:error.localizedDescription]; return; }
        [self syncSaves:nil completion:nil]; return;
    }
    if (pickingSkin || [@[@"deltaskin",@"caraskin"] containsObject:url.pathExtension.lowercaseString]) { [self importSkin:url]; return; }
    [self openGameURL:url];
}
- (void)syncSaves:(NSString*)resolution completion:(void(^)(BOOL))completion {
    [self syncChannel:saveSync resolution:resolution completion:^(BOOL ok) {
        if (!ok) { if (completion) completion(NO); return; }
        if (self->launchingOffline) { if (completion) completion(YES); return; }
        [self syncChannel:self->stateSync resolution:nil completion:completion];
    }];
}
- (void)syncChannel:(CaraSaveSync*)channel resolution:(NSString*)resolution completion:(void(^)(BOOL))completion {
    [channel requestSync:YES resolution:resolution completion:^(NSDictionary* result,NSError* error) {
        [self updateSyncFeedback];
        if (error) {
            if (self->openingGame) {
                UIAlertController* offline=[UIAlertController alertControllerWithTitle:@"Sync folder unavailable" message:[error.localizedDescription stringByAppendingString:@"\n\nYou can continue with the saves and states already on this device."] preferredStyle:UIAlertControllerStyleAlert];
                [offline addAction:[UIAlertAction cara_actionWithTitle:@"Use local data" style:UIAlertActionStyleDefault handler:^(UIAlertAction* action) { self->launchingOffline=YES; if (completion) completion(YES); }]];
                [offline addAction:[UIAlertAction cara_actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:^(UIAlertAction* action) { [self resumeFromMenu]; if (completion) completion(NO); }]];
                [self presentViewController:offline animated:YES completion:nil];
            } else { [self shellError:(channel.statesOnly?@"Save states couldn’t sync":@"Saves couldn’t sync") message:error.localizedDescription]; if (completion) completion(NO); }
            return;
        }
        if ([result[@"conflict"] boolValue]) {
            UIAlertController* alert=[UIAlertController alertControllerWithTitle:(channel.statesOnly?@"Choose save states":@"Choose saves") message:@"Both versions are preserved. Choose which complete set to use on this device." preferredStyle:UIAlertControllerStyleAlert];
            [alert addAction:[UIAlertAction cara_actionWithTitle:@"Keep this device’s version" style:UIAlertActionStyleDefault handler:^(UIAlertAction* action) { [self syncChannel:channel resolution:@"local" completion:completion]; }]];
            for (NSDictionary* version in result[@"versions"]) {
                NSDate* date=[NSDate dateWithTimeIntervalSince1970:[version[@"created"] doubleValue]];
                NSString* title=[@"Use folder version · " stringByAppendingString:[NSDateFormatter localizedStringFromDate:date dateStyle:NSDateFormatterShortStyle timeStyle:NSDateFormatterShortStyle]];
                [alert addAction:[UIAlertAction cara_actionWithTitle:title style:UIAlertActionStyleDefault handler:^(UIAlertAction* action) { [self syncChannel:channel resolution:version[@"id"] completion:completion]; }]];
            }
            [alert addAction:[UIAlertAction cara_actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:^(UIAlertAction* action) { [self resumeFromMenu]; if (completion) completion(NO); }]];
            [self presentViewController:alert animated:YES completion:nil]; return;
        }
        [self resumeFromMenu]; if (completion) completion(YES);
    }];
}
- (void)openGameURL:(NSURL*)url {
    [self openGameURL:url forOnlineRooms:NO];
}
- (void)openGameURL:(NSURL*)url forOnlineRooms:(BOOL)showOnlineRooms {
    if (openingGame || confirmingArchive) return;
    if ([url.pathExtension.lowercaseString isEqual:@"7z"] && !std::getenv("CARA_BENCHMARK_FRAMES")) {
        confirmingArchive=YES;
        UIAlertController* alert=[UIAlertController alertControllerWithTitle:@"Open 7z archive?"
            message:@"Games in 7z archives can take longer to start or load a scene. For faster loading, open the extracted cartridge file."
            preferredStyle:UIAlertControllerStyleAlert];
        [alert addAction:[UIAlertAction cara_actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:^(UIAlertAction*) {
            self->confirmingArchive=NO;
            self->pendingLibraryState=nil;
        }]];
        [alert addAction:[UIAlertAction cara_actionWithTitle:@"Open Game" style:UIAlertActionStyleDefault handler:^(UIAlertAction*) {
            self->confirmingArchive=NO;
            [self openPlayableGameURL:url forOnlineRooms:showOnlineRooms];
        }]];
        void (^present)(void)=^{
            UIViewController* presenter=self;
            while (presenter.presentedViewController) presenter=presenter.presentedViewController;
            [presenter presentViewController:alert animated:YES completion:nil];
        };
        UIViewController* modal=self.presentedViewController;
        if (modal.isBeingDismissed && modal.transitionCoordinator &&
            [modal.transitionCoordinator animateAlongsideTransition:nil completion:^(id<UIViewControllerTransitionCoordinatorContext> context) { present(); }]) return;
        present();
        return;
    }
    if ([url.pathExtension.lowercaseString isEqual:@"cia"]) {
        openingGame=YES;
        const BOOL scoped=[url startAccessingSecurityScopedResource];
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0), ^{
            __block Frontend::Apple::CiaSelection selection{Frontend::Apple::CiaKind::Unsupported,0,"Choose an accessible copy of the CIA in Files."};
            [[[NSFileCoordinator alloc] initWithFilePresenter:nil] coordinateReadingItemAtURL:url options:0 error:nil byAccessor:^(NSURL* file) {
                selection=Frontend::Apple::InspectCia(file.fileSystemRepresentation);
            }];
            dispatch_async(dispatch_get_main_queue(), ^{
                const BOOL dlc=selection.kind==Frontend::Apple::CiaKind::DLC;
                if (dlc || selection.kind==Frontend::Apple::CiaKind::Update) {
                    if (self->running || self->saveSync.busy || self->stateSync.busy) {
                        self->openingGame=NO;
                        if (scoped) [url stopAccessingSecurityScopedResource];
                        [self shellError:@"Game content" message:@"Stop the game and let save sync finish, then open this package again."];
                        return;
                    }
                    if (self->worker.joinable()) self->worker.join();
                    self->status.text=dlc?@"Installing DLC…":@"Installing game update…";
                    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0), ^{
                        FileUtil::SetUserPath(CaraCoreUserPath());
                        __block NSString* failure=@"Choose an accessible copy of the package in Files.";
                        [[[NSFileCoordinator alloc] initWithFilePresenter:nil] coordinateReadingItemAtURL:url options:0 error:nil byAccessor:^(NSURL* file) {
                            const char* error=Frontend::Apple::InstallUpdate(file.fileSystemRepresentation,selection.title);
                            failure=error ? [NSString stringWithUTF8String:error] : nil;
                        }];
                        if (scoped) [url stopAccessingSecurityScopedResource];
                        dispatch_async(dispatch_get_main_queue(), ^{
                            self->openingGame=NO;
                            [self shellError:(failure ? @"Could not install" : (dlc?@"DLC installed":@"Game update installed")) message:(failure ?: @"Open the matching game to play.")];
                        });
                    });
                    return;
                }
                self->openingGame=NO;
                if (selection.kind==Frontend::Apple::CiaKind::Game)
                    [self openPlayableGameURL:url forOnlineRooms:showOnlineRooms];
                else {
                    self->pendingLibraryState=nil;
                    [self shellError:@"CIA unavailable" message:[NSString stringWithUTF8String:selection.message]];
                }
                if (scoped) [url stopAccessingSecurityScopedResource];
            });
        });
        return;
    }
    [self openPlayableGameURL:url forOnlineRooms:showOnlineRooms];
}
- (void)openPlayableGameURL:(NSURL*)url forOnlineRooms:(BOOL)showOnlineRooms {
    if (![CaraLibraryStore isGameURL:url]) { pendingLibraryState=nil; status.text=@"Choose a 3DS game, cartridge archive or game update."; [self resumeFromMenu]; return; }
    // Verify the selection before ending an existing game or changing its bookmark.
    // A non-indexed 7z can require a full temporary extraction. Its confirmed
    // launch uses the existing loader with progress once. Check File remains
    // available separately for inspecting it without starting a game.
    if (std::getenv("CARA_BENCHMARK_FRAMES") || [url.pathExtension.lowercaseString isEqual:@"7z"]) {
        [self openCheckedGameURL:url forOnlineRooms:showOnlineRooms zip:nullptr];
        return;
    }
    openingGame=YES;
    status.text=@"Checking game file…";
    CaraZipLease zip;
    if ([url.pathExtension.lowercaseString isEqual:@"zip"]) zip=std::make_shared<CaraCheckedZip>();
    CaraInspectGameFile(libraryStore,url, [url.pathExtension.lowercaseString isEqual:@"cia"], zip, ^(NSString* issue) {
        self->openingGame=NO;
        if (issue) {
            self->pendingLibraryState=nil;
            [self shellError:@"Game file issue" message:issue];
            return;
        }
        [self openCheckedGameURL:url forOnlineRooms:showOnlineRooms zip:zip];
    });
}
- (void)openCheckedGameURL:(NSURL*)url forOnlineRooms:(BOOL)showOnlineRooms zip:(CaraZipLease)zip {
    [self ensureLibrary];
    if(relayClient && (gameURL || worker.joinable())) relayClient->Disconnect();
    [self finishMovie];
    [nearbyPass stop]; openingGame=YES; launchingOffline=NO; sessionFailure=nil; sessionNotice=nil; stop=true; [self resumeFromMenu];
    if (worker.joinable()) worker.join();
    if (gameScoped) [gameURL stopAccessingSecurityScopedResource];
#ifdef CARA_PRIVATE_MOTION
    CaraMotionSession=CaraMotionRequested() && self.view.window.screen.maximumFramesPerSecond>=120 &&
        !std::getenv("CARA_BENCHMARK_FRAMES") && !std::getenv("CARA_CAPTURE_FRAMES") &&
        !NSProcessInfo.processInfo.lowPowerModeEnabled &&
        NSProcessInfo.processInfo.thermalState<NSProcessInfoThermalStateSerious;
#ifdef CARA_PRIVATE_IOS_METAL_LCD
    if (CaraMetalRendererRequested()) CaraMotionSession=false;
#endif
#endif
    CaraGameOverrides=[libraryStore metadataForGame:url][@"overrides"];
    [self applySavedPlayPolicy]; stretchAudio=[CaraEmulationValue(@"audioStretching") boolValue];
    gameURL=url; [self reloadActionLayout]; gameScoped=[url startAccessingSecurityScopedResource];
    NSData* bookmark=[url bookmarkDataWithOptions:NSURLBookmarkCreationMinimalBookmark includingResourceValuesForKeys:nil relativeToURL:nil error:nil];
    if (bookmark) [NSUserDefaults.standardUserDefaults setObject:bookmark forKey:@"recentGameBookmark"];
    if (!std::getenv("CARA_BENCHMARK_FRAMES")) [libraryStore rememberGame:url error:nil];
    [self syncSaves:nil completion:^(BOOL ok) {
        if (!ok) { self->openingGame=NO; self->pendingLibraryState=nil; [self updateSessionPresentation]; return; }
        dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED,0), ^{
            __block NSError* error=nil; __block NSURL* readable=nil;
            [[[NSFileCoordinator alloc] initWithFilePresenter:nil] coordinateReadingItemAtURL:url options:0 error:&error byAccessor:^(NSURL* actual) {
                if ([actual checkResourceIsReachableAndReturnError:&error]) readable=actual;
            }];
            dispatch_async(dispatch_get_main_queue(), ^{ self->openingGame=NO; if (readable) [self startROM:readable showOnlineRooms:showOnlineRooms zip:zip]; else { self->pendingLibraryState=nil; [self shellError:@"Game unavailable" message:error.localizedDescription?:@"Select this game again in Files."]; } });
        });
    }];
}
- (void)openExternalURL:(NSURL*)url {
    if ([@[@"deltaskin",@"caraskin"] containsObject:url.pathExtension.lowercaseString]) [self importSkin:url];
    else [self openGameURL:url];
}
- (void)showFrame:(unsigned)screen width:(unsigned)width height:(unsigned)height pixels:(const std::vector<u8>&)pixels frame:(unsigned)emulatedFrame session:(unsigned)session {
    const bool captureCheckpoint = (emulatedFrame % 600 == 0 || CaptureBurst(emulatedFrame)) &&
        [NSProcessInfo.processInfo.environment[@"CARA_CAPTURE_FRAMES"] isEqualToString:@"1"];
    if (framePending[screen].exchange(true) && !captureCheckpoint) return;
#ifndef CARA_IOS_GLES
    const double gameFPS=screen==0 && emulatedFrame%60==0 && !std::getenv("CARA_BENCHMARK_FRAMES")?Core::System::GetInstance().GetAndResetPerfStats().game_fps:-1.0;
#endif
    NSData* data = [NSData dataWithBytes:pixels.data() length:pixels.size()];
    __weak EmulatorController* weakSelf = self;
    dispatch_async(dispatch_get_main_queue(), ^{
        EmulatorController* controller = weakSelf;
        if (!controller || controller->sessionGeneration!=session) return;
        CGDataProviderRef provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
        CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
        CGImageRef image = CGImageCreate(width,height,8,32,width*4,space,CGBitmapInfo(kCGImageAlphaLast) | kCGBitmapByteOrder32Big,provider,nullptr,false,kCGRenderingIntentDefault);
        UIImage* displayImage = [UIImage imageWithCGImage:image];
        const BOOL display=Cara::AcceptSessionFrame([controller sessionPresentation],session,controller->sessionGeneration);
        if (display) (screen == 0 ? controller->top : controller->bottom).image = displayImage;
        if (screen == 0) ++controller->frameCount;
        if (captureCheckpoint) {
            NSString* documents = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory,NSUserDomainMask,YES).firstObject;
            NSString* folder = CaptureBurst(emulatedFrame)
                ? [documents stringByAppendingPathComponent:@"capture-burst"] : documents;
            [NSFileManager.defaultManager createDirectoryAtPath:folder withIntermediateDirectories:YES attributes:nil error:nil];
            NSString* filename = [NSString stringWithFormat:@"frame-%u-screen-%u.png",emulatedFrame,screen];
            [UIImagePNGRepresentation(displayImage) writeToFile:[folder stringByAppendingPathComponent:filename] atomically:YES];
        }
        const unsigned reportedFrame =
#ifdef CARA_IOS_GLES
            emulatedFrame;
#else
            controller->frameCount;
#endif
        if (reportedFrame % 60 == 0) {
            double elapsed = CFAbsoluteTimeGetCurrent() - controller->startedAt;
#ifndef CARA_IOS_GLES
            if (screen==0 && reportedFrame>controller->lastHUDFrame) {
                const double now=CFAbsoluteTimeGetCurrent();
                const double refresh=(reportedFrame-controller->lastHUDFrame)/std::max(now-controller->lastHUDTime,0.001);
                controller->lastHUDTime=now; controller->lastHUDFrame=reportedFrame;
                if (display) [controller->performanceHUD updateGameFPS:gameFPS speed:refresh*100.0/59.833997 guestClock:controller->guestClock.load() adaptive:controller->adaptiveCPU.load()];
                [controller updateSessionPresentation];
            }
#endif
            if ([NSProcessInfo.processInfo.environment[@"CARA_CAPTURE_FRAMES"] isEqualToString:@"1"]) {
                NSString* documents = NSSearchPathForDirectoriesInDomains(NSDocumentDirectory,NSUserDomainMask,YES).firstObject;
                [UIImagePNGRepresentation(displayImage) writeToFile:[documents stringByAppendingPathComponent:[NSString stringWithFormat:@"latest-screen-%u.png",screen]] atomically:YES];
                NSString* evidence = [NSString stringWithFormat:@"frames=%u elapsed=%.3f average_fps=%.3f cpu_jit=false shader_jit=false backend=%@",reportedFrame,elapsed,reportedFrame/std::max(elapsed,0.001),GraphicsLabel()];
                [evidence writeToFile:[documents stringByAppendingPathComponent:@"run-status.txt"] atomically:YES encoding:NSUTF8StringEncoding error:nil];
            }
        }
        if (screen==1 && captureCheckpoint && std::getenv("CARA_CAPTURE_SKIN_UI")) {
            NSString* documents=NSSearchPathForDirectoriesInDomains(NSDocumentDirectory,NSUserDomainMask,YES).firstObject;
#ifdef CARA_IOS_GLES
            const BOOL hidden=controller->gpuSurface.hidden; controller->gpuSurface.hidden=YES;
#endif
            UIGraphicsImageRendererFormat* format=[UIGraphicsImageRendererFormat defaultFormat]; format.scale=1;
            UIImage* composite=[[[UIGraphicsImageRenderer alloc] initWithSize:controller.view.bounds.size format:format] imageWithActions:^(UIGraphicsImageRendererContext* context) { [controller.view.layer renderInContext:context.CGContext]; }];
#ifdef CARA_IOS_GLES
            controller->gpuSurface.hidden=hidden;
#endif
            [UIImagePNGRepresentation(composite) writeToFile:[documents stringByAppendingPathComponent:@"skin-preview.png"] atomically:YES];
            const auto frameDict=[](CGRect r) { return @{@"x":@(r.origin.x),@"y":@(r.origin.y),@"width":@(r.size.width),@"height":@(r.size.height)}; };
            NSDictionary* layout=@{@"skin":controller->activeSkin.info[@"name"]?:@"none",@"view":frameDict(controller.view.bounds),@"upper":frameDict(controller->top.frame),@"lower":frameDict(controller->bottom.frame),@"capture":@"UIKit composite with actual diagnostic game frames"};
            [[NSJSONSerialization dataWithJSONObject:layout options:NSJSONWritingPrettyPrinted error:nil] writeToFile:[documents stringByAppendingPathComponent:@"skin-layout.json"] atomically:YES];
        }
        CGImageRelease(image); CGColorSpaceRelease(space); CGDataProviderRelease(provider);
        controller->framePending[screen] = false;
    });
}
- (void)runSkinInputCheck {
    if (!std::getenv("CARA_SKIN_SELF_TEST") || !currentRepresentation) return;
    const BOOL previousInputActive=inputHub.active; inputHub.active=YES;
    NSMutableArray* failures=[NSMutableArray new]; unsigned checks=0;
    const auto require=[&](BOOL ok,NSString* name) { ++checks; if (!ok) [failures addObject:name]; };
    NSDictionary* mapping=currentRepresentation[@"mappingSize"];
    const auto local=[&](CGPoint p) { return CGPointMake(p.x/[mapping[@"width"] doubleValue]*skinControls.bounds.size.width,p.y/[mapping[@"height"] doubleValue]*skinControls.bounds.size.height); };
    NSValue* one=[NSValue valueWithPointer:(void*)1]; NSValue* two=[NSValue valueWithPointer:(void*)2];
    for (NSDictionary* item in currentRepresentation[@"items"]) {
        if (![item[@"inputs"] isKindOfClass:NSArray.class]) continue;
        NSString* name=[item[@"inputs"] firstObject];
        unsigned code;
        if ([name isEqual:@"a"]) code=Settings::NativeButton::A;
        else if ([name isEqual:@"start"]) code=Settings::NativeButton::Start;
        else if ([name isEqual:@"zl"]) code=Settings::NativeButton::ZL;
        else if ([name isEqual:@"zr"]) code=Settings::NativeButton::ZR;
        else continue;
        [self resetSkinInput]; CGRect r=CaraSkinRect(item[@"frame"]);
        CGPoint point=local(CGPointMake(CGRectGetMidX(r),CGRectGetMidY(r)));
        require([self.view hitTest:[skinControls convertPoint:point toView:self.view] withEvent:nil]==skinControls,[name stringByAppendingString:@" UIKit hit target"]);
        [skinControls updateContact:one atPoint:point];
        [skinControls endContact:one];
        Button device(code); require(device.GetStatus(),[name stringByAppendingString:@" short tap"]);
        require(!device.GetStatus(),[name stringByAppendingString:@" release"]);
    }
    [self resetSkinInput];
    for (NSDictionary* item in currentRepresentation[@"items"]) {
        if (![item[@"inputs"] isKindOfClass:NSDictionary.class]) continue;
        NSString* axis=item[@"inputs"][@"x"]; CGRect r=CaraSkinRect(item[@"frame"]);
        if ([axis isEqual:@"circlePadX"]) {
            [skinControls updateContact:one atPoint:local(CGPointMake(CGRectGetMaxX(r)-1,CGRectGetMidY(r)))];
            Stick device(Settings::NativeAnalog::CirclePad); auto [x,y]=device.GetStatus(); require(x>.95 && std::abs(y)<.01,@"circle pad right");
        } else if ([axis isEqual:@"cStickX"]) {
            [skinControls updateContact:two atPoint:local(CGPointMake(CGRectGetMidX(r),r.origin.y+1))];
            Stick device(Settings::NativeAnalog::CStick); auto [x,y]=device.GetStatus(); require(y>.95 && std::abs(x)<.01,@"C-stick up");
        }
    }
    [self resetSkinInput];
    CGRect screen=skinControls.lowerScreen;
    [skinControls updateContact:one atPoint:local(CGPointMake(CGRectGetMidX(screen),CGRectGetMidY(screen)))];
    require(emuWindow && (emuWindow->touch.load()&65535)==160 && (emuWindow->touch.load()>>16)==120,@"touch center");
    [skinControls endContact:one]; require(emuWindow && emuWindow->touch.load()<0,@"touch release");
    [self resetSkinInput];
    inputHub.active=previousInputActive;
    NSString* documents=NSSearchPathForDirectoriesInDomains(NSDocumentDirectory,NSUserDomainMask,YES).firstObject;
    NSDictionary* result=@{@"passed":@(failures.count==0),@"checks":@(checks),@"failures":failures,@"skin":activeSkin.info[@"name"]?:@"none",@"scope":@"Same contact dispatch and HID/analog adapters used by UIKit; not physical finger input"};
    [[NSJSONSerialization dataWithJSONObject:result options:NSJSONWritingPrettyPrinted error:nil] writeToFile:[documents stringByAppendingPathComponent:@"skin-input-check.json"] atomically:YES];
}
- (void)showArchiveProgress:(float)fraction {
    if (!archivePanel) {
        archiveLabel=[UILabel new];
        archiveLabel.font=[UIFont preferredFontForTextStyle:UIFontTextStyleSubheadline];
        archiveLabel.textColor=UIColor.whiteColor;
        archiveLabel.textAlignment=NSTextAlignmentCenter;
        archiveProgress=[[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault];
        archivePanel=[[UIStackView alloc] initWithArrangedSubviews:@[archiveLabel,archiveProgress]];
        archivePanel.axis=UILayoutConstraintAxisVertical;
        archivePanel.spacing=8;
        archivePanel.layoutMarginsRelativeArrangement=YES;
        archivePanel.directionalLayoutMargins=NSDirectionalEdgeInsetsMake(12,16,12,16);
        archivePanel.backgroundColor=[UIColor colorWithWhite:.08 alpha:.94];
        archivePanel.layer.cornerRadius=12;
        archivePanel.userInteractionEnabled=NO;
        archivePanel.translatesAutoresizingMaskIntoConstraints=NO;
        [self.view addSubview:archivePanel];
        [NSLayoutConstraint activateConstraints:@[
            [archivePanel.centerXAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.centerXAnchor],
            [archivePanel.centerYAnchor constraintEqualToAnchor:self.view.safeAreaLayoutGuide.centerYAnchor],
            [archivePanel.widthAnchor constraintEqualToConstant:228]
        ]];
    }
    archiveLabel.text=[NSString stringWithFormat:@"Opening archive · %.0f%%",MIN(99.,std::floor(100.*fraction))];
    archiveProgress.progress=fraction;
    archivePanel.hidden=NO;
}
- (void)startROM:(NSURL*)url showOnlineRooms:(BOOL)showOnlineRooms zip:(CaraZipLease)zip {
    onlineGameIdentity=nil;
#ifdef CARA_PRIVATE_DLP
    const bool downloadGuest = [url.scheme isEqual:@"cara-dlp"];
#endif
    [self hideLibrary];
    NSString* requestedState=pendingLibraryState; pendingLibraryState=nil;
    multiplayerSession=showOnlineRooms || [self relayKeepsRunning];
#ifdef CARA_PRIVATE_DLP
    if (downloadGuest) multiplayerSession = true;
#endif
    const auto gpu_timing = CaraSessionGPUCompletionPolicy(CaraEmulationValue(@"playMode"));
    ++reportSerial;
    reportRequest=0;
    const unsigned session=++sessionGeneration;
    archivePanel.hidden=YES;
    framePending[0]=false; framePending[1]=false;
    frameCount = 0; startedAt = CFAbsoluteTimeGetCurrent();
    lastHUDTime = startedAt; lastHUDFrame = 0;
    figureCommand=0;
    stateCommand=0; gameLoaded=false; sessionFailure=nil; sessionNotice=nil; running=true; stop=false; [self resumeFromMenu]; [self resetSkinInput];
    UIApplication.sharedApplication.idleTimerDisabled = YES;
    [self updateSessionPresentation];
    std::string rom = url.path.UTF8String;
    std::string user = CaraCoreUserPath();
    __weak EmulatorController* weakSelf = self;
#ifdef CARA_PRIVATE_MOTION
    [motionSurface invalidate]; motionSurface=nil;
#endif
    emuWindow.reset();
    unsigned presentationScale = 1;
#ifdef CARA_IOS_GLES
#ifdef CARA_PRIVATE_IOS_METAL_LCD
    if (!CaraMetalRendererRequested())
#endif
        presentationScale =
            CaraResolution(CaraGameOverrides,NSUserDefaults.standardUserDefaults);
#endif
    emuWindow = std::make_unique<IOSWindow>(presentationScale);
    Cara::lcd_options = {bool([CaraEmulationValue(@"lcd_color") boolValue]),
                         bool([CaraEmulationValue(@"smooth_edges") boolValue]),
                         bool([CaraEmulationValue(@"stereo_sbs") boolValue])};
    emuWindow->adaptiveFrameSkip=CaraAdaptiveFrameSkipEnabled();
#ifdef CARA_PRIVATE_IOS_METAL_LCD
    emuWindow->native_metal_only = CaraMetalRendererRequested();
    if (emuWindow->native_metal_only) {
        if (!Common::ApplyAppleMetalDefaults(true))
            LOG_WARNING(Frontend, "Could not initialize every Apple Metal tuning option");
        if (!metalLcdSurface)
            metalLcdSurface = [[CaraNativeMetalLcdView alloc] initWithFrame:self.view.bounds];
        [displayContainer insertSubview:metalLcdSurface belowSubview:gpuSurface];
        metalLcdSurface.hidden = gpuSurface.hidden;
        emuWindow->metal_lcd_view = metalLcdSurface;
        emuWindow->metal_lcd_layer = metalLcdSurface.metalLayer;
        emuWindow->metal_lcd_device = metalLcdSurface.metalDevice;
        emuWindow->metal_lcd_foreground =
            UIApplication.sharedApplication.applicationState == UIApplicationStateActive;
        emuWindow->show_metal_lcd = [weakSelf, session] {
            dispatch_async(dispatch_get_main_queue(), ^{
                EmulatorController* controller = weakSelf;
                if (!controller || controller->sessionGeneration != session || !controller->running)
                    return;
                [controller->displayContainer insertSubview:controller->metalLcdSurface
                                  aboveSubview:controller->gpuSurface];
            });
        };
    } else if (metalLcdSurface) {
        [metalLcdSurface removeFromSuperview];
        metalLcdSurface = nil;
    }
#endif
    [self viewDidLayoutSubviews];
    [self runSkinInputCheck];
    // Collect refresh intervals without a clock read at every draw or upload.
    const char* refreshMode = std::getenv("CARA_REFRESH_ONLY");
    const bool refreshOnly = refreshMode && std::strcmp(refreshMode, "1")==0 &&
        std::getenv("CARA_BENCHMARK_FRAMES") && !std::getenv("CARA_REFRESH_TIMING") &&
        !std::getenv("CARA_FRAME_TIMING");
#ifdef CARA_IOS_GLES
    [self.view layoutIfNeeded];
    emuWindow->drawable_layer = (CAEAGLLayer*)gpuSurface.layer;
#ifdef CARA_PRIVATE_MOTION
    if (CaraMotionSession &&
        !emuWindow->adaptiveFrameSkip.load() &&
        !adaptiveCPU.load() && fixedGuestClock.load()==100 &&
        gpuSurface.window.screen.maximumFramesPerSecond>=120 &&
        !NSProcessInfo.processInfo.lowPowerModeEnabled
#ifdef CARA_PRIVATE_IOS_METAL_LCD
        && !emuWindow->native_metal_only
#endif
        ) {
        motionSurface=[[CaraMotionView alloc] initWithFrame:displayContainer.bounds];
        [displayContainer insertSubview:motionSurface aboveSubview:gpuSurface];
        emuWindow->motion=motionSurface;
        [motionSurface startWithScale:presentationScale];
        [motionSurface setPlaying:[self sessionPresentation]==Cara::SessionPresentation::Running];
        [motionSurface setNeedsLayout];
    }
#endif
    emuWindow->frame_presented = [weakSelf,user,session,gpu_timing,refreshOnly,window=emuWindow.get()](unsigned frame) {
        auto& history=window->reportHistory;
        history.frame(frame,Cara::Reports::Clock::now());
        if (frame % 60 != 0) return;
        const auto timing = Common::FrameTiming::counters;
        const auto title=Core::System::GetInstance().GetTitleID();
        const double gameFPS = Core::System::GetInstance().GetAndResetPerfStats().game_fps;
        history.slots[history.latest%history.slots.size()].game_fps=gameFPS;
        dispatch_async(dispatch_get_main_queue(), ^{
            EmulatorController* controller = weakSelf;
            if (!controller || !controller->running || controller->sessionGeneration!=session) return;
            const double now = CFAbsoluteTimeGetCurrent();
            const double elapsed = now - controller->lastHUDTime;
            const double fps = (frame - controller->lastHUDFrame) / std::max(elapsed, 0.001);
            controller->lastHUDTime = now; controller->lastHUDFrame = frame;
            Cara::Movie::UpdatePerformance(gameFPS, fps*100.0/59.833997, controller->guestClock.load());
            [controller trackCurrentGame];
            if (Cara::AcceptSessionFrame([controller sessionPresentation],session,controller->sessionGeneration))
                [controller->performanceHUD updateGameFPS:gameFPS speed:fps*100.0/59.833997 guestClock:controller->guestClock.load() adaptive:controller->adaptiveCPU.load()];
#ifdef CARA_PRIVATE_MOTION
            [controller->performanceHUD setMotionCaption:controller->motionSurface
                ? [controller->motionSurface displayCaption]
                : (CaraMotionRequested() ? @"FPS · Native" : nil)];
#endif
            [controller updateSessionPresentation];
            if (timing.enabled || refreshOnly) {
                std::ofstream report(user + "runtime-status.json");
                report << "{\"title_id\":" << title << ",\"frame\":" << frame << ",\"display_fps\":" << fps
                       << ",\"refresh_only\":" << (refreshOnly?"true":"false")
                       << ",\"factor_3d_percent\":" << unsigned(Settings::values.factor_3d.load())
                       << ",\"presentation_mode\":\"mono_left_top\""
                       << ",\"experimental_ppf_dependency\":" << (gpu_timing.transfer?"true":"false")
                       << ",\"experimental_p3d_completion\":" << (gpu_timing.render?"true":"false")
                       << ",\"guest_cpu_percent\":" << controller->guestClock.load()
                       << ",\"maximum_speed_percent\":" << controller->maximumSpeedLimit.load()
                       << ",\"adaptive_guest_cpu\":" << (controller->adaptiveCPU.load()?"true":"false")
                       << ",\"nfc_reader_available\":" << (NFCTagReaderSession.readingAvailable?"true":"false")
                       << ",\"cpu_backend\":" << std::quoted(CaraSelectedCPUBackend())
                       << ",\"engine_revision\":" << std::quoted(Common::g_scm_rev)
                       << ",\"engine_build_fingerprint\":" << std::quoted(Core::GetSaveStateBuildFingerprint())
                       << ",\"host_physical_memory_bytes\":" << NSProcessInfo.processInfo.physicalMemory
                       << ",\"vertex_upload_bank_budget_bytes\":" << (refreshOnly ? "null" : std::to_string(timing.vertex_upload_bank_budget_bytes))
                       << ",\"thermal_state\":" << long(NSProcessInfo.processInfo.thermalState)
                       << ",\"low_power_mode\":" << int(NSProcessInfo.processInfo.lowPowerModeEnabled)
                       << ",\"battery_level\":" << UIDevice.currentDevice.batteryLevel
                       << ",\"battery_state\":" << long(UIDevice.currentDevice.batteryState)
                       << ",\"gpu_vertex_draws\":" << timing.gpu_vertex_draws
                       << ",\"cpu_vertex_draws\":" << timing.cpu_vertex_draws;
                task_vm_info_data_t memory{}; mach_msg_type_number_t count=TASK_VM_INFO_COUNT;
                if (task_info(mach_task_self(),TASK_VM_INFO,reinterpret_cast<task_info_t>(&memory),&count)==KERN_SUCCESS)
                    report << ",\"physical_footprint_bytes\":" << memory.phys_footprint;
                report << "}\n";
            }
        });
    };
#endif
    emuWindow->present = [weakSelf,session](unsigned s,unsigned w,unsigned h,const std::vector<u8>& p,unsigned frame) {
        [weakSelf showFrame:s width:w height:h pixels:p frame:frame session:session];
    };
#if defined(CARA_IOS) && defined(CARA_IOS_GLES)
    OpenGL::ShaderProgramManager::SetPredictiveWarmup(
        [NSUserDefaults.standardUserDefaults boolForKey:@"predictiveGLES"]);
#endif
    const bool async_shaders =
#ifdef CARA_PRIVATE_IOS_METAL_LCD
        emuWindow->native_metal_only && CaraAsyncShadersPreference(CaraEmulationValue(@"playMode"));
#else
        false;
#endif
    const bool first_use_fallback =
#ifdef CARA_PRIVATE_IOS_METAL_LCD
        emuWindow->native_metal_only && ![CaraEmulationValue(@"playMode") isEqual:@"accuracy"] &&
        [NSUserDefaults.standardUserDefaults boolForKey:CaraFirstUseShadersKey];
#else
        false;
#endif
#ifdef CARA_IOS_GLES
    // Private per-process replay only. Respect normal HUD battery preferences.
    if (std::getenv("CARA_BENCHMARK_FRAMES") && std::getenv("CARA_PROFILE_MOVIE"))
        UIDevice.currentDevice.batteryMonitoringEnabled=YES;
    const BOOL recordFromFirstFrame=recordNextGame || std::getenv("CARA_RECORD_NEXT_GAME")!=nullptr;
    recordNextGame=NO;
    if (recordFromFirstFrame) {
#ifdef CARA_PRIVATE_IOS_METAL_LCD
        const BOOL canRecord=!emuWindow->native_metal_only;
#else
        const BOOL canRecord=YES;
#endif
        if (!canRecord) [self shellError:@"Recording unavailable" message:@"Select the OpenGL ES renderer to record an MP4."];
        else if (NSString* failure=Cara::Movie::StartRecording())
            [self shellError:@"Recording unavailable" message:failure];
        else {
            sessionNotice=@"Recording MP4";
            [self updateSessionPresentation];
        }
    }
#endif
    const NSInteger powerProfile=std::getenv("CARA_BENCHMARK_FRAMES")?0:
        [NSUserDefaults.standardUserDefaults integerForKey:@"handheldPower"];
#ifdef CARA_IOS_GLES
    const float rate=powerProfile==1?30:60;
    if (@available(iOS 15.0,*)) presentationLink.preferredFrameRateRange=CAFrameRateRangeMake(rate,rate,rate);
    else presentationLink.preferredFramesPerSecond=rate;
#endif
    worker = std::thread([self,weakSelf,rom,user,session,url,requestedState,showOnlineRooms,gpu_timing,async_shaders,first_use_fallback,zip,powerProfile,refreshOnly
#ifdef CARA_PRIVATE_DLP
                          ,downloadGuest
#endif
                          ] {
#ifdef CARA_PRIVATE_DLP
        Frontend::Apple::DownloadPlay guest;
#endif
        Cara::gpu_completion_policy = gpu_timing;
#ifdef CARA_PRIVATE_IOS_METAL_LCD
        Cara::ConfigureMetalGeneralFragment(async_shaders);
        Cara::ConfigureMetalImmediateTev(async_shaders && first_use_fallback);
#endif
        // Diagnostic only: requested QoS is not evidence of P/E-core placement.
        const char* interactive_qos_env = std::getenv("CARA_WORKER_INTERACTIVE_QOS");
        const bool worker_interactive_qos = interactive_qos_env ?
                                            std::strcmp(interactive_qos_env, "1") == 0 : powerProfile==2;
        const auto worker_qos_initial = qos_class_self();
        const int worker_qos_set_result = worker_interactive_qos
            ? pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0) : 0;
        @autoreleasepool {
            Common::DetachedTasks tasks;
            FileUtil::SetUserPath(user);
            // Diagnostic only, before the benchmark clock starts.
            if (std::getenv("CARA_BENCHMARK_FRAMES") && std::getenv("CARA_TEST_THERMAL_START")) {
                std::ofstream(user + "thermal-start.txt") << long(NSProcessInfo.processInfo.thermalState);
            }
            // Clear reports before any self-test can fail, so stale results are
            // never mistaken for evidence from this launch.
            for (const char* name : {"benchmark-status.json","frame-timing.json","refresh-timing.csv","metal-refresh-cost.csv",
                                     "runtime-status.json",
                                     "audio-status.json","save-state-test-status.json","fastinterp-blocks.json",
                                     "surface-flushes.json","surface-uploads.json","gpu-vertex-self-test.json","surface-coherence-self-test.json",
                                     "benchmark-frame.json","benchmark-frame.rgba","profile-checkpoint-status.json","uniform-reuse-self-test.json",
                                     "profile-memory-u32.json"})
                FileUtil::Delete(user+name);

#ifdef CARA_PGO_GENERATE
            const std::string pgo_path=user+"cpu-training.profraw";
            __llvm_profile_set_filename(pgo_path.c_str());
#endif
            static std::once_flag logging;
            std::call_once(logging,[&] {
                Log::SetGlobalFilter(Log::Filter(Log::Level::Info));
                Log::AddBackend(std::make_unique<Log::FileBackend>(user + "emulator.log"));
                Input::RegisterFactory<Input::ButtonDevice>("ios",std::make_shared<ButtonFactory>());
                Input::RegisterFactory<Input::AnalogDevice>("ios",std::make_shared<StickFactory>());
                Cara::RegisterIOSDeviceSensors();
            });
            auto& s = Settings::values;
            s.is_new_3ds = false; // Core selects New 3DS mode for recognized titles on load.
            s.use_cpu_jit = false; s.use_shader_jit = false;
            s.use_hw_renderer = false; s.use_hw_shader = false;
#ifdef CARA_IOS_GLES
            s.factor_3d = Cara::lcd_options.stereo ? 100 : 0;
            s.use_gles = true;
            s.use_hw_renderer = true;
            s.use_hw_shader = !first_use_fallback && std::getenv("CARA_CPU_VERTEX") == nullptr;
            s.use_separable_shader = false;
            s.allow_shadow = false;
            s.shadow_rendering = false;
            const char* pipeline_cache = std::getenv("CARA_IOS_PIPELINE_CACHE");
            s.use_shader_cache = pipeline_cache ? std::strcmp(pipeline_cache, "1") == 0 :
                OpenGL::ShaderProgramManager::PredictiveWarmupEnabled();
#endif
            s.use_virtual_sd = true; s.region_value = Settings::REGION_VALUE_AUTO_SELECT;
            s.custom_textures = [NSUserDefaults.standardUserDefaults boolForKey:@"customTextures"] &&
                                !std::getenv("CARA_BENCHMARK_FRAMES");
            s.preload_textures = false;
            s.resolution_factor = emuWindow->presentation_scale;
            s.force_texture_filter = static_cast<u8>(std::clamp<NSInteger>(
                [CaraEmulationValue(@"gameTextureFilter") integerValue],0,2));
#ifdef CARA_IOS_GLES
            const NSInteger anisotropyPreference=[CaraEmulationValue(@"gameTextureAnisotropy") integerValue];
            s.texture_anisotropy = static_cast<u8>(anisotropyPreference>1
                ? CaraGLESAnisotropyPreset(anisotropyPreference,CaraGLESAnisotropyLimit()) : 1);
#else
            s.texture_anisotropy = 1;
#endif
            s.use_frame_limit = false; // Frontend counts every presented vblank.
            s.frame_limit = u16(self->maximumSpeedLimit.load());
            const char* target_env = std::getenv("CARA_BENCHMARK_FRAMES");
            const unsigned target_frames = target_env ? static_cast<unsigned>(std::clamp(std::strtol(target_env, nullptr, 10), 1L, 18000L)) : 0;
            const bool benchmark_paced=std::getenv("CARA_PACED_BENCHMARK")!=nullptr;
            bool pace_frames = !target_frames || benchmark_paced;
            Common::FrameTiming::counters = {};
#ifdef CARA_IOS_GLES
            Cara::RepeatInstances::second_vertices = 0;
            Cara::RepeatInstances::proof = {};
#endif
            const bool capture_refresh_timing = target_frames && (refreshOnly || std::getenv("CARA_REFRESH_TIMING"));
            Common::FrameTiming::counters.enabled = (capture_refresh_timing && !refreshOnly) ||
                std::getenv("CARA_FRAME_TIMING");
            s.init_clock = target_frames ? Settings::InitClock::FixedTime : Settings::InitClock::SystemTime;
            s.init_time = 946684801;
            s.sink_id = std::getenv("CARA_AUDIO_DISABLED") ? "null" : "ios"; s.audio_volume = 1; s.enable_audio_stretching = self->stretchAudio.load() && std::getenv("CARA_AUDIO_NO_STRETCH")==nullptr; s.shared_font_type = Settings::SharedFontType::Auto;
            for (unsigned i=0; i<Settings::NativeButton::NumButtons; ++i)
                s.current_input_profile.buttons[i] = "engine:ios,code:" + std::to_string(i);
            s.current_input_profile.analogs[0] = "engine:ios,index:0";
            s.current_input_profile.analogs[1] = "engine:ios,index:1";
            s.current_input_profile.touch_device = "engine:emu_window";
            if (!target_frames) {
                s.current_input_profile.motion_device = "engine:ios";
                s.mic_input_type = Settings::MicInputType::Real;
                s.camera_name.fill("ios");
                s.camera_config[Service::CAM::InnerCamera]="front";
                s.camera_config[Service::CAM::OuterLeftCamera]="back";
                s.camera_config[Service::CAM::OuterRightCamera]="back";
            }
            Settings::Apply(); Frontend::RegisterDefaultApplets();
            auto& system = Core::System::GetInstance();
            system.RegisterSoftwareKeyboard(Cara::iOS::CreateSoftwareKeyboard(
                [weakSelf, session](UIAlertController* alert) {
                    EmulatorController* controller=weakSelf;
                    if (!controller || controller->sessionGeneration!=session ||
                        controller->stop || !controller->running) return;
                    [controller presentGuestKeyboard:alert];
                }));
            system.RegisterImageInterface(std::make_shared<Cara::iOS::TextureImages>());
            FileUtil::CreateFullPath(FileUtil::GetUserPath(FileUtil::UserPath::LogDir));
            emuWindow->MakeCurrent();
            if (s.resolution_factor != emuWindow->presentation_scale) {
                s.resolution_factor=emuWindow->presentation_scale;
                dispatch_async(dispatch_get_main_queue(), ^{
                    if (self->sessionGeneration==session) {
                        self->sessionNotice=@"Using 1× resolution because the larger framebuffer was unavailable.";
                        [self updateSessionPresentation];
                    }
                });
            }
#ifdef CARA_IOS_GLES
            if (std::getenv("CARA_VERTEX_SELF_TEST") && emuWindow->graphics_error.empty()) {
                std::string error;
                bool passed = false;
                try {
                    passed = RunGPUStateSelfTest(error) && RunGPUVertexSelfTest(error);
                } catch (const std::exception& exception) {
                    error = std::string("GPU fixture exception: ") + exception.what();
                } catch (const char* exception) {
                    error = std::string("GPU fixture exception: ") + exception;
                } catch (...) {
                    error = "Unknown GPU fixture exception";
                }
                std::ofstream report(user + "gpu-vertex-self-test.json");
                GLint max_texture_size=0; glGetIntegerv(GL_MAX_TEXTURE_SIZE,&max_texture_size);
                GLint max_draw_buffers=0,max_color_attachments=0;
                glGetIntegerv(GL_MAX_DRAW_BUFFERS,&max_draw_buffers);
                glGetIntegerv(GL_MAX_COLOR_ATTACHMENTS,&max_color_attachments);

                report << "{\"max_texture_size\":" << max_texture_size << ",\"max_draw_buffers\":" << max_draw_buffers << ",\"max_color_attachments\":" << max_color_attachments << ",\"passed\":" << (passed ? "true" : "false") << ",\"detail\":" << std::quoted(error)
                       << ",\"fixtures\":\"uniform_branch_loop_quaternion_color_packed_sparse_zero_clipping_large_batches_indexed_u16_packed_bytes\"}\n";
                LOG_INFO(Frontend, "GPU vertex fixture passed={} detail={}", passed, error);
                if (!passed) emuWindow->graphics_error = error;
            }
#endif
#ifdef CARA_IOS_GLES
            if (std::getenv("CARA_DEPTH_SELF_TEST") && emuWindow->graphics_error.empty()) {
                std::string raw_error, quantized_error;
                std::array<bool, 2> raw_formats{}, quantized_formats{};
                const bool raw = RunGPUDepthSelfTest(false, raw_error, &raw_formats);
                const bool quantized = RunGPUDepthSelfTest(true, quantized_error, &quantized_formats);
                std::ofstream report(user + "gpu-depth-self-test.json");
                report << "{\"raw_matches_integer_pica\":" << (raw ? "true" : "false")
                       << ",\"quantized_matches_integer_pica\":" << (quantized ? "true" : "false")
                       << ",\"raw_d16\":" << (raw_formats[0] ? "true" : "false")
                       << ",\"raw_d24\":" << (raw_formats[1] ? "true" : "false")
                       << ",\"quantized_d16\":" << (quantized_formats[0] ? "true" : "false")
                       << ",\"quantized_d24\":" << (quantized_formats[1] ? "true" : "false") << "}\n";
                LOG_INFO(Frontend, "Depth fixture raw={} {} quantized={} {}", raw, raw_error, quantized, quantized_error);
                if (!quantized) emuWindow->graphics_error = quantized_error;
            }
#endif
            if (!emuWindow->graphics_error.empty()) {
                NSString* message = [NSString stringWithUTF8String:emuWindow->graphics_error.c_str()];
                running = false;
                emuWindow->ClearDisplay(); emuWindow->DoneCurrent();
                dispatch_async(dispatch_get_main_queue(), ^{ if (self->sessionGeneration!=session) return; self->sessionFailure=[@"Graphics error · " stringByAppendingString:message]; [self updateSessionPresentation]; UIApplication.sharedApplication.idleTimerDisabled = NO; });
                return;
            }
            NSURL* suspendCheckpoint = nil;
            NSURL* resumeDirectory = nil;
            NSDictionary<NSString*,NSURL*>* historyFiles=nil;
            NSString* reportSource=@"Normal boot";
            NSString* reportTitle=nil;
            NSString* reportIssue=@"";
            const auto captureStatePreview = [&](bool both=false) -> NSData* {
#ifdef CARA_IOS_GLES
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                if (emuWindow->native_metal_only) return nil;
#endif
                if (emuWindow->framebuffer && emuWindow->frames) {
                    const auto previous=OpenGL::OpenGLState::BindReadFramebuffer(emuWindow->framebuffer);
                    @try {
                        // The worker otherwise drains its outer pool only on shutdown.
                        @autoreleasepool { return both ? Cara::Movie::ReportJPEG(emuWindow->presentation_scale) :
                            Cara::Movie::TopScreenJPEG(emuWindow->presentation_scale); }
                    }
                    @catch (NSException*) { LOG_WARNING(Frontend,"Checkpoint saved without a thumbnail"); }
                    @finally { OpenGL::OpenGLState::BindReadFramebuffer(previous); }
                }
#endif
                return nil;
            };
            Cara::iOS::InstantResume recovery;
            Cara::iOS::RewindHistory rewindHistory;
            std::string rewindFailure;
            const auto rewindSave = [&](std::ostream& stream) {
                std::fflush(nullptr);
                oarchive archive(stream);
                archive & static_cast<const Core::System&>(system);
            };
            const auto configureRewind = [&] {
                unsigned budget=rewindBudgetMiB.load();
                if (target_frames || self->multiplayerSession.load() || !system.IsPoweredOn()
#ifdef CARA_IOS_GLES
                    || Cara::Movie::Recording()
#endif
                    ) budget=0;
                if (!budget) rewindFailure.clear();
                rewindHistory.Configure(budget,Cara::save_commit_generation.load());
                return budget!=0;
            };
            const auto canRecover = [&] {
                return self->instantResumeEnabled.load() && !self->multiplayerSession.load() &&
                       system.IsPoweredOn();
            };
            const auto loadStart=std::chrono::steady_clock::now();
            if (zip && ![zip->revision isEqual:CaraCheckedZip::Revision(url)])
                zip->file.Close();
#if defined(CARA_IOS) && defined(CARA_IOS_GLES)
            // Outlive loadGame: save-state restore and rewind recreate the
            // rasterizer synchronously on this worker after the initial load.
            OpenGL::ScopedPreparedIndices preparedIndices;
            Core::FastInterp::ScopedLargeCache decodedCache;
#endif
            const auto loadGame = [&] {
#ifdef CARA_PRIVATE_DLP
                if (downloadGuest) {
                    try {
                        const char* child = guest.Receive(relayClient, [self downloadObserver:session]);
                        if (self->stop) return Core::System::ResultStatus::ErrorLoader;
                        const auto loaded = system.Load(*emuWindow, child);
                        if (loaded == Core::System::ResultStatus::Success) {
                            guest.Start(system);
                            NSLog(@"Download Play guest started");
                        }
                        return loaded;
                    } catch (const std::exception& e) {
                        if (system.IsPoweredOn()) system.Shutdown();
                        NSString* message = [NSString stringWithUTF8String:e.what()];
                        NSLog(@"Download Play stopped. %@", message);
                        dispatch_async(dispatch_get_main_queue(), ^{
                            if (self->sessionGeneration == session && !self->stop)
                                self->sessionFailure = message;
                        });
                        return Core::System::ResultStatus::ErrorLoader;
                    }
                }
#endif
                return system.LoadWithTitleSettings(*emuWindow,rom,[&](u64 title) {
#if defined(CARA_IOS) && defined(CARA_IOS_GLES)
                    if (!s.use_gles || !s.use_hw_shader || target_frames ||
                        std::getenv("CARA_IOS_PREDICTIVE_GLES") || std::getenv("CARA_IOS_PIPELINE_CACHE") ||
                        [NSUserDefaults.standardUserDefaults objectForKey:@"predictiveGLES"]) return;
                    struct utsname device{};
                    if (uname(&device) != 0) return;
                    char os_build[64]{};
                    size_t os_build_length=sizeof(os_build);
                    if (sysctlbyname("kern.osversion",os_build,&os_build_length,nullptr,0)!=0)
                        os_build[0]=0;
                    os_build[sizeof(os_build)-1]=0;
                    const auto& options=Cara::lcd_options;
                    const auto tuning=Cara::Tuning::Evaluate(title,device.machine,os_build,
                        std::strcmp(CaraSelectedCPUBackend(),"fastinterp")==0,
                        s.resolution_factor,self->speedLimitEnabled.load(),self->maximumSpeedLimit.load(),
                        !self->adaptiveCPU.load(),self->fixedGuestClock.load(),emuWindow->adaptiveFrameSkip,
                        options.lcd || options.smooth || options.stereo || s.custom_textures);
                    LOG_INFO(Frontend,"Automatic tuning: {}",Cara::Tuning::Reason(tuning));
                    if (tuning==Cara::Tuning::Decision::PreparedIndices) {
                        const char* packed = std::getenv("CARA_GPU_PACKED_INPUTS");
                        if (packed && std::strcmp(packed, "1")==0 &&
                            !std::getenv("CARA_VERTEX_INDEX_CACHE")) {
                            const bool automaticUploads = !std::getenv("CARA_VERTEX_UPLOAD_REUSE") &&
                                !std::getenv("CARA_VERTEX_UPLOAD_ORDER_REUSE");
                            preparedIndices.Request(automaticUploads &&
                                !std::getenv("CARA_FASTINTERP_CACHE_ENTRIES"));
                            if (automaticUploads)
                                decodedCache.Request(&OpenGL::ScopedPreparedIndices::Requested);
                        }
                    }
                    if (tuning==Cara::Tuning::Decision::Predict) {
                        OpenGL::ShaderProgramManager::SetPredictiveWarmup(true);
                        s.use_shader_cache=true;
                        LOG_INFO(Frontend,"Automatic tuning: paced GLES shader preparation");
                    }
#endif
                });
            };
            auto result=[&] {
                if (![url.pathExtension.lowercaseString isEqual:@"7z"])
                    return loadGame();
                NSURL* caches=[NSFileManager.defaultManager URLsForDirectory:NSCachesDirectory
                                                                   inDomains:NSUserDomainMask].firstObject;
                NSURL* directory=[caches URLByAppendingPathComponent:@"Cartridges/7z" isDirectory:YES];
                FileUtil::SevenZipLoadScope archive(directory.fileSystemRepresentation?:"",
                    [self,session](std::uint64_t done,std::uint64_t total) {
                        if (!total || done>=total) return;
                        const float fraction=static_cast<float>(double(done)/double(total));
                        dispatch_async(dispatch_get_main_queue(), ^{
                            if (self->sessionGeneration==session && self->running && !self->stop)
                                [self showArchiveProgress:fraction];
                        });
                    });
                return loadGame();
            }();
            if (zip) zip->file.Close();
            if ([url.pathExtension.lowercaseString isEqual:@"7z"]) {
                LOG_INFO(Frontend,"7z system load took {:.3f}s, result={}",
                    std::chrono::duration<double>(std::chrono::steady_clock::now()-loadStart).count(),unsigned(result));
                dispatch_async(dispatch_get_main_queue(), ^{
                    if (self->sessionGeneration==session) self->archivePanel.hidden=YES;
                });
            }
            if(result==Core::System::ResultStatus::Success) {
                NSString* titleID=[NSString stringWithFormat:@"%016llX",(unsigned long long)system.GetTitleID()];
                reportTitle=titleID;
                if (!target_frames && system.GetTitleID())
                    [NSUserDefaults.standardUserDefaults setObject:titleID forKey:@"reportActiveTitle"];
                NSData* hash=[NSData dataWithBytes:system.StateGameHash().data() length:32];
                if (!target_frames
#ifdef CARA_PRIVATE_DLP
                    && !downloadGuest
#endif
                    )
                    suspendCheckpoint = CaraSuspendCheckpointURL(CaraSuspendDirectory(), hash,
                                                                  gpu_timing.render, gpu_timing.transfer);
                BOOL new3DS=Settings::values.is_new_3ds;
                NSMutableString* identity=[NSMutableString stringWithString:@"homebrew-"]; for(auto byte:system.StateGameHash()) [identity appendFormat:@"%02X",byte];
                NSString* stateID=system.GetTitleID()?titleID:identity;
                resumeDirectory=CaraInstantResumeURL(suspendCheckpoint,titleID,new3DS,
                    std::strcmp(CaraSelectedCPUBackend(),"dyncom")==0 ? 1 : 0);
                NSURL* states=[NSURL fileURLWithPath:[NSString stringWithUTF8String:FileUtil::GetUserPath(FileUtil::UserPath::StatesDir).c_str()] isDirectory:YES];
                historyFiles=CaraHistoryFiles(states,stateID,resumeDirectory,suspendCheckpoint);
#ifdef CARA_PRIVATE_DLP
                if (!downloadGuest)
#endif
                dispatch_async(dispatch_get_main_queue(),^{ if(self->sessionGeneration==session) { NSMutableDictionary* metadata=[@{@"titleID":titleID,@"stateID":stateID,@"gameHash":hash,@"new3DS":@(new3DS)} mutableCopy]; NSDictionary* fileInfo=[url resourceValuesForKeys:@[NSURLContentModificationDateKey,NSURLFileSizeKey] error:nil]; if(fileInfo[NSURLContentModificationDateKey]) metadata[@"romModified"]=fileInfo[NSURLContentModificationDateKey]; if(fileInfo[NSURLFileSizeKey]) metadata[@"romSize"]=fileInfo[NSURLFileSizeKey]; [self->libraryStore setMetadata:metadata forGame:url]; [self->libraryStore recordPlayed:url]; } });
                if (suspendCheckpoint && !showOnlineRooms && !std::getenv("CARA_PROFILE_LOAD") &&
                    !std::getenv("CARA_PROFILE_SAVE_FRAME") && !std::getenv("CARA_CAPTURE_FRAMES") &&
                    !std::getenv("CARA_STATE_TEST_SAVE_FRAME") && !std::getenv("CARA_STATE_TEST_LOAD_FRAME")) {
                    try {
                        if (resumeDirectory.fileSystemRepresentation) recovery.Open(resumeDirectory.fileSystemRepresentation);
                        NSDate* imported=[saveSync lastImportForTitle:titleID];
                        if (recovery.Restore(!requestedState.length && canRecover(),
                                [&](const std::string& path) { system.LoadStateFromPath(path); },
                                [&](const std::exception& error) {
                                    if (!system.IsPoweredOn()) throw;
                                    reportIssue=@"Automatic resume failed";
                                    LOG_WARNING(Frontend,"Skipping unavailable resume state: {}",error.what());
                                }, [&](const std::filesystem::path& file) {
                                    if (!imported) return true;
                                    NSURL* url=[NSURL fileURLWithFileSystemRepresentation:file.c_str()
                                        isDirectory:NO relativeToURL:nil];
                                    NSDate* date=nil;
                                    return [url getResourceValue:&date forKey:NSURLContentModificationDateKey error:nil]
                                        && [date compare:imported]==NSOrderedDescending;
                                })) {
                            reportSource=@"Automatic resume";
                            LOG_INFO(Frontend,"Restored automatic checkpoint");
                        }
                        if (recovery.AutoRestoreBlocked()) {
                            reportIssue=@"Automatic resume paused after repeated exits";
                            dispatch_async(dispatch_get_main_queue(), ^{
                                if (self->sessionGeneration==session)
                                    [self shellError:@"Resume paused" message:@"Cara stopped automatic resume after this game closed unexpectedly twice. Your checkpoints are safe in Game details → Save states. Start fresh or choose one there when you’re ready."];
                            });
                        }
                    } catch (const std::exception& error) {
                        recovery.Disable();
                        if (!system.IsPoweredOn()) result=Core::System::ResultStatus::ErrorUnknown;
                        LOG_WARNING(Frontend,"Instant Resume unavailable: {}",error.what());
                    }
                }
                if(requestedState.length && ![requestedState isEqual:CaraFreshStartSelection]) {
                    try {
                        if (relayClient) relayClient->Disconnect();
                        if ([requestedState hasPrefix:@"history:"]) {
                            NSURL* selected=CaraHistoryResolve(requestedState,historyFiles);
                            if (!selected) throw std::runtime_error("This checkpoint changed. Choose it again.");
                            system.LoadStateFromPath(selected.fileSystemRepresentation);
                        } else if ([requestedState isEqualToString:CaraSuspendSelection]) {
                            if (!suspendCheckpoint)
                                throw std::runtime_error("Suspended session is unavailable");
                            system.LoadStateFromPath(suspendCheckpoint.path.fileSystemRepresentation);
                        } else {
                            if (![requestedState.lastPathComponent isEqual:requestedState] ||
                                ![requestedState hasPrefix:[stateID stringByAppendingString:@"."]] ||
                                ![requestedState hasSuffix:@".carastate"])
                                throw std::runtime_error("Invalid state location");
                            system.LoadStateFromPath(FileUtil::GetUserPath(FileUtil::UserPath::StatesDir)+requestedState.UTF8String);
                        }
                        reportSource=@"Loaded checkpoint";
                    } catch(const std::exception& error) {
                        reportIssue=@"Checkpoint load failed";
                        // Do not replace a good checkpoint after a failed explicit load.
                        recovery.Disable();
                        if (!system.IsPoweredOn()) result=Core::System::ResultStatus::ErrorUnknown;
                        NSString* message=[NSString stringWithUTF8String:error.what()];
                        dispatch_async(dispatch_get_main_queue(),^{ [self shellError:@"State couldn’t load" message:message]; });
                        paused=true;
                    }
                }
            }
#ifdef CARA_IOS_GLES
            if (result==Core::System::ResultStatus::Success && std::getenv("CARA_UNIFORM_SELF_TEST")) {
                std::string error;
                auto* rasterizer=dynamic_cast<OpenGL::RasterizerOpenGL*>(VideoCore::Rasterizer());
                bool passed=false;
                try { passed=rasterizer && rasterizer->RunUniformReuseSelfTest(error); }
                catch (const std::exception& exception) { error=exception.what(); }
                catch (...) { error="Unknown uniform fixture exception"; }
                std::ofstream(user+"uniform-reuse-self-test.json")
                    << "{\"passed\":" << (passed?"true":"false") << ",\"detail\":" << std::quoted(error) << "}\n";
                if (!passed) { emuWindow->graphics_error=error; result=Core::System::ResultStatus::ErrorVideoCore; }
            }
            if (result==Core::System::ResultStatus::Success && std::getenv("CARA_SURFACE_SELF_TEST")) {
                std::string error;
                auto* rasterizer=dynamic_cast<OpenGL::RasterizerOpenGL*>(VideoCore::Rasterizer());
                bool passed=false;
                try {
                    passed=rasterizer && rasterizer->RunSurfaceCoherenceSelfTest(error);
                } catch (const std::exception& exception) {
                    error=std::string("Surface fixture exception: ")+exception.what();
                } catch (const char* exception) {
                    error=std::string("Surface fixture exception: ")+exception;
                } catch (...) {
                    error="Unknown surface fixture exception";
                }
                std::ofstream report(user+"surface-coherence-self-test.json");
                report << "{\"passed\":" << (passed?"true":"false") << ",\"detail\":" << std::quoted(error) << "}\n";
                if (!passed) { LOG_ERROR(Frontend,"Surface coherence fixture: {}",error); result=Core::System::ResultStatus::ErrorUnknown; }
            }
#endif
            if (result==Core::System::ResultStatus::Success && std::getenv("CARA_PROFILE_LOAD")) {
                try { if(relayClient) relayClient->Disconnect(); system.LoadStateFromPath(user + ComparisonCheckpointFilename(system)); }
                catch (const std::exception& error) {
                    LOG_ERROR(Frontend,"Comparison checkpoint: {}",error.what());
                    result=Core::System::ResultStatus::ErrorUnknown;
                }
            }
#ifdef CARA_PRIVATE_IOS_METAL_LCD
            const bool metal_learning_enabled = emuWindow->native_metal_only &&
                Common::AppleMetalPipelineLearning(target_frames != 0);
            const auto begin_metal_learning = [&] {
                return metal_learning_enabled && Cara::ConfigureNativeMetalLearning(
                    user, system.GetTitleID(), system.StateGameHash(),
                    system.GetAppLoader().ReadOnlineGameVersion()) && Cara::BeginNativeMetalWarmup();
            };
            bool learn_metal = result == Core::System::ResultStatus::Success && begin_metal_learning();
            const auto finish_metal_learning = [&] {
                if (learn_metal && !Cara::FinishNativeMetalWarmup())
                    LOG_WARNING(Frontend, "Unable to save the local Metal pipeline cache");
            };
#endif
            const auto restore_play_state = [&](auto&& load) {
                if (relayClient)
                    relayClient->Disconnect();
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                const auto previous_renderer = emuWindow->metal_renderer_generation;
                finish_metal_learning();
                const auto prewarm_restored_renderer = [&] {
                    if (emuWindow->metal_renderer_generation != previous_renderer) {
                        learn_metal = false;
                        if (system.IsPoweredOn())
                            learn_metal = begin_metal_learning();
                    }
                };
                try {
                    load();
                } catch (...) {
                    prewarm_restored_renderer();
                    throw;
                }
                prewarm_restored_renderer();
#else
                load();
#endif
                Cara::GuestGPUTrace::Arm(user + "guest-gpu-trace.csv");
            };
            if (result == Core::System::ResultStatus::Success) {
                LOG_INFO(Frontend, "Cara session title {:016X}, guest GPU timing render={} transfer={} refresh_relative={}",
                         system.GetTitleID(), gpu_timing.render, gpu_timing.transfer, gpu_timing.soften_render);
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                LOG_INFO(Frontend, "Metal async shaders enabled={}", Cara::UseMetalGeneralFragment());
#endif
            }
            if (result==Core::System::ResultStatus::Success) Cara::GuestGPUTrace::Arm(user+"guest-gpu-trace.csv");
#if defined(CARA_IOS_ONLINE_ROOMS) && !defined(CARA_IOS_DISABLE_PUBLIC_SHARING)
            NSDictionary<NSString*, NSString*>* roomIdentity=nil;
            if (!target_frames && result==Core::System::ResultStatus::Success && system.GetTitleID()) {
                const std::string version=system.GetAppLoader().ReadOnlineGameVersion();
                const auto& hash=system.StateGameHash();
                if (!version.empty() && std::any_of(hash.begin(),hash.end(),[](u8 byte) { return byte!=0; })) {
                    NSMutableString* hex=[NSMutableString stringWithCapacity:64];
                    for (u8 byte : hash) [hex appendFormat:@"%02x", static_cast<unsigned>(byte)];
                    roomIdentity=@{@"game_hash":[hex copy],
                        @"game_version":[NSString stringWithUTF8String:version.c_str()],
                        @"title_id":[NSString stringWithFormat:@"%016llx",(unsigned long long)system.GetTitleID()]};
                }
            }
#endif
            gameLoaded=result==Core::System::ResultStatus::Success;
            const char* open_error = gameLoaded ? nullptr : Frontend::Apple::GameOpenError(result, rom);
            dispatch_async(dispatch_get_main_queue(), ^{
                if (self->sessionGeneration!=session) return;
#if defined(CARA_IOS_ONLINE_ROOMS) && !defined(CARA_IOS_DISABLE_PUBLIC_SHARING)
                self->onlineGameIdentity=roomIdentity;
#endif
#ifdef CARA_PRIVATE_DLP
                if (downloadGuest) self->sessionNotice = nil;
#endif
                if (open_error && !self->sessionFailure)
                    self->sessionFailure = [NSString stringWithUTF8String:open_error];
                [self updateSessionPresentation];
#if defined(CARA_IOS_ONLINE_ROOMS) && !defined(CARA_IOS_DISABLE_PUBLIC_SHARING)
                if (showOnlineRooms && !self.presentedViewController)
                    [self showOnlineRoomsInNavigation:nil];
#endif
            });
            if (result == Core::System::ResultStatus::Success) {
                const auto benchmark_start = std::chrono::steady_clock::now();
                const auto host_seconds=[](std::chrono::steady_clock::time_point value) { return std::chrono::duration<double>(value.time_since_epoch()).count(); };
                const auto playSpeed=[&]()->unsigned {
                    if (!self->speedLimitEnabled.load()) return 0;
                    const unsigned normal=self->maximumSpeedLimit.load();
                    if (!self->fastForwardHeld.load() && !self->fastForwardToggled.load()) return normal;
                    const unsigned requested=self->fastForwardPercent.load();
                    return requested ? std::max(normal,requested) : 0;
                };
                unsigned paced_speed=self->maximumSpeedLimit.load();
                bool has_speed_override=false;
                if (const char* speed_override=std::getenv("CARA_MAX_SPEED_PERCENT")) {
                    char* end=nullptr;
                    const long value=std::strtol(speed_override,&end,10);
                    if (end!=speed_override && *end=='\0' && value>=50 && value<=200) {
                        paced_speed=unsigned(value); has_speed_override=true;
                    }
                }
                const char* bounded_pacing_env=std::getenv("CARA_BOUNDED_FRAME_PACING");
                const bool bounded_frame_pacing=!bounded_pacing_env || std::strcmp(bounded_pacing_env,"1")==0;
                Cara::FramePacer frame_pacer(paced_speed,bounded_frame_pacing);
                pace_frames=Cara::ShouldPaceFrames(target_frames!=0,benchmark_paced,has_speed_override,
                    playSpeed()!=0);
                const auto reset_pacing=[&](std::chrono::steady_clock::time_point at) {
                    const double seconds=host_seconds(at);
                    frame_pacer.Reset(seconds);
                    emuWindow->presentation_guard.Reset();
#ifdef CARA_PRIVATE_MOTION
                    [emuWindow->motion resetHistory];
#endif
                };
#ifdef CARA_IOS_GLES
                emuWindow->reportHistory.start(benchmark_start);
#endif
                reset_pacing(benchmark_start);
                unsigned paced_frame = emuWindow->frames;
                unsigned late_paced_frames = 0;
                bool was_paused = false;
                auto pause_started = benchmark_start;
                std::chrono::steady_clock::duration paused_duration{};
                recovery.Start(benchmark_start);
                bool advanced=false;
                auto last_frame_time = benchmark_start;
                unsigned timed_frame = 0;
                std::vector<double> frame_times;
                std::vector<std::pair<unsigned, std::chrono::nanoseconds::rep>> refresh_timing;
                if (capture_refresh_timing)
                    refresh_timing.reserve(target_frames);
                std::vector<std::string> timing_windows;
                auto previous_counters = Common::FrameTiming::counters;
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                auto previous_metal_cost = Cara::NativeMetalCost::spans;
                namespace MetalCost = Cara::NativeMetalCost;
                static constexpr std::array shader_phases{
                    MetalCost::RuntimeShaderTranslate, MetalCost::RuntimeVertexLibrary,
                    MetalCost::RuntimeFragmentLibrary, MetalCost::RenderPipelineCreate,
                    MetalCost::ReserveWait, MetalCost::ArenaWait, MetalCost::FlushExportGuest,
                    MetalCost::Record, MetalCost::Present, MetalCost::GeneralFragmentDraws,
                    MetalCost::VertexUploadToDraw, MetalCost::VertexAnyUploadToDraw,
                    MetalCost::VertexUploadUnobserved,
                    MetalCost::VertexFallbackDraws};
                const bool trace_shader_refresh = capture_refresh_timing && !refreshOnly && emuWindow->native_metal_only &&
                                                  MetalCost::Enabled();
                struct MetalRefresh {
                    unsigned refresh;
                    u64 pica_lists, pica_draws, top_swaps;
                    std::array<MetalCost::Span, shader_phases.size()> work;
                };
                std::vector<MetalRefresh> shader_refreshes;
                auto previous_shader_cost = previous_metal_cost;
                auto previous_refresh_counters = previous_counters;
                if (trace_shader_refresh)
                    shader_refreshes.reserve(target_frames);
#endif
                const bool category_timing=Common::FrameTiming::counters.enabled && Common::CPUCategoryTiming::DiagnosticEnabled();
                Common::CPUCategoryTiming::Counters previous_categories{};
                double category_clock_ns_per_read=0;
                bool category_clock_calibrated=false;
                if (category_timing) {
                    Common::CPUCategoryTiming::Reset();
                    std::uint64_t begin=0,end=0,value=0;
                    unsigned good=0;
                    if (Common::CPUCategoryTiming::ReadThreadCPUTime(nullptr,begin)) {
                        for (unsigned i=0;i<4096;++i) good+=Common::CPUCategoryTiming::ReadThreadCPUTime(nullptr,value);
                        category_clock_calibrated=Common::CPUCategoryTiming::ReadThreadCPUTime(nullptr,end) && good==4096 && end>=begin;
                        if (category_clock_calibrated) category_clock_ns_per_read=double(end-begin)/4097;
                    }
                    previous_categories=Common::CPUCategoryTiming::Snapshot();
                }
                const bool host_cpu_timing=std::getenv("CARA_HOST_CPU_TIMING")!=nullptr;
                const auto read_host_cpu=[]() -> std::pair<double,double> {
                    timespec thread{}; rusage process{};
                    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID,&thread)!=0 || getrusage(RUSAGE_SELF,&process)!=0)
                        return {-1.0,-1.0};
                    return {double(thread.tv_sec)+double(thread.tv_nsec)*1e-9,
                            double(process.ru_utime.tv_sec+process.ru_stime.tv_sec)+
                            double(process.ru_utime.tv_usec+process.ru_stime.tv_usec)*1e-6};
                };
                auto previous_host_cpu=host_cpu_timing?read_host_cpu():std::pair<double,double>{0,0};

                std::vector<unsigned> test_press_frames;
                const char* press_frames_env = std::getenv("CARA_TEST_PRESS_A_FRAMES");
                if (target_frames && press_frames_env) {
                    std::istringstream stream(press_frames_env);
                    std::string item;
                    while (std::getline(stream, item, ',')) {
                        const long value = std::strtol(item.c_str(), nullptr, 10);
                        if (value > 0 && value < target_frames) test_press_frames.push_back(unsigned(value));
                    }
                    std::sort(test_press_frames.begin(), test_press_frames.end());
                    test_press_frames.erase(std::unique(test_press_frames.begin(), test_press_frames.end()), test_press_frames.end());
                }
                struct TestCircleSegment { unsigned begin,end; float x,y; };
                std::vector<TestCircleSegment> test_circle_segments;
                if (target_frames) {
                    if (const char* movement=std::getenv("CARA_TEST_CIRCLE_SEGMENTS")) {
                        std::istringstream stream(movement); std::string item;
                        while (std::getline(stream,item,',')) {
                            TestCircleSegment segment{}; char trailing{};
                            if (std::sscanf(item.c_str(),"%u:%u:%f:%f%c",&segment.begin,&segment.end,&segment.x,&segment.y,&trailing)==4 &&
                                segment.begin<segment.end && segment.end<=target_frames &&
                                std::isfinite(segment.x) && std::isfinite(segment.y) &&
                                std::abs(segment.x)<=1 && std::abs(segment.y)<=1)
                                test_circle_segments.push_back(segment);
                        }
                    }
                }
                // Diagnostic touch input uses emulated refresh counts, like the A/circle scripts.
                // It is unavailable during normal play and follows the same packed HID touch path.
                struct TestTouchSegment { unsigned begin,end,x,y; };
                std::vector<TestTouchSegment> test_touch_segments;
                if (target_frames) {
                    if (const char* touches=std::getenv("CARA_TEST_TOUCH_SEGMENTS")) {
                        std::istringstream stream(touches); std::string item;
                        while (std::getline(stream,item,',')) {
                            TestTouchSegment segment{}; char trailing{};
                            if (std::sscanf(item.c_str(),"%u:%u:%u:%u%c",&segment.begin,&segment.end,&segment.x,&segment.y,&trailing)==4 &&
                                segment.begin<segment.end && segment.end<=target_frames &&
                                segment.x<320 && segment.y<240)
                                test_touch_segments.push_back(segment);
                        }
                    }
                }
                struct TestButtonSegment { unsigned begin,end; unsigned button; };
                std::vector<TestButtonSegment> test_button_segments;
                if (target_frames) {
                    if (const char* segments=std::getenv("CARA_TEST_BUTTON_SEGMENTS")) {
                        std::istringstream stream(segments);
                        std::string item;
                        const auto& names=Settings::NativeButton::mapping;
                        while (std::getline(stream,item,',')) {
                            unsigned begin=0,end=0;
                            char name[32]{}, trailing{};
                            if (std::sscanf(item.c_str(),"%u:%u:%31[a-z_0-9]%c",&begin,&end,name,&trailing)!=3 ||
                                begin>=end || end>target_frames)
                                continue;
                            const auto button=std::find_if(names.begin(),names.end(),
                                [&](const char* candidate) { return std::string_view(candidate)==name; });
                            if (button!=names.end())
                                test_button_segments.push_back({begin,end,unsigned(button-names.begin())});
                        }
                    }
                }
                unsigned test_button_frame=~0u;
                std::array<bool, Settings::NativeButton::NumButtons> test_button_pressed{};
                unsigned test_touch_frame=~0u;
                unsigned test_circle_frame=~0u;
                size_t next_test_press = 0;
                unsigned active_test_press = 0;
                const char* window_env = std::getenv("CARA_TIMING_WINDOW_FRAMES");
                const unsigned window_frames = window_env ? unsigned(std::clamp(std::strtol(window_env, nullptr, 10), 60L, 600L)) : 600;
                const bool audio_diagnostics=std::getenv("CARA_AUDIO_DIAGNOSTICS")!=nullptr;
                unsigned audio_report_frame=0;
                Cara::AdaptiveClock clock_control;
                clock_control.SetEnabled(self->adaptiveCPU.load());
                const auto policy_clock=[&]() { return self->adaptiveCPU.load()?clock_control.Percent():self->fixedGuestClock.load(); };
                self->guestClock=policy_clock();
                unsigned clock_frame=emuWindow->frames;
                auto clock_frame_time=std::chrono::steady_clock::now();
                double clock_work_seconds=0;
                const auto reset_clock_samples=[&]() {
                    clock_control.ResetSamples(); clock_work_seconds=0;
                    clock_frame=emuWindow->frames; clock_frame_time=std::chrono::steady_clock::now();
                    if (system.IsPoweredOn()) system.CoreTiming().UpdateClockSpeed(policy_clock());
                    self->guestClock=policy_clock();
                };
                // A restored state may carry an adaptive underclock. Apply the current
                // frontend policy before the first slice, including fixed-clock tests.
                reset_clock_samples();
                LOG_INFO(Frontend,"Session guest CPU policy: {}%",policy_clock());
                // Read-only field diagnostics run only in an explicit benchmark,
                // after state restoration and current-clock policy application.
                NSMutableDictionary* profile_memory_report=nil;
                NSArray* profile_memory_probes=nil;
                bool profile_memory_frame_300=false;
                bool profile_memory_frame_300_done=false;
                const auto write_profile_memory=[&](NSString* phase) {
                    if (!profile_memory_report) return;
                    if (profile_memory_probes)
                        [profile_memory_report[@"samples"] addObject:CaptureProfileMemoryU32(system,
                            profile_memory_probes,emuWindow->frames,phase)];
                    NSError* error=nil;
                    NSData* json=[NSJSONSerialization dataWithJSONObject:profile_memory_report
                        options:NSJSONWritingPrettyPrinted error:&error];
                    NSString* path=[NSString stringWithUTF8String:(user+"profile-memory-u32.json").c_str()];
                    if (!json || ![json writeToFile:path options:NSDataWritingAtomic error:&error])
                        LOG_ERROR(Frontend,"Memory u32 diagnostic report: {}",error.localizedDescription.UTF8String?:"unknown error");
                };
                if (target_frames) {
                    if (const char* input=std::getenv("CARA_PROFILE_MEMORY_U32")) {
                        profile_memory_report=[@{@"title_id":@(system.GetTitleID()),
                            @"engine_build_fingerprint":[NSString stringWithUTF8String:Core::GetSaveStateBuildFingerprint()],
                            @"read_only":@YES,@"benchmark_only":@YES,@"ordinary_ram_only":@YES,
                            @"samples":[NSMutableArray array]} mutableCopy];
                        const std::size_t length=strnlen(input,4097);
                        NSError* error=nil;
                        id parsed=length<=4096?[NSJSONSerialization JSONObjectWithData:
                            [NSData dataWithBytes:input length:length] options:0 error:&error]:nil;
                        if (![parsed isKindOfClass:NSArray.class] || [parsed count]<1 || [parsed count]>8)
                            profile_memory_report[@"configuration_error"]=@"Expected JSON array of 1..8 probes, at most 4096 bytes";
                        else profile_memory_probes=parsed;
                        const char* repeat=std::getenv("CARA_PROFILE_MEMORY_U32_FRAME_300");
                        profile_memory_frame_300=profile_memory_probes && repeat && std::strcmp(repeat,"1")==0;
                        write_profile_memory(@"before_runloop_after_clock_reset");
                    }
                }
                const auto state_test_frame=[](const char* name) -> unsigned {
                    const char* value=std::getenv(name);
                    return value?unsigned(std::clamp(std::strtol(value,nullptr,10),0L,100000L)):0;
                };
                const unsigned state_save_frame=state_test_frame("CARA_STATE_TEST_SAVE_FRAME");
                const unsigned state_load_frame=state_test_frame("CARA_STATE_TEST_LOAD_FRAME");
                bool state_saved=false,state_loaded=false;
                const unsigned profile_save_frame=state_test_frame("CARA_PROFILE_SAVE_FRAME");
                const unsigned test_start_frame=state_test_frame("CARA_TEST_HOLD_START_FRAME");
                bool profile_saved=false,test_start_pressed=false,test_start_released=false;

                std::array<u64,69> saved_execution{};
                const auto execution_snapshot=[&]() {
                    std::array<u64,69> snapshot{};
                    for (unsigned cpu=0;cpu<4;++cpu) {
                        for (unsigned reg=0;reg<16;++reg) snapshot[cpu*17+reg]=system.GetCore(cpu).GetReg(reg);
                        snapshot[cpu*17+16]=system.GetCore(cpu).GetCPSR();
                    }
                    snapshot.back()=system.CoreTiming().GetGlobalTicks(); return snapshot;
                };
                const auto state_test_report=[&](const std::string& error) {
                    std::ofstream report(user+"save-state-test-status.json",std::ios::trunc);
                    report << "{\"saved\":" << state_saved << ",\"loaded\":" << state_loaded << ",\"frame\":" << emuWindow->frames << ",\"failed\":" << !error.empty() << "}";
                    if (!error.empty()) LOG_ERROR(Frontend,"Save-state device test: {}",error);
                };
#ifdef CARA_INTERNAL_HOST_PC_SAMPLER
                const char* host_pc_switch=std::getenv("CARA_HOST_PC_SAMPLER");
                const bool host_pc_enabled=target_frames && host_pc_switch && std::strcmp(host_pc_switch,"1")==0;
                Cara::HostPcSampler host_pc_sampler(host_pc_enabled);
                // Guard owns teardown on exceptional exits too. The sampler must join
                // while its registered emulation thread and core still exist.
                const auto finish_host_pc=[&](Cara::HostPcSampler*) noexcept {
                    try {
                        host_pc_sampler.StopAndWrite(user+"host-pc-samples.json",Core::GetSaveStateBuildFingerprint());
                    } catch (...) { /* Destructor still joins; report writing is best effort. */ }
                };
                std::unique_ptr<Cara::HostPcSampler,decltype(finish_host_pc)> host_pc_guard(&host_pc_sampler,finish_host_pc);
#endif
                while (!stop && (!target_frames || emuWindow->frames < target_frames)) {
#ifdef CARA_INTERNAL_HOST_PC_SAMPLER
                    host_pc_sampler.OnFrame(emuWindow->frames);
#endif
                    if (self->adaptiveCPUDirty.exchange(false)) {
                        clock_control.SetEnabled(self->adaptiveCPU.load()); reset_clock_samples();
                    }
                    if (self->stretchAudioDirty.exchange(false)) {
                        s.enable_audio_stretching=self->stretchAudio.load();
                        system.DSP().EnableStretching(s.enable_audio_stretching);
                    }
                    try {
                        if (profile_save_frame && !profile_saved && emuWindow->frames>=profile_save_frame) {
                            profile_saved=true; // One attempt; an unsupported checkpoint must not end play.
                            std::string failure;
                            try { system.SaveStateToPath(user + ComparisonCheckpointFilename(system)); }
                            catch (const std::exception& error) { failure=error.what(); }
                            std::ofstream(user+"profile-checkpoint-status.json")
                                << "{\"saved\":" << (failure.empty()?"true":"false") << ",\"frame\":" << emuWindow->frames
                                << ",\"title_id\":" << system.GetTitleID()
                                << ",\"engine_build_fingerprint\":" << std::quoted(Core::GetSaveStateBuildFingerprint())
                                << ",\"rom_filename\":" << std::quoted(std::string(FileUtil::GetFilename(rom)))
                                << ",\"detail\":" << std::quoted(failure) << "}\n";
                            if (failure.empty()) LOG_INFO(Frontend,"Comparison checkpoint saved at frame {}",emuWindow->frames);
                            else LOG_ERROR(Frontend,"Comparison checkpoint failed: {}",failure);
                        }
                        if (state_save_frame && !state_saved && emuWindow->frames>=state_save_frame) {
                            saved_execution=execution_snapshot();
                            system.SaveStateToPath(user+"device-test.carastate"); state_saved=true; state_test_report("");
                        }
                        if (state_saved && state_load_frame && !state_loaded && emuWindow->frames>=state_load_frame) {
                            AudioCore::SetIOSAudioPaused(true);
                            restore_play_state([&] { system.LoadStateFromPath(user+"device-test.carastate"); });
                            if (execution_snapshot()!=saved_execution) throw std::runtime_error("CPU/timing did not match saved checkpoint");
                            state_loaded=true; state_test_report(""); reset_clock_samples();
                            reset_pacing(std::chrono::steady_clock::now()); paced_frame=emuWindow->frames;
                            AudioCore::SetIOSAudioPaused(paused);
                        }
                    } catch (const std::exception& error) {
                        state_test_report(error.what()); result=Core::System::ResultStatus::ErrorUnknown; break;
                    }
                    if (self->figureCommand.load(std::memory_order_acquire)) {
                        std::lock_guard lock(self->figureLock);
                        int request=self->figureCommand.exchange(0);
                        auto nfc=system.ServiceManager().GetService<Service::NFC::Module::Interface>("nfc:u");
                        if (nfc && request==1)
                            nfc->PresentFigure(self->pendingFigure.uid,self->pendingFigure.model);
                        else if (nfc && request==2)
                            nfc->RemoveAmiibo();
                        self->pendingFigure={};
                    }
                    if (purgeRewind.exchange(false)) {
                        rewindHistory.Clear();
#ifdef CARA_IOS_GLES
                        // The owner loop still runs while a game is paused.
                        if (auto* gl = dynamic_cast<OpenGL::RasterizerOpenGL*>(VideoCore::Rasterizer()))
                            gl->TrimVertexCachesIfNeeded();
#endif
                    }
                    if (paused && rewindHistory.Count()) configureRewind();
                    if (const int command=stateCommand.exchange(0,std::memory_order_acq_rel)) {
                        std::string failure;
                        try {
                            if (command==102) {
                                if (!configureRewind()) throw std::runtime_error("Rewind unavailable in this session");
                                if (!rewindHistory.Count() && !rewindFailure.empty())
                                    throw std::runtime_error(rewindFailure);
                                AudioCore::SetIOSAudioPaused(true);
                                restore_play_state([&] {
                                    rewindHistory.Step(rewindSave,[&](std::istream& stream) {
                                        iarchive archive(stream);
                                        archive & system;
                                    },[&] { if (system.IsPoweredOn()) system.Shutdown(); });
                                });
                            } else if (command==101) system.SaveStateToPath(user + ComparisonCheckpointFilename(system));
                            else {
                                NSString* name=expectedSlotName;
                                NSURL* folder=[NSURL fileURLWithPath:[NSString stringWithUTF8String:FileUtil::GetUserPath(FileUtil::UserPath::StatesDir).c_str()] isDirectory:YES];
                                NSURL* file=command==-103 ? CaraHistoryResolve(name,historyFiles) :
                                    [folder URLByAppendingPathComponent:name];
                                const bool same=command==-103 ? file!=nil : expectedSlotHeader ?
                                    [expectedSlotHeader isEqual:CaraPreviewHeader(file)] :
                                    ![NSFileManager.defaultManager fileExistsAtPath:file.path];
                                if (!same) throw std::runtime_error("This checkpoint changed. Reopen the menu and choose it again.");
                                if (command>0) {
                                    system.SaveState(unsigned(command));
                                    CaraRotatePreview(file,[file URLByAppendingPathExtension:@"previous"]);
                                    CaraRotatePreview(file,[file URLByAppendingPathExtension:@"v1-backup"]);
                                    CaraWritePreview(file,CaraPreviewURL(file),captureStatePreview());
                                    [stateSync captureCommittedSave];
                                } else {
                                    // Keep the selected file intact until the loader has validated it,
                                    // including when the user is undoing their previous load.
                                    NSURL* undo=historyFiles[@"before-load"];
                                    if (!undo) throw std::runtime_error("Unable to identify the game for a recovery checkpoint.");
                                    NSURL* stage=[resumeDirectory URLByAppendingPathComponent:@"before-load.stage"];
                                    // Only the unpublished staging file is disposable. Never
                                    // recursively remove a folder at an unexpected path.
                                    if (::unlink(stage.fileSystemRepresentation)!=0 && errno!=ENOENT)
                                        throw std::runtime_error("Unable to prepare the undo checkpoint.");
                                    NSData* jpeg=captureStatePreview();
                                    system.SaveStateToPath(stage.fileSystemRepresentation);
                                    try {
                                        rewindHistory.Clear();
                                        restore_play_state([&] { system.LoadStateFromPath(file.fileSystemRepresentation); });
                                        reportSource=@"Loaded checkpoint";
                                    } catch (...) {
                                        ::unlink(stage.fileSystemRepresentation);
                                        throw;
                                    }
                                    if (std::rename(stage.fileSystemRepresentation,undo.fileSystemRepresentation)!=0)
                                        throw std::runtime_error("State loaded but the undo checkpoint could not be published.");
                                    CaraWritePreview(undo,CaraPreviewURL(undo),jpeg);
                                }
                            }
                        } catch (const std::exception& error) { failure=error.what(); }
                        if (!failure.empty()) reportIssue=command==102?@"Rewind failed":
                            command>0?@"Save failed":@"Load failed";
                        else if (command==102) reportSource=@"Rewind";
                        reset_clock_samples();
                        reset_pacing(std::chrono::steady_clock::now()); paced_frame=emuWindow->frames;
                        const bool powered=system.IsPoweredOn();
                        NSString* message=failure.empty()?[NSString stringWithFormat:@"State %@ in slot %d",command>0?@"saved":@"loaded",std::abs(command)]:[NSString stringWithUTF8String:failure.c_str()];
                        if (command==102) {
                            AudioCore::SetIOSAudioPaused(paused || stop || !powered);
                            if (failure.empty()) message=@"Rewound";
                        }
                        if (command==-103 && failure.empty()) message=@"Checkpoint restored";
                        if (command==101 && failure.empty()) message=@"Comparison checkpoint saved";
                        dispatch_async(dispatch_get_main_queue(), ^{
                            if (self->sessionGeneration!=session) return;
                            self->sessionNotice=message;
                            [self updateSessionPresentation];
                            dispatch_after(dispatch_time(DISPATCH_TIME_NOW,2*NSEC_PER_SEC),dispatch_get_main_queue(),^{
                                if (self->sessionGeneration==session && self->sessionNotice==message) { self->sessionNotice=nil; [self updateSessionPresentation]; }
                            });
                            if (command==102) return; // Gestures run during play, menus already resumed.
                            if (!failure.empty()) {
                                UIAlertController* alert=[UIAlertController alertControllerWithTitle:command>0?@"Save failed":@"Load failed" message:message preferredStyle:UIAlertControllerStyleAlert];
                                [alert addAction:[UIAlertAction cara_actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:^(UIAlertAction* action) { [self resumeFromMenu]; }]];
                                [self presentViewController:alert animated:YES completion:nil];
                            } else [self resumeFromMenu];
                        });
                        if (!powered) { result=Core::System::ResultStatus::ErrorUnknown; break; }
                    }
                    if (const auto task = pendingSuspendTask.exchange(UIBackgroundTaskInvalid);
                        task != UIBackgroundTaskInvalid) {
                        NSData* suspendPreview=nil;
                        bool canSave = paused && !stop && system.IsPoweredOn() && suspendCheckpoint;
                        if (!canSave)
                            LOG_WARNING(Frontend, "Paused emulation session is unavailable for suspend");
                        if (canSave) {
                            try {
                                suspendPreview=captureStatePreview();
                                Memory::RasterizerClearAll(true);
                                if (auto* rasterizer = VideoCore::Rasterizer())
                                    rasterizer->FlushDeferredDraws();
#ifdef CARA_IOS_GLES
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                                if (!emuWindow->native_metal_only)
#endif
                                    glFinish();
#endif
                            } catch (const std::exception& error) {
                                canSave = false;
                                LOG_WARNING(Frontend, "Unable to flush suspended session: {}", error.what());
                            } catch (...) {
                                canSave = false;
                                LOG_WARNING(Frontend, "Unable to flush suspended session");
                            }
                        }
                        dispatch_semaphore_signal(suspendGraphicsReady);
                        if (canSave) {
                            try {
                                system.SaveStateToPath(suspendCheckpoint.path.fileSystemRepresentation);
                                CaraWritePreview(suspendCheckpoint,CaraPreviewURL(suspendCheckpoint),suspendPreview);
                                LOG_INFO(Frontend, "Suspended session checkpoint committed");
                                if (canRecover() && advanced) {
                                    try {
                                        recovery.Suspended(suspendCheckpoint.fileSystemRepresentation);
                                        CaraPublishResumePreview(resumeDirectory,suspendPreview);
                                    }
                                    catch (const std::exception& error) {
                                        LOG_WARNING(Frontend,"Could not reuse suspend checkpoint: {}",error.what());
                                    }
                                }
                            } catch (const std::exception& error) {
                                LOG_WARNING(Frontend, "Unable to save suspended session: {}", error.what());
                            } catch (...) {
                                LOG_WARNING(Frontend, "Unable to save suspended session");
                            }
                        }
                        dispatch_async(dispatch_get_main_queue(), ^{ [self finishSuspendTask:task]; });
                    }
                    if (const unsigned ticket=reportRequest.exchange(0)) {
                        @autoreleasepool {
                            NSData* image=captureStatePreview(true);
                            NSMutableString* details=[NSMutableString stringWithFormat:@"%@ · %s\n",
                                reportSource,CaraSelectedCPUBackend()];
                            if (reportIssue.length) [details appendFormat:@"Last issue: %@\n",reportIssue];
                            auto cfg=Service::CFG::GetModule(system);
                            unsigned region=cfg?cfg->GetRegionValue():99;
                            const auto version=system.GetAppLoader().ReadOnlineGameVersion();
                            [details appendFormat:@"Console region %@ · %s · %@\n",
                                region<7?(@[@"Japan",@"USA",@"Europe",@"Australia",@"China",@"Korea",@"Taiwan"])[region]:@"unknown",
                                version.empty()?"revision unknown":version.c_str(),s.is_new_3ds?@"New 3DS":@"3DS"];
                            [details appendFormat:@"Guest clock %u%%%@ · Speed limit %@\n",guestClock.load(),
                                adaptiveCPU.load()?@" adaptive":@" fixed",
                                speedLimitEnabled.load()?[NSString stringWithFormat:@"%u%%",maximumSpeedLimit.load()]:@"off"];
#ifdef CARA_IOS_GLES
                            const auto& opt=Cara::lcd_options;
                            [details appendFormat:@"%@ %u× · Adaptive frame skip %@ · GPU shaders %@ · Cache %@\nLCD %@ · Smooth %@ · Stereo %@ · Texture packs %@\n",
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                                emuWindow->native_metal_only?@"Metal":@"OpenGL ES",
#else
                                @"OpenGL ES",
#endif
                                unsigned(emuWindow->presentation_scale),emuWindow->adaptiveFrameSkip.load()?@"on":@"off",
                                s.use_hw_shader?@"on":@"off",s.use_shader_cache?@"on":@"off",opt.lcd?@"on":@"off",
                                opt.smooth?@"on":@"off",opt.stereo?@"on":@"off",s.custom_textures?@"on":@"off"];
                            [details appendString:Cara::Reports::Summary(emuWindow->reportHistory)];
#endif
                            std::string title;
                            system.GetAppLoader().ReadTitle(title);
                            NSString* gameName=[NSString stringWithUTF8String:title.c_str()];
                            NSString* key=reportTitle;
                            dispatch_async(dispatch_get_main_queue(), ^{
                                if (self->sessionGeneration!=session || self->reportSerial!=ticket || !self->reportPresenter) return;
                                ++self->reportSerial;
                                [self presentGameReport:key details:details photo:image game:gameName];
                            });
                        }
                    }
                    if (paused) {
                        if (!was_paused) pause_started = std::chrono::steady_clock::now();
                        was_paused = true; std::this_thread::sleep_for(std::chrono::milliseconds(30)); continue;
                    }
                    if (was_paused) {
                        const auto resumed = std::chrono::steady_clock::now();
                        paused_duration += resumed - pause_started;
                        last_frame_time += resumed - pause_started;
#ifdef CARA_IOS_GLES
                        emuWindow->reportHistory.start(resumed);
#endif
                        reset_pacing(resumed); paced_frame=emuWindow->frames;
                        was_paused = false; reset_clock_samples();
                    }
                    if (test_start_frame && !test_start_pressed && emuWindow->frames>=test_start_frame) {
                        buttons.Press(Settings::NativeButton::Start); test_start_pressed=true;
                    }
                    if (test_start_pressed && !test_start_released && emuWindow->frames>=test_start_frame+120) {
                        buttons.Release(Settings::NativeButton::Start); test_start_released=true;
                    }
                    if (active_test_press && emuWindow->frames >= active_test_press + 6) {
                        buttons.Release(Settings::NativeButton::A); active_test_press = 0;
                    }
                    if (!active_test_press && next_test_press < test_press_frames.size() &&
                        emuWindow->frames >= test_press_frames[next_test_press]) {
                        buttons.Press(Settings::NativeButton::A);
                        active_test_press = emuWindow->frames; ++next_test_press;
                    }
                    if (!test_button_segments.empty() && test_button_frame!=emuWindow->frames) {
                        test_button_frame=emuWindow->frames;
                        std::array<bool, Settings::NativeButton::NumButtons> next_buttons{};
                        for (const auto& segment:test_button_segments) {
                            // The existing A and START scripts own those buttons when supplied.
                            if ((segment.button==Settings::NativeButton::A && !test_press_frames.empty()) ||
                                (segment.button==Settings::NativeButton::Start && test_start_frame))
                                continue;
                            if (test_button_frame>=segment.begin && test_button_frame<segment.end)
                                next_buttons[segment.button]=true;
                        }
                        for (unsigned button=0;button<next_buttons.size();++button) {
                            if (next_buttons[button]==test_button_pressed[button])
                                continue;
                            if (next_buttons[button])
                                buttons.Press(button);
                            else
                                buttons.Release(button);
                        }
                        test_button_pressed=next_buttons;
                    }
                    if (!test_circle_segments.empty() && test_circle_frame!=emuWindow->frames) {
                        test_circle_frame=emuWindow->frames;
                        float x=0,y=0;
                        for (const auto& segment:test_circle_segments) {
                            if (test_circle_frame>=segment.begin && test_circle_frame<segment.end) {
                                x=segment.x; y=segment.y; break;
                            }
                        }
                        circleX=x; circleY=y;
                    }
                    if (!test_touch_segments.empty() && test_touch_frame!=emuWindow->frames) {
                        test_touch_frame=emuWindow->frames;
                        int touch=-1;
                        for (const auto& segment:test_touch_segments) {
                            if (test_touch_frame>=segment.begin && test_touch_frame<segment.end) {
                                touch=int(segment.x | (segment.y<<16)); break;
                            }
                        }
                        emuWindow->touch=touch;
                    }
                    static uint64_t observedSave=0;
                    static unsigned saveFrame=0;
                    const uint64_t generation=Cara::save_commit_generation.load(std::memory_order_relaxed);
                    if (generation!=observedSave) { observedSave=generation; saveFrame=emuWindow->frames+120; }
                    if (saveFrame && emuWindow->frames>=saveFrame) { saveFrame=0; std::fflush(nullptr); [saveSync captureCommittedSave]; }
                    const auto work_started=clock_control.Enabled()?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
                    emuWindow->presentation_paced=Cara::ShouldPaceFrames(target_frames!=0,
                        benchmark_paced,has_speed_override,playSpeed()!=0);
                    emuWindow->presentation_speed=has_speed_override?paced_speed:std::max(1u,playSpeed());
#ifdef CARA_PRIVATE_MOTION
                    if (adaptiveCPU.load() || fixedGuestClock.load()!=100) [emuWindow->motion fallback];
#endif
                    Network::DrainRelayPackets(system);
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                    if (emuWindow->native_metal_only) {
                        try {
                            @autoreleasepool {
                                result = system.RunLoop();
                            }
                        } catch (const std::exception& error) {
                            Cara::AbortNativeMetalRendering();
                            emuWindow->graphics_error = error.what();
                            LOG_ERROR(Frontend, "Metal session stopped: {}", error.what());
                            result = Core::System::ResultStatus::ErrorVideoCore;
                        }
                    } else
#endif
                    {
                        result = system.RunLoop();
                    }
                    Cara::GuestGPUTrace::Flush();
                    if (Cara::GuestGPUTrace::TakeExportError())
                        LOG_ERROR(Frontend, "Guest GPU trace export failed: {}", Cara::GuestGPUTrace::output_path);
                    if (profile_memory_frame_300 && !profile_memory_frame_300_done && emuWindow->frames>=300 &&
                        result==Core::System::ResultStatus::Success) {
                        profile_memory_frame_300_done=true;
                        write_profile_memory(@"frame_300_or_next_runloop_boundary");
                    }
                    if (clock_control.Enabled()) clock_work_seconds+=std::chrono::duration<double>(std::chrono::steady_clock::now()-work_started).count();
                    if (audio_diagnostics && !target_frames && emuWindow->frames >= audio_report_frame+60) {
                        const auto audio=system.DSP().GetOutputCounters();
                        AudioCore::WriteIOSAudioDiagnostics(user+"audio-status.json",audio.requested,audio.supplied,audio.underruns); audio_report_frame=emuWindow->frames;
                    }
                    if (!emuWindow->graphics_error.empty()) result = Core::System::ResultStatus::ErrorVideoCore;
                    if (result != Core::System::ResultStatus::Success) break;
                    if ((Common::FrameTiming::counters.enabled || refreshOnly) && emuWindow->frames != timed_frame) {
                        const auto now = std::chrono::steady_clock::now();
                        if (!refreshOnly)
                            frame_times.push_back(std::chrono::duration<double, std::milli>(now - last_frame_time).count());
                        if (capture_refresh_timing)
                            refresh_timing.emplace_back(emuWindow->frames,
                                std::chrono::duration_cast<std::chrono::nanoseconds>(now - last_frame_time).count());
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                        if (trace_shader_refresh) {
                            const auto& counters = Common::FrameTiming::counters;
                            MetalRefresh entry{
                                emuWindow->frames,
                                counters.pica_command_lists - previous_refresh_counters.pica_command_lists,
                                counters.pica_draw_requests - previous_refresh_counters.pica_draw_requests,
                                counters.top_buffer_swaps - previous_refresh_counters.top_buffer_swaps,
                                {}};
                            previous_refresh_counters.pica_command_lists = counters.pica_command_lists;
                            previous_refresh_counters.pica_draw_requests = counters.pica_draw_requests;
                            previous_refresh_counters.top_buffer_swaps = counters.top_buffer_swaps;
                            for (std::size_t i = 0; i < shader_phases.size(); ++i) {
                                const auto phase = shader_phases[i];
                                const auto current = MetalCost::spans[phase];
                                auto& previous = previous_shader_cost[phase];
                                entry.work[i] = {current.calls - previous.calls,
                                                 current.ns - previous.ns};
                                previous = current;
                            }
                            shader_refreshes.push_back(entry);
                        }
#endif
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                        if (target_frames && emuWindow->native_metal_only &&
                            CaptureBurst(emuWindow->frames, "CARA_METAL_PARITY_START",
                                         "CARA_METAL_PARITY_COUNT")) {
                            const auto sample_dir = user + "parity-" +
                                std::to_string(emuWindow->frames) + '/';
                            FileUtil::CreateFullPath(sample_dir);
                            if (!Cara::WriteNativeMetalCapture(sample_dir))
                                throw std::runtime_error("Could not retain Metal parity sample");
                        }
#endif
#ifdef CARA_IOS_GLES
                        if (target_frames &&
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                            !emuWindow->native_metal_only &&
#endif
                            CaptureBurst(emuWindow->frames, "CARA_GLES_PARITY_START",
                                         "CARA_GLES_PARITY_COUNT")) {
                            const auto directory = user + "parity-" + std::to_string(emuWindow->frames) + '/';
                            FileUtil::CreateFullPath(directory);
                            if (!WriteGlesCapture(*emuWindow, directory))
                                throw std::runtime_error("Could not retain GLES parity sample");
                        }
#endif
                        last_frame_time = now;
                        timed_frame = emuWindow->frames;
                        if (!refreshOnly && (frame_times.size() == window_frames || (target_frames && timed_frame == target_frames))) {
                            double total_ms = 0;
                            unsigned late = 0;
                            for (double ms : frame_times) {
                                total_ms += ms;
                                if (ms > 1000.0 / 59.833997376556916) ++late;
                            }
                            std::sort(frame_times.begin(), frame_times.end());
                            const auto current = Common::FrameTiming::counters;
                            const double count = double(frame_times.size());
                            const auto host_cpu=host_cpu_timing?read_host_cpu():std::pair<double,double>{0,0};
                            const bool host_cpu_valid=host_cpu_timing && previous_host_cpu.first>=0 &&
                                host_cpu.first>=previous_host_cpu.first && host_cpu.second>=previous_host_cpu.second;

                            std::string category_window;
                            if (category_timing) {
                                const auto categories=Common::CPUCategoryTiming::Snapshot();
                                std::uint64_t entries=0;
                                category_window=",\"cpu_category_ns\":[";
                                for (size_t i=0;i<Common::CPUCategoryTiming::CategoryCount;++i)
                                    category_window+=(i?",":"")+std::to_string(categories.cpu_ns[i]-previous_categories.cpu_ns[i]);
                                category_window+="],\"cpu_category_entries\":[";
                                for (size_t i=0;i<Common::CPUCategoryTiming::CategoryCount;++i) {
                                    const auto delta=categories.entries[i]-previous_categories.entries[i]; entries+=delta;
                                    category_window+=(i?",":"")+std::to_string(delta);
                                }
                                category_window+="],\"cpu_category_clock_failures\":"+std::to_string(categories.clock_failures-previous_categories.clock_failures)+
                                    ",\"cpu_category_overflows\":"+std::to_string(categories.counter_overflows-previous_categories.counter_overflows)+
                                    ",\"cpu_category_clock_reads\":"+std::to_string(entries*2);
                                previous_categories=categories;
                            }
                            std::string metal_window;
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                            if (emuWindow->native_metal_only && Cara::NativeMetalCost::Enabled()) {
                                namespace Cost = Cara::NativeMetalCost;
                                metal_window = ",\"metal_phase_deltas\":{";
                                bool first = true;
                                for (std::size_t i = 0; i < Cost::spans.size(); ++i) {
                                    const auto calls = Cost::spans[i].calls - previous_metal_cost[i].calls;
                                    const auto ns = Cost::spans[i].ns - previous_metal_cost[i].ns;
                                    if (!calls && !ns)
                                        continue;
                                    metal_window += std::string(first ? "\"" : ",\"") + Cost::names[i] +
                                        "\":{\"calls\":" + std::to_string(calls) +
                                        ",\"ns\":" + std::to_string(ns) + "}";
                                    first = false;
                                }
                                metal_window += '}';
                                previous_metal_cost = Cost::spans;
                            }
#endif
                            timing_windows.push_back("{\"end_frame\":" + std::to_string(timed_frame) +
                                ",\"frames\":" + std::to_string(frame_times.size()) +
                                ",\"factor_3d_percent\":" + std::to_string(unsigned(Settings::values.factor_3d.load())) +
                                ",\"presentation_mode\":\"mono_left_top\"" +
                                ",\"guest_cpu_percent\":" + std::to_string(policy_clock()) +
                                ",\"mean_ms\":" + std::to_string(total_ms / count) +
                                ",\"host_cpu_timing\":" + std::string(host_cpu_valid?"true":"false") +
                                ",\"emulation_thread_cpu_ms_per_frame\":" + std::to_string(host_cpu_valid?(host_cpu.first-previous_host_cpu.first)*1000/count:0) +
                                ",\"process_cpu_ms_per_frame\":" + std::to_string(host_cpu_valid?(host_cpu.second-previous_host_cpu.second)*1000/count:0) +
                                ",\"p50_ms\":" + std::to_string(frame_times[frame_times.size() / 2]) +
                                ",\"p95_ms\":" + std::to_string(frame_times[(frame_times.size() - 1) * 95 / 100]) +
                                ",\"p99_ms\":" + std::to_string(frame_times[(99 * frame_times.size() + 99) / 100 - 1]) +
                                ",\"max_ms\":" + std::to_string(frame_times.back()) +
                                ",\"over_budget_frames\":" + std::to_string(late) +
                                ",\"cpu_shader_ms_per_frame\":" + std::to_string((current.shader_seconds - previous_counters.shader_seconds) * 1000 / count) +
                                ",\"guest_cpu_ms_per_frame\":" + std::to_string((current.guest_cpu_seconds - previous_counters.guest_cpu_seconds) * 1000 / count) +
                                ",\"draw_ms_per_frame\":" + std::to_string((current.draw_seconds - previous_counters.draw_seconds) * 1000 / count) +
                                ",\"texture_lookup_checks\":" + std::to_string(current.texture_lookup_checks - previous_counters.texture_lookup_checks) +
                                ",\"texture_lookup_hits\":" + std::to_string(current.texture_lookup_hits - previous_counters.texture_lookup_hits) +
                                ",\"texture_lookup_misses\":" + std::to_string(current.texture_lookup_misses - previous_counters.texture_lookup_misses) +
                                ",\"texture_lookup_stores\":" + std::to_string(current.texture_lookup_stores - previous_counters.texture_lookup_stores) +
                                ",\"texture_lookup_ambiguous_rejects\":" + std::to_string(current.texture_lookup_ambiguous_rejects - previous_counters.texture_lookup_ambiguous_rejects) +
                                ",\"texture_lookup_epoch_rejects\":" + std::to_string(current.texture_lookup_epoch_rejects - previous_counters.texture_lookup_epoch_rejects) +
                                ",\"texture_lookup_verified_hits\":" + std::to_string(current.texture_lookup_verified_hits - previous_counters.texture_lookup_verified_hits) +
                                ",\"texture_lookup_verify_mismatches\":" + std::to_string(current.texture_lookup_verify_mismatches - previous_counters.texture_lookup_verify_mismatches) +
                                ",\"draw_framebuffer_acquire_ms_per_frame\":" + std::to_string((current.draw_framebuffer_acquire_seconds - previous_counters.draw_framebuffer_acquire_seconds) * 1000 / count) +
                                ",\"draw_framebuffer_acquire_calls\":" + std::to_string((current.draw_framebuffer_acquire_calls - previous_counters.draw_framebuffer_acquire_calls)) +
                                ",\"draw_texture_acquire_ms_per_frame\":" + std::to_string((current.draw_texture_acquire_seconds - previous_counters.draw_texture_acquire_seconds) * 1000 / count) +
                                ",\"draw_texture_acquire_calls\":" + std::to_string((current.draw_texture_acquire_calls - previous_counters.draw_texture_acquire_calls)) +
                                ",\"draw_shader_setup_ms_per_frame\":" + std::to_string((current.draw_shader_setup_seconds - previous_counters.draw_shader_setup_seconds) * 1000 / count) +
                                ",\"draw_shader_setup_calls\":" + std::to_string((current.draw_shader_setup_calls - previous_counters.draw_shader_setup_calls)) +
                                ",\"draw_dirty_invalidate_ms_per_frame\":" + std::to_string((current.draw_dirty_invalidate_seconds - previous_counters.draw_dirty_invalidate_seconds) * 1000 / count) +
                                ",\"draw_dirty_invalidate_calls\":" + std::to_string((current.draw_dirty_invalidate_calls - previous_counters.draw_dirty_invalidate_calls)) +
                                ",\"render_reinterpret_check_ms_per_frame\":" + std::to_string((current.render_reinterpret_check_seconds - previous_counters.render_reinterpret_check_seconds) * 1000 / count) +
                                ",\"render_reinterpret_check_calls\":" + std::to_string((current.render_reinterpret_check_calls - previous_counters.render_reinterpret_check_calls)) +
                                ",\"render_reinterpret_invocations\":" + std::to_string((current.render_reinterpret_invocations - previous_counters.render_reinterpret_invocations)) +
                                ",\"render_reinterpret_find_calls\":" + std::to_string((current.render_reinterpret_find_calls - previous_counters.render_reinterpret_find_calls)) +
                                ",\"render_reinterpret_avoided_calls\":" + std::to_string((current.render_reinterpret_avoided_calls - previous_counters.render_reinterpret_avoided_calls)) +
                                ",\"render_reinterpret_repeat_opportunities\":" + std::to_string((current.render_reinterpret_repeat_opportunities - previous_counters.render_reinterpret_repeat_opportunities)) +
                                ",\"contiguous_transfer_loads\":" + std::to_string((current.contiguous_transfer_loads - previous_counters.contiguous_transfer_loads)) +
                                ",\"contiguous_transfer_stores\":" + std::to_string((current.contiguous_transfer_stores - previous_counters.contiguous_transfer_stores)) +
                                ",\"contiguous_transfer_bytes\":" + std::to_string((current.contiguous_transfer_bytes - previous_counters.contiguous_transfer_bytes)) +
                                ",\"vertex_prepare_ms_per_frame\":" + std::to_string((current.vertex_prepare_seconds - previous_counters.vertex_prepare_seconds) * 1000 / count) +
                                ",\"vertex_upload_ms_per_frame\":" + std::to_string((current.vertex_upload_seconds - previous_counters.vertex_upload_seconds) * 1000 / count) +
                                ",\"vertex_orphan_upload_ms_per_frame\":" + std::to_string((current.vertex_orphan_upload_seconds - previous_counters.vertex_orphan_upload_seconds) * 1000 / count) +
                                ",\"vertex_storage_allocate_ms_per_frame\":" + std::to_string((current.vertex_storage_allocate_seconds - previous_counters.vertex_storage_allocate_seconds) * 1000 / count) +
                                ",\"vertex_subimage_upload_ms_per_frame\":" + std::to_string((current.vertex_subimage_upload_seconds - previous_counters.vertex_subimage_upload_seconds) * 1000 / count) +
                                ",\"stream_map_ms_per_frame\":" + std::to_string((current.stream_map_seconds - previous_counters.stream_map_seconds)*1000.0/count) +
                                ",\"stream_unmap_ms_per_frame\":" + std::to_string((current.stream_unmap_seconds - previous_counters.stream_unmap_seconds)*1000.0/count) +
                                ",\"stream_map_calls\":" + std::to_string(current.stream_map_calls - previous_counters.stream_map_calls) +
                                ",\"stream_unmap_calls\":" + std::to_string(current.stream_unmap_calls - previous_counters.stream_unmap_calls) +
                                ",\"stream_mapped_bytes\":" + std::to_string(current.stream_mapped_bytes - previous_counters.stream_mapped_bytes) +
                                ",\"draw_submit_sample_wall_ms\":" + std::to_string((current.draw_submit_cpu_samples.wall_seconds - previous_counters.draw_submit_cpu_samples.wall_seconds)*1000.0) +
                                ",\"draw_submit_sample_cpu_ms\":" + std::to_string((current.draw_submit_cpu_samples.cpu_seconds - previous_counters.draw_submit_cpu_samples.cpu_seconds)*1000.0) +
                                ",\"draw_submit_samples\":" + std::to_string((current.draw_submit_cpu_samples.samples - previous_counters.draw_submit_cpu_samples.samples)) +
                                ",\"draw_submit_sample_clock_failures\":" + std::to_string((current.draw_submit_cpu_samples.clock_failures - previous_counters.draw_submit_cpu_samples.clock_failures)) +
                                ",\"vertex_orphan_sample_wall_ms\":" + std::to_string((current.vertex_orphan_cpu_samples.wall_seconds - previous_counters.vertex_orphan_cpu_samples.wall_seconds)*1000.0) +
                                ",\"vertex_orphan_sample_cpu_ms\":" + std::to_string((current.vertex_orphan_cpu_samples.cpu_seconds - previous_counters.vertex_orphan_cpu_samples.cpu_seconds)*1000.0) +
                                ",\"vertex_orphan_samples\":" + std::to_string((current.vertex_orphan_cpu_samples.samples - previous_counters.vertex_orphan_cpu_samples.samples)) +
                                ",\"vertex_orphan_sample_clock_failures\":" + std::to_string((current.vertex_orphan_cpu_samples.clock_failures - previous_counters.vertex_orphan_cpu_samples.clock_failures)) +
                                ",\"stream_map_sample_wall_ms\":" + std::to_string((current.stream_map_cpu_samples.wall_seconds - previous_counters.stream_map_cpu_samples.wall_seconds)*1000.0) +
                                ",\"stream_map_sample_cpu_ms\":" + std::to_string((current.stream_map_cpu_samples.cpu_seconds - previous_counters.stream_map_cpu_samples.cpu_seconds)*1000.0) +
                                ",\"stream_map_samples\":" + std::to_string((current.stream_map_cpu_samples.samples - previous_counters.stream_map_cpu_samples.samples)) +
                                ",\"stream_map_sample_clock_failures\":" + std::to_string((current.stream_map_cpu_samples.clock_failures - previous_counters.stream_map_cpu_samples.clock_failures)) +
                                ",\"stream_unmap_sample_wall_ms\":" + std::to_string((current.stream_unmap_cpu_samples.wall_seconds - previous_counters.stream_unmap_cpu_samples.wall_seconds)*1000.0) +
                                ",\"stream_unmap_sample_cpu_ms\":" + std::to_string((current.stream_unmap_cpu_samples.cpu_seconds - previous_counters.stream_unmap_cpu_samples.cpu_seconds)*1000.0) +
                                ",\"stream_unmap_samples\":" + std::to_string((current.stream_unmap_cpu_samples.samples - previous_counters.stream_unmap_cpu_samples.samples)) +
                                ",\"stream_unmap_sample_clock_failures\":" + std::to_string((current.stream_unmap_cpu_samples.clock_failures - previous_counters.stream_unmap_cpu_samples.clock_failures)) +
                                ",\"uniform_upload_sample_wall_ms\":" + std::to_string((current.uniform_upload_cpu_samples.wall_seconds - previous_counters.uniform_upload_cpu_samples.wall_seconds)*1000.0) +
                                ",\"uniform_upload_sample_cpu_ms\":" + std::to_string((current.uniform_upload_cpu_samples.cpu_seconds - previous_counters.uniform_upload_cpu_samples.cpu_seconds)*1000.0) +
                                ",\"uniform_upload_samples\":" + std::to_string((current.uniform_upload_cpu_samples.samples - previous_counters.uniform_upload_cpu_samples.samples)) +
                                ",\"uniform_upload_sample_clock_failures\":" + std::to_string((current.uniform_upload_cpu_samples.clock_failures - previous_counters.uniform_upload_cpu_samples.clock_failures)) +
                                ",\"vertex_subimage_sample_wall_ms\":" + std::to_string((current.vertex_subimage_cpu_samples.wall_seconds - previous_counters.vertex_subimage_cpu_samples.wall_seconds)*1000.0) +
                                ",\"vertex_subimage_sample_cpu_ms\":" + std::to_string((current.vertex_subimage_cpu_samples.cpu_seconds - previous_counters.vertex_subimage_cpu_samples.cpu_seconds)*1000.0) +
                                ",\"vertex_subimage_samples\":" + std::to_string((current.vertex_subimage_cpu_samples.samples - previous_counters.vertex_subimage_cpu_samples.samples)) +
                                ",\"vertex_subimage_sample_clock_failures\":" + std::to_string((current.vertex_subimage_cpu_samples.clock_failures - previous_counters.vertex_subimage_cpu_samples.clock_failures)) +
                                ",\"texture_acquire_calls\":" + std::to_string((current.texture_acquisition_samples[0].calls - previous_counters.texture_acquisition_samples[0].calls)) +
                                ",\"texture_acquire_sample_wall_ms\":" + std::to_string((current.texture_acquisition_samples[0].timing.wall_seconds - previous_counters.texture_acquisition_samples[0].timing.wall_seconds)*1000.0) +
                                ",\"texture_acquire_sample_cpu_ms\":" + std::to_string((current.texture_acquisition_samples[0].timing.cpu_seconds - previous_counters.texture_acquisition_samples[0].timing.cpu_seconds)*1000.0) +
                                ",\"texture_acquire_samples\":" + std::to_string((current.texture_acquisition_samples[0].timing.samples - previous_counters.texture_acquisition_samples[0].timing.samples)) +
                                ",\"texture_acquire_sample_clock_failures\":" + std::to_string((current.texture_acquisition_samples[0].timing.clock_failures - previous_counters.texture_acquisition_samples[0].timing.clock_failures)) +
                                ",\"texture_selection_calls\":" + std::to_string((current.texture_acquisition_samples[1].calls - previous_counters.texture_acquisition_samples[1].calls)) +
                                ",\"texture_selection_sample_wall_ms\":" + std::to_string((current.texture_acquisition_samples[1].timing.wall_seconds - previous_counters.texture_acquisition_samples[1].timing.wall_seconds)*1000.0) +
                                ",\"texture_selection_sample_cpu_ms\":" + std::to_string((current.texture_acquisition_samples[1].timing.cpu_seconds - previous_counters.texture_acquisition_samples[1].timing.cpu_seconds)*1000.0) +
                                ",\"texture_selection_samples\":" + std::to_string((current.texture_acquisition_samples[1].timing.samples - previous_counters.texture_acquisition_samples[1].timing.samples)) +
                                ",\"texture_selection_sample_clock_failures\":" + std::to_string((current.texture_acquisition_samples[1].timing.clock_failures - previous_counters.texture_acquisition_samples[1].timing.clock_failures)) +
                                ",\"texture_validation_calls\":" + std::to_string((current.texture_acquisition_samples[2].calls - previous_counters.texture_acquisition_samples[2].calls)) +
                                ",\"texture_validation_sample_wall_ms\":" + std::to_string((current.texture_acquisition_samples[2].timing.wall_seconds - previous_counters.texture_acquisition_samples[2].timing.wall_seconds)*1000.0) +
                                ",\"texture_validation_sample_cpu_ms\":" + std::to_string((current.texture_acquisition_samples[2].timing.cpu_seconds - previous_counters.texture_acquisition_samples[2].timing.cpu_seconds)*1000.0) +
                                ",\"texture_validation_samples\":" + std::to_string((current.texture_acquisition_samples[2].timing.samples - previous_counters.texture_acquisition_samples[2].timing.samples)) +
                                ",\"texture_validation_sample_clock_failures\":" + std::to_string((current.texture_acquisition_samples[2].timing.clock_failures - previous_counters.texture_acquisition_samples[2].timing.clock_failures)) +
                                ",\"texture_reinterpretation_calls\":" + std::to_string((current.texture_acquisition_samples[3].calls - previous_counters.texture_acquisition_samples[3].calls)) +
                                ",\"texture_reinterpretation_sample_wall_ms\":" + std::to_string((current.texture_acquisition_samples[3].timing.wall_seconds - previous_counters.texture_acquisition_samples[3].timing.wall_seconds)*1000.0) +
                                ",\"texture_reinterpretation_sample_cpu_ms\":" + std::to_string((current.texture_acquisition_samples[3].timing.cpu_seconds - previous_counters.texture_acquisition_samples[3].timing.cpu_seconds)*1000.0) +
                                ",\"texture_reinterpretation_samples\":" + std::to_string((current.texture_acquisition_samples[3].timing.samples - previous_counters.texture_acquisition_samples[3].timing.samples)) +
                                ",\"texture_reinterpretation_sample_clock_failures\":" + std::to_string((current.texture_acquisition_samples[3].timing.clock_failures - previous_counters.texture_acquisition_samples[3].timing.clock_failures)) +
                                ",\"texture_allocation_calls\":" + std::to_string((current.texture_acquisition_samples[4].calls - previous_counters.texture_acquisition_samples[4].calls)) +
                                ",\"texture_allocation_sample_wall_ms\":" + std::to_string((current.texture_acquisition_samples[4].timing.wall_seconds - previous_counters.texture_acquisition_samples[4].timing.wall_seconds)*1000.0) +
                                ",\"texture_allocation_sample_cpu_ms\":" + std::to_string((current.texture_acquisition_samples[4].timing.cpu_seconds - previous_counters.texture_acquisition_samples[4].timing.cpu_seconds)*1000.0) +
                                ",\"texture_allocation_samples\":" + std::to_string((current.texture_acquisition_samples[4].timing.samples - previous_counters.texture_acquisition_samples[4].timing.samples)) +
                                ",\"texture_allocation_sample_clock_failures\":" + std::to_string((current.texture_acquisition_samples[4].timing.clock_failures - previous_counters.texture_acquisition_samples[4].timing.clock_failures)) +
                                ",\"texture_load_calls\":" + std::to_string((current.texture_acquisition_samples[5].calls - previous_counters.texture_acquisition_samples[5].calls)) +
                                ",\"texture_load_sample_wall_ms\":" + std::to_string((current.texture_acquisition_samples[5].timing.wall_seconds - previous_counters.texture_acquisition_samples[5].timing.wall_seconds)*1000.0) +
                                ",\"texture_load_sample_cpu_ms\":" + std::to_string((current.texture_acquisition_samples[5].timing.cpu_seconds - previous_counters.texture_acquisition_samples[5].timing.cpu_seconds)*1000.0) +
                                ",\"texture_load_samples\":" + std::to_string((current.texture_acquisition_samples[5].timing.samples - previous_counters.texture_acquisition_samples[5].timing.samples)) +
                                ",\"texture_load_sample_clock_failures\":" + std::to_string((current.texture_acquisition_samples[5].timing.clock_failures - previous_counters.texture_acquisition_samples[5].timing.clock_failures)) +
                                ",\"texture_upload_calls\":" + std::to_string((current.texture_acquisition_samples[6].calls - previous_counters.texture_acquisition_samples[6].calls)) +
                                ",\"texture_upload_sample_wall_ms\":" + std::to_string((current.texture_acquisition_samples[6].timing.wall_seconds - previous_counters.texture_acquisition_samples[6].timing.wall_seconds)*1000.0) +
                                ",\"texture_upload_sample_cpu_ms\":" + std::to_string((current.texture_acquisition_samples[6].timing.cpu_seconds - previous_counters.texture_acquisition_samples[6].timing.cpu_seconds)*1000.0) +
                                ",\"texture_upload_samples\":" + std::to_string((current.texture_acquisition_samples[6].timing.samples - previous_counters.texture_acquisition_samples[6].timing.samples)) +
                                ",\"texture_upload_sample_clock_failures\":" + std::to_string((current.texture_acquisition_samples[6].timing.clock_failures - previous_counters.texture_acquisition_samples[6].timing.clock_failures)) +
                                ",\"texture_mipmap_calls\":" + std::to_string((current.texture_acquisition_samples[7].calls - previous_counters.texture_acquisition_samples[7].calls)) +
                                ",\"texture_mipmap_sample_wall_ms\":" + std::to_string((current.texture_acquisition_samples[7].timing.wall_seconds - previous_counters.texture_acquisition_samples[7].timing.wall_seconds)*1000.0) +
                                ",\"texture_mipmap_sample_cpu_ms\":" + std::to_string((current.texture_acquisition_samples[7].timing.cpu_seconds - previous_counters.texture_acquisition_samples[7].timing.cpu_seconds)*1000.0) +
                                ",\"texture_mipmap_samples\":" + std::to_string((current.texture_acquisition_samples[7].timing.samples - previous_counters.texture_acquisition_samples[7].timing.samples)) +
                                ",\"texture_mipmap_sample_clock_failures\":" + std::to_string((current.texture_acquisition_samples[7].timing.clock_failures - previous_counters.texture_acquisition_samples[7].timing.clock_failures)) +
                                ",\"texture_exact_candidates\":" + std::to_string(current.texture_exact_candidates - previous_counters.texture_exact_candidates) +
                                ",\"texture_exact_wrong_layout\":" + std::to_string(current.texture_exact_wrong_layout - previous_counters.texture_exact_wrong_layout) +
                                ",\"texture_exact_early_rejects\":" + std::to_string(current.texture_exact_early_rejects - previous_counters.texture_exact_early_rejects) +
                                ",\"texture_exact_validity_lookups\":" + std::to_string(current.texture_exact_validity_lookups - previous_counters.texture_exact_validity_lookups) +
                                ",\"surface_download_sample_wall_ms\":" + std::to_string((current.surface_download_cpu_samples.wall_seconds - previous_counters.surface_download_cpu_samples.wall_seconds)*1000.0) +
                                ",\"surface_download_sample_cpu_ms\":" + std::to_string((current.surface_download_cpu_samples.cpu_seconds - previous_counters.surface_download_cpu_samples.cpu_seconds)*1000.0) +
                                ",\"surface_download_samples\":" + std::to_string((current.surface_download_cpu_samples.samples - previous_counters.surface_download_cpu_samples.samples)) +
                                ",\"surface_download_sample_clock_failures\":" + std::to_string((current.surface_download_cpu_samples.clock_failures - previous_counters.surface_download_cpu_samples.clock_failures)) +
                                ",\"surface_read_pixels_sample_wall_ms\":" + std::to_string((current.surface_read_pixels_cpu_samples.wall_seconds - previous_counters.surface_read_pixels_cpu_samples.wall_seconds)*1000.0) +
                                ",\"surface_read_pixels_sample_cpu_ms\":" + std::to_string((current.surface_read_pixels_cpu_samples.cpu_seconds - previous_counters.surface_read_pixels_cpu_samples.cpu_seconds)*1000.0) +
                                ",\"surface_read_pixels_samples\":" + std::to_string((current.surface_read_pixels_cpu_samples.samples - previous_counters.surface_read_pixels_cpu_samples.samples)) +
                                ",\"surface_read_pixels_sample_clock_failures\":" + std::to_string((current.surface_read_pixels_cpu_samples.clock_failures - previous_counters.surface_read_pixels_cpu_samples.clock_failures)) +
                                ",\"surface_read_pixels_ms_per_frame\":" + std::to_string((current.surface_read_pixels_seconds - previous_counters.surface_read_pixels_seconds)*1000.0/count) +
                                ",\"surface_read_pixels_calls\":" + std::to_string(current.surface_read_pixels_calls - previous_counters.surface_read_pixels_calls) +
                                ",\"uniform_upload_ms_per_frame\":" + std::to_string((current.uniform_upload_seconds - previous_counters.uniform_upload_seconds)*1000.0/count) +
                                ",\"surface_remap_ms_per_frame\":" + std::to_string((current.surface_remap_seconds - previous_counters.surface_remap_seconds)*1000.0/count) +
                                ",\"surface_remap_calls\":" + std::to_string(current.surface_remap_calls - previous_counters.surface_remap_calls) +
                                ",\"surface_remap_bytes\":" + std::to_string(current.surface_remap_bytes - previous_counters.surface_remap_bytes) +
                                ",\"surface_pack_ms_per_frame\":" + std::to_string((current.surface_pack_seconds - previous_counters.surface_pack_seconds)*1000.0/count) +
                                ",\"state_apply_ms_per_frame\":" + std::to_string((current.state_apply_seconds - previous_counters.state_apply_seconds)*1000.0/count) +
                                ",\"draw_submit_ms_per_frame\":" + std::to_string((current.draw_submit_seconds - previous_counters.draw_submit_seconds) * 1000 / count) +
                                ",\"surface_download_ms_per_frame\":" + std::to_string((current.surface_download_seconds - previous_counters.surface_download_seconds) * 1000 / count) +
                                ",\"shader_compile_ms_per_frame\":" + std::to_string((current.shader_compile_seconds - previous_counters.shader_compile_seconds) * 1000 / count) +
                                ",\"gpu_wait_ms_per_frame\":" + std::to_string((current.gpu_wait_seconds - previous_counters.gpu_wait_seconds) * 1000 / count) +
                                ",\"surface_download_calls\":" + std::to_string(current.surface_download_calls - previous_counters.surface_download_calls) +
                                ",\"surface_download_bytes\":" + std::to_string(current.surface_download_bytes - previous_counters.surface_download_bytes) +
                                ",\"cpu_surface_invalidations\":" + std::to_string(current.cpu_surface_invalidations - previous_counters.cpu_surface_invalidations) +
                                ",\"shader_compile_calls\":" + std::to_string(current.shader_compile_calls - previous_counters.shader_compile_calls) +
                                ",\"lit_draws\":" + std::to_string(current.lit_draws - previous_counters.lit_draws) +
                                ",\"active_light_sum\":" + std::to_string(current.active_light_sum - previous_counters.active_light_sum) +
                                ",\"vertex_upload_fallbacks\":" + std::to_string(current.vertex_upload_fallbacks - previous_counters.vertex_upload_fallbacks) +
                                ",\"vertex_storage_allocations\":" + std::to_string(current.vertex_storage_allocations - previous_counters.vertex_storage_allocations) +
                                ",\"vertex_pool_peak_bytes\":" + std::to_string(current.vertex_pool_peak_bytes) +
                                ",\"vertex_upload_bytes\":" + std::to_string(current.vertex_upload_bytes - previous_counters.vertex_upload_bytes) +
                                ",\"vertex_index_cache_hits\":" + std::to_string(current.vertex_index_cache_hits - previous_counters.vertex_index_cache_hits) +
                                ",\"vertex_index_cache_misses\":" + std::to_string(current.vertex_index_cache_misses - previous_counters.vertex_index_cache_misses) +
                                ",\"vertex_index_cache_bytes\":" + std::to_string(current.vertex_index_cache_bytes) +
                                ",\"lit_pair_probe_draws\":" + std::to_string(current.lit_pair_probe_draws - previous_counters.lit_pair_probe_draws) +
                                ",\"lit_pair_probe_unavailable_draws\":" + std::to_string(current.lit_pair_probe_unavailable_draws - previous_counters.lit_pair_probe_unavailable_draws) +
                                ",\"lit_pair_probe_vertices\":" + std::to_string(current.lit_pair_probe_vertices - previous_counters.lit_pair_probe_vertices) +
                                ",\"lit_pair_probe_unique_pairs\":" + std::to_string(current.lit_pair_probe_unique_pairs - previous_counters.lit_pair_probe_unique_pairs) +
                                ",\"lit_pair_probe_baseline_vs_runs\":" + std::to_string(current.lit_pair_probe_baseline_vs_runs - previous_counters.lit_pair_probe_baseline_vs_runs) +
                                ",\"lit_pair_probe_lru16_misses\":" + std::to_string(current.lit_pair_probe_lru16_misses - previous_counters.lit_pair_probe_lru16_misses) +
                                ",\"lit_pair_probe_lru32_misses\":" + std::to_string(current.lit_pair_probe_lru32_misses - previous_counters.lit_pair_probe_lru32_misses) +
                                ",\"lit_pair_probe_lru16_vs_runs\":" + std::to_string(current.lit_pair_probe_lru16_vs_runs - previous_counters.lit_pair_probe_lru16_vs_runs) +
                                ",\"lit_pair_probe_lru32_vs_runs\":" + std::to_string(current.lit_pair_probe_lru32_vs_runs - previous_counters.lit_pair_probe_lru32_vs_runs) +
                                ",\"lit_pair_probe_pair_table_bytes\":" + std::to_string(current.lit_pair_probe_pair_table_bytes - previous_counters.lit_pair_probe_pair_table_bytes) +
                                ",\"lit_pair_probe_selected_draws\":" + std::to_string(current.lit_pair_probe_selected_draws - previous_counters.lit_pair_probe_selected_draws) +
                                ",\"lit_pair_probe_selected_baseline_vs_runs\":" + std::to_string(current.lit_pair_probe_selected_baseline_vs_runs - previous_counters.lit_pair_probe_selected_baseline_vs_runs) +
                                ",\"lit_pair_probe_selected_lru32_vs_runs\":" + std::to_string(current.lit_pair_probe_selected_lru32_vs_runs - previous_counters.lit_pair_probe_selected_lru32_vs_runs) +
                                ",\"vertex_upload_reused_bytes\":" + std::to_string(current.vertex_upload_reused_bytes - previous_counters.vertex_upload_reused_bytes) +
                                ",\"vertex_upload_reused_textures\":" + std::to_string(current.vertex_upload_reused_textures - previous_counters.vertex_upload_reused_textures) +
                                ",\"vertex_reuse_check_ms_per_frame\":" + std::to_string((current.vertex_reuse_check_seconds - previous_counters.vertex_reuse_check_seconds)*1000/count) +
                                ",\"vertex_index_upload_bytes\":" + std::to_string(current.vertex_index_upload_bytes - previous_counters.vertex_index_upload_bytes) +
                                ",\"gpu_input_records\":" + std::to_string(current.gpu_input_records - previous_counters.gpu_input_records) +
                                ",\"vertex_input_stage_draws\":" + std::to_string(current.vertex_input_stage_draws - previous_counters.vertex_input_stage_draws) +
                                ",\"vertex_configured_input_registers\":" + std::to_string(current.vertex_configured_input_registers - previous_counters.vertex_configured_input_registers) +
                                ",\"vertex_selected_input_registers\":" + std::to_string(current.vertex_selected_input_registers - previous_counters.vertex_selected_input_registers) +
                                ",\"vertex_pruned_input_draws\":" + std::to_string(current.vertex_pruned_input_draws - previous_counters.vertex_pruned_input_draws) +
                                ",\"gpu_indexed_input_draws\":" + std::to_string(current.gpu_indexed_input_draws - previous_counters.gpu_indexed_input_draws) +
                                ",\"gpu_packed_input_draws\":" + std::to_string(current.gpu_packed_input_draws - previous_counters.gpu_packed_input_draws) +
                                ",\"packed_validation_failures\":" + std::to_string(current.packed_validation_failures) +
                                ",\"packed_verified_draws\":" + std::to_string(current.packed_verified_draws) +
                                ",\"vertex_orphan_upload_bytes\":" + std::to_string(current.vertex_orphan_upload_bytes - previous_counters.vertex_orphan_upload_bytes) +
                                ",\"vertex_gl_image_calls\":" + std::to_string(current.vertex_gl_image_calls - previous_counters.vertex_gl_image_calls) +
                                ",\"vertex_gl_subimage_calls\":" + std::to_string(current.vertex_gl_subimage_calls - previous_counters.vertex_gl_subimage_calls) +
                                ",\"vertex_reuse_expanded\":" + std::to_string(current.vertex_reuse_expanded - previous_counters.vertex_reuse_expanded) +
                                ",\"vertex_reuse_unique\":" + std::to_string(current.vertex_reuse_unique - previous_counters.vertex_reuse_unique) +
                                ",\"vertex_reuse_attribute_bytes\":" + std::to_string(current.vertex_reuse_attribute_bytes - previous_counters.vertex_reuse_attribute_bytes) +
                                ",\"vertex_reuse_unique_attribute_bytes\":" + std::to_string(current.vertex_reuse_unique_attribute_bytes - previous_counters.vertex_reuse_unique_attribute_bytes) +
                                ",\"vertex_reuse_invalid_draws\":" + std::to_string(current.vertex_reuse_invalid_draws - previous_counters.vertex_reuse_invalid_draws) +
                                ",\"vertex_upload_bank_budget_bytes\":" + std::to_string(current.vertex_upload_bank_budget_bytes) +
                                ",\"guest_pc\":[" + std::to_string(current.last_guest_pc[0]) + "," + std::to_string(current.last_guest_pc[1]) + "," + std::to_string(current.last_guest_pc[2]) + "," + std::to_string(current.last_guest_pc[3]) + "]" +
                                ",\"guest_core_ticks\":[" + std::to_string(current.guest_core_ticks[0] - previous_counters.guest_core_ticks[0]) + "," + std::to_string(current.guest_core_ticks[1] - previous_counters.guest_core_ticks[1]) + "," + std::to_string(current.guest_core_ticks[2] - previous_counters.guest_core_ticks[2]) + "," + std::to_string(current.guest_core_ticks[3] - previous_counters.guest_core_ticks[3]) + "]" +
                                ",\"guest_ticks\":" + std::to_string(current.guest_ticks - previous_counters.guest_ticks) +
                                ",\"readback_ms_per_frame\":" + std::to_string((current.readback_seconds - previous_counters.readback_seconds) * 1000 / count) +
                                ",\"present_ms_per_frame\":" + std::to_string((current.present_seconds - previous_counters.present_seconds) * 1000 / count) +
                                ",\"shader_calls\":" + std::to_string(current.shader_calls - previous_counters.shader_calls) +
                                ",\"pica_command_lists\":" + std::to_string(current.pica_command_lists - previous_counters.pica_command_lists) +
                                ",\"pica_draw_requests\":" + std::to_string(current.pica_draw_requests - previous_counters.pica_draw_requests) +
                                ",\"pica_post_irq_submissions\":" + std::to_string(current.pica_post_irq_submissions - previous_counters.pica_post_irq_submissions) +
                                ",\"pica_post_irq_writes\":" + std::to_string(current.pica_post_irq_writes - previous_counters.pica_post_irq_writes) +
                                ",\"pica_post_irq_draw_requests\":" + std::to_string(current.pica_post_irq_draw_requests - previous_counters.pica_post_irq_draw_requests) +
                                ",\"pica_post_irq_jumps\":" + std::to_string(current.pica_post_irq_jumps - previous_counters.pica_post_irq_jumps) +
                                ",\"pica_first_irq_remaining_words\":" + std::to_string(current.pica_first_irq_remaining_words - previous_counters.pica_first_irq_remaining_words) +
                                ",\"experimental_ppf_scheduled\":" + std::to_string(current.experimental_ppf_scheduled - previous_counters.experimental_ppf_scheduled) +
                                ",\"experimental_ppf_delivered\":" + std::to_string(current.experimental_ppf_delivered - previous_counters.experimental_ppf_delivered) +
                                ",\"experimental_ppf_modeled_ns\":" + std::to_string(current.experimental_ppf_modeled_ns - previous_counters.experimental_ppf_modeled_ns) +
                                ",\"experimental_ppf_queued_ticks\":" + std::to_string(current.experimental_ppf_queued_ticks - previous_counters.experimental_ppf_queued_ticks) +
                                ",\"experimental_p3d_scheduled\":" + std::to_string(current.experimental_p3d_scheduled - previous_counters.experimental_p3d_scheduled) +
                                ",\"experimental_p3d_delivered\":" + std::to_string(current.experimental_p3d_delivered - previous_counters.experimental_p3d_delivered) +
                                ",\"experimental_p3d_retired\":" + std::to_string(current.experimental_p3d_retired - previous_counters.experimental_p3d_retired) +
                                ",\"experimental_p3d_modeled_ns\":" + std::to_string(current.experimental_p3d_modeled_ns - previous_counters.experimental_p3d_modeled_ns) +
                                ",\"experimental_p3d_queued_ticks\":" + std::to_string(current.experimental_p3d_queued_ticks - previous_counters.experimental_p3d_queued_ticks) +
                                ",\"top_buffer_swaps\":" + std::to_string(current.top_buffer_swaps - previous_counters.top_buffer_swaps) +
                                ",\"stereo_top_buffer_swaps\":" + std::to_string(current.stereo_top_buffer_swaps - previous_counters.stereo_top_buffer_swaps) +
                                ",\"gpu_vertex_draws\":" + std::to_string(current.gpu_vertex_draws - previous_counters.gpu_vertex_draws) +
                                ",\"gpu_lit_pair_draws\":" + std::to_string(current.gpu_lit_pair_draws - previous_counters.gpu_lit_pair_draws) +
                                ",\"gpu_lit_pair_vertices\":" + std::to_string(current.gpu_lit_pair_vertices - previous_counters.gpu_lit_pair_vertices) +
                                ",\"gpu_lit_pair_ids\":" + std::to_string(current.gpu_lit_pair_ids - previous_counters.gpu_lit_pair_ids) +
                                ",\"gpu_direct_vertex_draws\":" + std::to_string(current.gpu_direct_vertex_draws - previous_counters.gpu_direct_vertex_draws) +
                                ",\"gpu_direct_vertices\":" + std::to_string(current.gpu_direct_vertices - previous_counters.gpu_direct_vertices) +
                                ",\"gpu_direct_unique_inputs\":" + std::to_string(current.gpu_direct_unique_inputs - previous_counters.gpu_direct_unique_inputs) +
                                ",\"gpu_feedback_vertex_draws\":" + std::to_string(current.gpu_feedback_vertex_draws - previous_counters.gpu_feedback_vertex_draws) +
                                ",\"gpu_feedback_source_vertices\":" + std::to_string(current.gpu_feedback_source_vertices - previous_counters.gpu_feedback_source_vertices) +
                                ",\"gpu_vertices\":" + std::to_string(current.gpu_vertices - previous_counters.gpu_vertices) +
                                ",\"cpu_vertex_draws\":" + std::to_string(current.cpu_vertex_draws - previous_counters.cpu_vertex_draws) + category_window + metal_window + "}");
                            previous_counters = current;
                            previous_host_cpu = host_cpu;
                            frame_times.clear();
                            std::ofstream timing_report(user + "frame-timing.json");
                            timing_report << "{\"title_id\":" << system.GetTitleID()
                                          << ",\"rom_filename\":" << std::quoted(std::string(FileUtil::GetFilename(rom)))
                                          << ",\"nfc_reader_available\":" << (NFCTagReaderSession.readingAvailable?"true":"false")
                       << ",\"cpu_backend\":" << std::quoted(CaraSelectedCPUBackend())
                                          << ",\"factor_3d_percent\":" << unsigned(Settings::values.factor_3d.load())
                                          << ",\"presentation_mode\":\"mono_left_top\""
                                          << ",\"used_input_attributes_requested\":" << ((std::getenv("CARA_GPU_USED_INPUTS") && std::string_view(std::getenv("CARA_GPU_USED_INPUTS")) == "1")?"true":"false")
                                          << ",\"experimental_ppf_dependency\":" << (Cara::ExperimentalPPFDependencyEnabled()?"true":"false")
                       << ",\"experimental_p3d_completion\":" << (Cara::ExperimentalP3DCompletionEnabled()?"true":"false")
                       << ",\"gpu_completion_soft_knee\":" << (Cara::gpu_completion_policy.soften_render?"true":"false")
                                          << ",\"engine_revision\":" << std::quoted(Common::g_scm_rev)
                                          << ",\"engine_build_fingerprint\":" << std::quoted(Core::GetSaveStateBuildFingerprint())
                                          << ",\"cpu_category_timing\":" << (category_timing?"true":"false")
                                          << ",\"cpu_category_clock_calibrated\":" << (category_clock_calibrated?"true":"false")
                                          << ",\"cpu_category_clock_ns_per_read\":" << category_clock_ns_per_read
                                          << ",\"cpu_category_names\":[\"others\",\"cpu_execution_including_memory\",\"hle_svc\",\"gpu_command\",\"dsp_hle_tick\"]"
                                          << ",\"worker_interactive_qos_requested\":" << (worker_interactive_qos?"true":"false")
                                          << ",\"worker_qos_set_result\":" << (worker_interactive_qos?std::to_string(worker_qos_set_result):"null")
                                          << ",\"worker_qos_initial_class_self\":" << static_cast<unsigned>(worker_qos_initial)
                                          << ",\"worker_qos_class_self\":" << static_cast<unsigned>(qos_class_self())
                                          << ",\"vertex_reuse_probe\":" << (std::getenv("CARA_VERTEX_REUSE_TRACE")?"true":"false")
                                          << ",\"instrumented\":true,\"uncapped\":" << (pace_frames ? "false" : "true") << ",\"windows\":[";
                            for (size_t i = 0; i < timing_windows.size(); ++i)
                                timing_report << (i ? "," : "") << timing_windows[i];
                            timing_report << "]}\n";
                        }
                    }
                    if (clock_control.Enabled() && emuWindow->frames!=clock_frame) {
                        const auto now=std::chrono::steady_clock::now();
                        const unsigned advanced=emuWindow->frames-clock_frame;
                        const double elapsed=std::chrono::duration<double>(now-clock_frame_time).count();
                        const unsigned old_percent=clock_control.Percent();
                        if (advanced<=4) {
                            for (unsigned frame=0;frame<advanced;++frame)
                                clock_control.ObserveFrame(clock_work_seconds/advanced,elapsed/advanced);
                        } else clock_control.ResetSamples();
                        if (clock_control.Percent()!=old_percent) {
                            system.CoreTiming().UpdateClockSpeed(clock_control.Percent());
                            self->guestClock=clock_control.Percent();
                            LOG_INFO(Frontend,"Adaptive guest CPU: {}%",clock_control.Percent());
                        }
                        clock_frame=emuWindow->frames; clock_frame_time=now; clock_work_seconds=0;
                    }
                    if (emuWindow->frames != paced_frame) {
                        advanced=true;
                        if (!target_frames && !paused && !stop && result==Core::System::ResultStatus::Success) {
                            try {
                                const auto active=std::chrono::steady_clock::now()-paused_duration;
                                const bool resumeDue=recovery.Due(active,canRecover(),false);
                                if (configureRewind() && rewindHistory.Due(active) && !resumeDue) {
                                    try {
                                        rewindHistory.Capture(rewindSave);
                                        rewindFailure.clear();
                                    } catch (const std::exception& error) {
                                        rewindFailure=error.what();
                                        LOG_WARNING(Frontend,"Rewind capture skipped: {}",error.what());
                                    }
                                    reset_pacing(std::chrono::steady_clock::now());
                                    reset_clock_samples();
                                }
                                if (resumeDue) {
#ifdef CARA_IOS_GLES
                                    if (!Cara::Movie::Recording())
#endif
                                    {
                                        recovery.SaveNow([&](const std::string& path) { system.SaveStateToPath(path); });
                                        @autoreleasepool {
                                            CaraPublishResumePreview(resumeDirectory,captureStatePreview());
                                        }
                                        reset_pacing(std::chrono::steady_clock::now());
                                        reset_clock_samples();
                                    }
                                }
                            } catch (const std::exception& error) {
                                reportIssue=@"Recovery checkpoint failed";
                                LOG_WARNING(Frontend,"Periodic recovery failed: {}",error.what());
                                reset_pacing(std::chrono::steady_clock::now());
                                reset_clock_samples();
                            }
                        }
                        const auto now=std::chrono::steady_clock::now();
                        const bool should_pace=Cara::ShouldPaceFrames(target_frames!=0,benchmark_paced,has_speed_override,
                            playSpeed()!=0);
                        const bool pacing_changed=should_pace!=pace_frames; pace_frames=should_pace;
                        if (!has_speed_override && should_pace) paced_speed=std::max(1u,playSpeed());
                        if (!pace_frames || pacing_changed || emuWindow->frames<paced_frame) {
                            // The aggregate frame pacer owns emulated time; display tickets never sleep.
                            frame_pacer.Reset(host_seconds(now));
                        } else {
                            frame_pacer.SetSpeedPercent(paced_speed,host_seconds(now));
                            const double deadline=frame_pacer.Advance(emuWindow->frames-paced_frame,host_seconds(now));
                            if (deadline<=host_seconds(now)) ++late_paced_frames;
                            const auto wake=std::chrono::steady_clock::time_point(std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(deadline)));
#if defined(CARA_IOS) && defined(CARA_IOS_GLES)
                            if (OpenGL::ShaderProgramManager::PredictiveWarmupEnabled() &&
                                !paused && !stop && emuWindow->graphics_context &&
                                EAGLContext.currentContext == emuWindow->graphics_context) {
                                if (auto* gl = dynamic_cast<OpenGL::RasterizerOpenGL*>(VideoCore::Rasterizer()))
                                    gl->WarmNextProgram(wake);
                            }
#endif
                            std::this_thread::sleep_until(wake);
                        }
                        paced_frame=emuWindow->frames;
                    }
                }
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                // A completed GPU command may still carry a failed checked
                // transfer. Consume those receipts before reporting success,
                // including ordinary user-initiated session shutdown.
                if (emuWindow->native_metal_only) {
                    try {
                        if (auto* rasterizer = VideoCore::Rasterizer())
                            rasterizer->FlushDeferredDraws();
                        if (result == Core::System::ResultStatus::Success && target_frames &&
                            std::getenv("CARA_BENCHMARK_CAPTURE") &&
                            !Cara::WriteNativeMetalCapture(user))
                            throw std::runtime_error("The selected Metal benchmark frame was not captured");
                        if (target_frames && result == Core::System::ResultStatus::Success)
                            Cara::ReportNativeMetalCommandTimeline(user);
                    } catch (const std::exception& error) {
                        Cara::AbortNativeMetalRendering();
                        if (emuWindow->graphics_error.empty())
                            emuWindow->graphics_error = error.what();
                        LOG_ERROR(Frontend, "Metal completion failed: {}", error.what());
                        result = Core::System::ResultStatus::ErrorVideoCore;
                    }
                }
#endif
                if (target_frames) {
                    const double wall_elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - benchmark_start).count();
                    const double pause_elapsed = std::chrono::duration<double>(paused_duration).count();
                    const double elapsed = std::max(0.001, wall_elapsed - pause_elapsed);
                    // Querying the audio route and writing JSON can block for milliseconds.
                    // Keep playback and counters active, then report outside the timed interval.
                    if (audio_diagnostics && system.IsPoweredOn()) {
                        const auto audio = system.DSP().GetOutputCounters();
                        AudioCore::WriteIOSAudioDiagnostics(user + "audio-status.json", audio.requested,
                                                            audio.supplied, audio.underruns);
                    }
                    if (capture_refresh_timing) {
                        std::ofstream timing(user + "refresh-timing.csv");
                        timing << "refresh,elapsed_ns\n";
                        for (const auto& [refresh, elapsed_ns] : refresh_timing)
                            timing << refresh << ',' << elapsed_ns << '\n';
                    }
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                    if (trace_shader_refresh) {
                        std::ofstream trace(user + "metal-refresh-cost.csv");
                        trace << "refresh,pica_lists,pica_draws,top_swaps";
                        for (auto phase : shader_phases)
                            trace << ',' << MetalCost::names[phase] << "_calls,"
                                  << MetalCost::names[phase] << "_ns";
                        trace << '\n';
                        for (const auto& entry : shader_refreshes) {
                            trace << entry.refresh << ',' << entry.pica_lists << ','
                                  << entry.pica_draws << ',' << entry.top_swaps;
                            for (const auto& phase : entry.work)
                                trace << ',' << phase.calls << ',' << phase.ns;
                            trace << '\n';
                        }
                    }
#endif
                    std::ofstream report(user + "benchmark-status.json");
                    report << "{\"title_id\":" << system.GetTitleID() << ",\"rom_filename\":" << std::quoted(std::string(FileUtil::GetFilename(rom))) << ",\"frames\":" << emuWindow->frames << ",\"target_frames\":" << target_frames << ",\"result_code\":" << unsigned(result) << ",\"wall_seconds\":" << wall_elapsed << ",\"paused_seconds\":" << pause_elapsed << ",\"elapsed_seconds\":" << elapsed
                           << ",\"refresh_only\":" << (refreshOnly?"true":"false")
                           << ",\"thermal_end\":" << long(NSProcessInfo.processInfo.thermalState)
                           << ",\"fps\":" << emuWindow->frames / elapsed
                           << ",\"paced\":" << (pace_frames ? "true" : "false")
                           << ",\"maximum_speed_percent\":" << paced_speed
                           << ",\"bounded_frame_pacing\":" << (bounded_frame_pacing?"true":"false")
                           << ",\"late_paced_frames\":" << late_paced_frames
                           << ",\"host_presentation_submissions\":" << emuWindow->presentation_submissions
                           << ",\"host_presentation_min_interval_ms\":" << emuWindow->minimum_presentation_interval*1000
                           << ",\"host_presentation_paced\":" << (emuWindow->presentation_paced?"true":"false")
                           << ",\"host_presentation_coalesced\":" << emuWindow->presentation_coalesced
                           << ",\"host_presentation_clock\":\"ios_display_link_60\""
                           << ",\"cpu_backend\":\"" << ((std::getenv("CARA_CPU_BACKEND") && std::strcmp(std::getenv("CARA_CPU_BACKEND"), "dyncom") == 0) ? "dyncom" : "fastinterp") << "\""
                           << ",\"adaptive_guest_cpu\":" << (clock_control.Enabled()?"true":"false")
                           << ",\"guest_cpu_percent\":" << policy_clock()
                           << ",\"internal_resolution_scale\":"
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                           << (emuWindow->native_metal_only ? ([NSUserDefaults.standardUserDefaults boolForKey:@"metalSupersampling"] ? 2 : 1) : s.resolution_factor)
#else
                           << s.resolution_factor
#endif
                           << ",\"new_3ds\":" << (s.is_new_3ds ? "true" : "false")
                           << ",\"factor_3d_percent\":" << unsigned(Settings::values.factor_3d.load())
                           << ",\"presentation_mode\":\"mono_left_top\""
                           << ",\"experimental_ppf_dependency\":" << (Cara::ExperimentalPPFDependencyEnabled()?"true":"false")
                       << ",\"experimental_p3d_completion\":" << (Cara::ExperimentalP3DCompletionEnabled()?"true":"false")
                       << ",\"gpu_completion_soft_knee\":" << (Cara::gpu_completion_policy.soften_render?"true":"false")
#ifdef CARA_IOS_GLES
                           << ",\"gles_lossless_presentations\":" << emuWindow->gles_lossless_presentations
                           << ",\"eagl_multithreaded\":" << (emuWindow->graphics_context.isMultiThreaded ? "true" : "false")
#ifdef CARA_IOS_GLES
                           << ",\"pair_scan\":" << Cara::RepeatInstances::proof[0]
                           << ",\"pair_shadow\":" << Cara::RepeatInstances::proof[8]
                           << ",\"pair_group\":" << Cara::RepeatInstances::proof[9]
                           << ",\"pair_uniform_change\":" << Cara::RepeatInstances::proof[10]
                           << ",\"pair_state_change\":" << Cara::RepeatInstances::proof[11]
                           << ",\"pair_shadow_skip\":" << Cara::RepeatInstances::proof[12]
                           << ",\"pair_draw\":" << Cara::RepeatInstances::proof[1]
                           << ",\"pair_range\":" << Cara::RepeatInstances::proof[2]
                           << ",\"pair_target\":" << Cara::RepeatInstances::proof[3]
                           << ",\"pair_reject_tex\":" << Cara::RepeatInstances::proof[4]
                           << ",\"pair_reject_mip\":" << Cara::RepeatInstances::proof[5]
                           << ",\"pair_submit\":" << Cara::RepeatInstances::proof[6]
                           << ",\"pair_safe\":" << Cara::RepeatInstances::proof[7]
                           << ",\"pair_candidates\":" << Common::FrameTiming::counters.repeat_candidates
                           << ",\"pair_issued\":" << Common::FrameTiming::counters.repeat_issued
                           << ",\"pair_vertices\":" << Cara::RepeatInstances::second_vertices
                           << ",\"index_hits\":" << OpenGL::IndexPayloadReuse::stats.token_hits
                           << ",\"index_bytes_avoided\":" << OpenGL::IndexPayloadReuse::stats.full_index_bytes_avoided
                           << ",\"snapshot_bytes\":" << Common::FrameTiming::counters.packed_vertices_leased_bytes
#endif
                           << ",\"gpu_vertex_draws\":" << Common::FrameTiming::counters.gpu_vertex_draws
                           << ",\"gpu_vertices\":" << Common::FrameTiming::counters.gpu_vertices
                           << ",\"cpu_vertex_draws\":" << Common::FrameTiming::counters.cpu_vertex_draws
                           << ",\"jit\":false,\"software_renderer\":false,\"gpu_backend\":"
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                           << std::quoted(emuWindow->native_metal_only ? "native_metal" : "native_gles3")
                           << ",\"eagl_context_created\":"
                           << (emuWindow->graphics_context ? "true" : "false")
#else
                           << "\"native_gles3\""
#endif
                           << "}\n";
#else
                           << ",\"jit\":false,\"software_renderer\":true}\n";
#endif
                }
#ifdef CARA_IOS_GLES
                // Capture only after measured work ends, before renderer destruction.
                // Raw pixels avoid UIKit/display color conversion in replay comparisons.
                if (target_frames && std::getenv("CARA_BENCHMARK_CAPTURE")
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                    && !emuWindow->native_metal_only
#endif
                ) {
                    WriteGlesCapture(*emuWindow, user);
                }
#endif
                if (std::getenv("CARA_FASTINTERP_PROFILE")) {
                    std::ofstream profile(user+"fastinterp-blocks.json");
                    profile << "{\"frame\":" << emuWindow->frames << ",\"kind\":\"resident_block_census_not_time_samples\",\"cores\":[";
                    bool comma=false;
                    for (u32 id=0;id<system.GetNumCores();++id) {
                        if (auto* cpu=dynamic_cast<Core::FastInterp::ARM_FastInterp*>(&system.GetCore(id))) {
                            if (comma) profile << ','; cpu->WriteBlockProfile(profile); comma=true;
                        }
                    }
                    profile << "]}\n";
                }
#ifdef CARA_INTERNAL_HOST_PC_SAMPLER
                host_pc_sampler.OnFrame(emuWindow->frames);
                host_pc_guard.reset(); // Stop/join/write before core teardown.
#endif
                Cara::GuestGPUTrace::Flush(true);
                if (Cara::GuestGPUTrace::TakeExportError())
                    LOG_ERROR(Frontend, "Guest GPU trace export failed: {}", Cara::GuestGPUTrace::output_path);
                if(relayClient) relayClient->Disconnect();
#ifdef CARA_PRIVATE_IOS_METAL_LCD
                if (result == Core::System::ResultStatus::Success)
                    finish_metal_learning();
#endif
                const auto suspend = pendingSuspendTask.exchange(UIBackgroundTaskInvalid);
                if (suspend != UIBackgroundTaskInvalid) {
                    dispatch_semaphore_signal(suspendGraphicsReady);
                    dispatch_async(dispatch_get_main_queue(), ^{ [self finishSuspendTask:suspend]; });
                }
                if (stop && result==Core::System::ResultStatus::Success) {
                    // A deliberate close inside the crash guard interval must
                    // not strand the source file if automatic saving was disabled.
                    try { recovery.Confirm(); }
                    catch (const std::exception& error) {
                        LOG_WARNING(Frontend,"Could not release resume checkpoint: {}",error.what());
                    }
                }
                if (stop && advanced && canRecover() && result==Core::System::ResultStatus::Success) {
                    try {
                        recovery.SaveNow([&](const std::string& path) { system.SaveStateToPath(path); });
                        CaraPublishResumePreview(resumeDirectory,captureStatePreview());
                    } catch (const std::exception& error) {
                        LOG_WARNING(Frontend,"Could not save Instant Resume checkpoint: {}",error.what());
                        dispatch_async(dispatch_get_main_queue(), ^{
                            if (self->sessionGeneration==session)
                                self->sessionNotice=@"Instant Resume couldn’t save. Check available storage.";
                        });
                    }
                }
                system.Shutdown();
                if (result==Core::System::ResultStatus::Success ||
                    result==Core::System::ResultStatus::ShutdownRequested) {
                    try { recovery.SessionCompleted(); }
                    catch (const std::exception& error) {
                        LOG_WARNING(Frontend,"Could not clear completed resume session: {}",error.what());
                    }
                }
#ifdef CARA_PRIVATE_DLP
                if (!downloadGuest)
#endif
                {
                    [saveSync captureCommittedSave];
                    [stateSync captureCommittedSave];
                }
            }
#ifdef CARA_PGO_GENERATE
            const int pgo_status=__llvm_profile_write_file();
            std::ofstream(user+"cpu-training-status.json") << "{\"write_status\":" << pgo_status << "}\n";
            __llvm_profile_set_filename("/dev/null");
#endif
            AudioCore::SetIOSAudioPaused(true);
            // Raw benchmark capture above must retain the final game pixels.
            if(relayClient) relayClient->Disconnect();
            emuWindow->ClearDisplay();
            emuWindow->DoneCurrent();
            if (!target_frames) {
                NSUserDefaults* defaults=NSUserDefaults.standardUserDefaults;
                [defaults removeObjectForKey:@"reportActiveTitle"];
                if ([reportTitle isEqual:[defaults stringForKey:@"reportInterruptedTitle"]])
                    [defaults removeObjectForKey:@"reportInterruptedTitle"];
            }
            running = false; gameLoaded=false;
            dispatch_async(dispatch_get_main_queue(), ^{
                if (self->running || self->sessionGeneration!=session) return;
                [self finishMovie];
                const bool keepAwake = target_frames && std::getenv("CARA_TEST_KEEP_AWAKE");
                UIApplication.sharedApplication.idleTimerDisabled = keepAwake;
                if (keepAwake) dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 900 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
                    if (!self->running) UIApplication.sharedApplication.idleTimerDisabled = NO;
                });
                // Homebrew utilities and system apps can close through the emulated OS.
                const bool failed=result!=Core::System::ResultStatus::Success &&
                                  result!=Core::System::ResultStatus::ShutdownRequested;
                if (failed && !self->sessionFailure) {
                    if (self->emuWindow && !self->emuWindow->graphics_error.empty())
                        self->sessionFailure = [NSString stringWithFormat:@"Graphics error · %s",
                            self->emuWindow->graphics_error.c_str()];
                    else
                        self->sessionFailure = [NSString stringWithFormat:@"Stopped · Error %u",unsigned(result)];
                }
                [self updateSessionPresentation];
                self->libraryController.canResume=NO;
                if (!target_frames && !self->openingGame) {
                    [self showLibrary];
                    if (failed && !self.presentedViewController) [self shellError:@"Game stopped" message:self->status.text];
                }
            });
        }
    });
}
- (void)dealloc {
    Cara::SetIOSDeviceSensorContext(false,UIInterfaceOrientationUnknown);
    if(relayClient) relayClient->Disconnect();
    stop = true;
    if (worker.joinable()) worker.join();
#ifdef CARA_PRIVATE_MOTION
    [motionSurface invalidate];
#endif
    [presentationLink invalidate];
    [cloudFeedbackTimer invalidate];
    [[NSNotificationCenter defaultCenter] removeObserver:self];
}
@end

@interface SceneDelegate : UIResponder <UIWindowSceneDelegate>
@property(strong,nonatomic) UIWindow* window;
@end
@implementation SceneDelegate
- (void)scene:(UIScene*)scene willConnectToSession:(UISceneSession*)session options:(UISceneConnectionOptions*)options {
    if (![scene isKindOfClass:UIWindowScene.class]) return;
    self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene*)scene];
    self.window.rootViewController = [EmulatorController new];
    [self.window makeKeyAndVisible];
    for (UIOpenURLContext* context in options.URLContexts) [(EmulatorController*)self.window.rootViewController openExternalURL:context.URL];
}
- (void)sceneWillResignActive:(UIScene*)scene {
    [(EmulatorController*)self.window.rootViewController sceneWillResignActive];
}
- (void)sceneDidBecomeActive:(UIScene*)scene {
    [(EmulatorController*)self.window.rootViewController sceneDidBecomeActive];
}
- (void)scene:(UIScene*)scene openURLContexts:(NSSet<UIOpenURLContext*>*)contexts {
    for (UIOpenURLContext* context in contexts) [(EmulatorController*)self.window.rootViewController openExternalURL:context.URL];
}
@end
@interface AppDelegate : UIResponder <UIApplicationDelegate>
@end
@implementation AppDelegate
#ifdef CARA_PRIVATE_IOS_METAL_LCD
- (void)applicationDidReceiveMemoryWarning:(UIApplication*)app {
    (void)app;
    Cara::SignalNativeMetalMemoryPressure();
}
#endif
- (BOOL)application:(UIApplication*)app didFinishLaunchingWithOptions:(NSDictionary*)options { return YES; }
- (UISceneConfiguration*)application:(UIApplication*)app configurationForConnectingSceneSession:(UISceneSession*)session options:(UISceneConnectionOptions*)options {
    UISceneConfiguration* config = [[UISceneConfiguration alloc] initWithName:@"Default" sessionRole:session.role];
    BOOL external=[session.role isEqual:UIWindowSceneSessionRoleExternalDisplay];
    if (@available(iOS 16.0,*)) external=external || [session.role isEqual:UIWindowSceneSessionRoleExternalDisplayNonInteractive];
    config.delegateClass = external?CaraDisplayDelegate.class:SceneDelegate.class;
    return config;
}
@end
int main(int argc, char** argv) {
    @autoreleasepool {
        return UIApplicationMain(argc, argv, nil, NSStringFromClass(AppDelegate.class));
    }
}
