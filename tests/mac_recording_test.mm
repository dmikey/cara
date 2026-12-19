// Build with the same frameworks as the Mac recorder. Run with a fresh MP4 path.
#include "../emulator/src/cara/native_mac/recording.mm"
#include <thread>
#include <cmath>

int main(int argc, char** argv) {
    @autoreleasepool {
        if (argc != 2) return 2;
        [NSApplication sharedApplication];
        NSOpenGLPixelFormatAttribute attrs[] = {NSOpenGLPFAOpenGLProfile,
            NSOpenGLProfileVersion3_2Core, NSOpenGLPFADoubleBuffer, 0};
        auto format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attrs];
        auto context = [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil];
        auto window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,400,480)
            styleMask:NSWindowStyleMaskBorderless backing:NSBackingStoreBuffered defer:NO];
        context.view = window.contentView;
        [context makeCurrentContext];
        if (!context || !glGetString(GL_VERSION)) return 3;
        glEnable(GL_SCISSOR_TEST);
        glScissor(0,0,400,240);
        glClearColor(0,0,1,1);
        glClear(GL_COLOR_BUFFER_BIT);
        glScissor(0,240,400,240);
        glClearColor(1,0,0,1);
        glClear(GL_COLOR_BUFFER_BIT);
        glPixelStorei(GL_PACK_ROW_LENGTH,512);
        glPixelStorei(GL_PACK_SKIP_ROWS,3);
        GLuint fbo;
        glGenFramebuffers(1,&fbo);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,fbo);
        NSURL* url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:argv[1]]];
        if ([NSFileManager.defaultManager fileExistsAtPath:url.path]) return 4;
        Cara::Recording::Start(url);
        auto start = std::chrono::steady_clock::now();
        for (int i=0;i<120;++i) {
            short pcm[1024];
            for (int j=0;j<512;++j)
                pcm[j*2]=pcm[j*2+1]=5000*std::sin((i*512+j)*0.085);
            Cara::Recording::Present(400,480);
            Cara::Recording::audio_tap.load()(pcm,sizeof(pcm),32728);
            std::this_thread::sleep_until(start+std::chrono::microseconds(15644*(i+1)));
        }
        Cara::Recording::Stop();
        GLint rows,length,binding;
        glGetIntegerv(GL_PACK_ROW_LENGTH,&length);
        glGetIntegerv(GL_PACK_SKIP_ROWS,&rows);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&binding);
        if (length!=512 || rows!=3 || binding!=fbo || glGetError()!=GL_NO_ERROR ||
            Cara::Recording::Active() || Cara::Recording::audio_tap.load()) return 5;
        return [NSFileManager.defaultManager fileExistsAtPath:url.path] ? 0 : 6;
    }
}
