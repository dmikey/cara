// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone synthetic CPU component only. No engine, GL, ROM or device.
#include "video_core/renderer_opengl/gl_owner_chain_trace.h"
#include <climits>
#include <fstream>
#include <iostream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <sys/wait.h>
#include <unistd.h>
namespace T=OpenGL::OwnerChainTrace;
#define CHECK(x) do { if(!(x)){std::cerr<<__LINE__<<": " #x "\n";return 1;} } while(false)
struct Rect { int left,bottom,right,top; };
struct Owner { unsigned origin=1;int vertex_entry=327;T::U begin=0x18000000,end=0x18000100; };
struct Surface {
    T::U remap_trace_id=7;struct {unsigned handle=19;} texture;
    unsigned addr=0x18000000,end=0x18001000,size=4096,width=256,height=416,stride=256,res_scale=1,pixel_format=0,type=0;
    bool is_tiled=true,registered=true;Owner last_remap_owner;
};
static bool arm(){return T::Configure(true,7,11);}
static void advance(){(void)T::Begin(T::Kind::Unsupported,121,7,11);}
static std::string read(const std::string& p){std::ifstream f(p);return {std::istreambuf_iterator<char>(f),{}};}
static int run(unsigned which,const std::string& path) {
    if(which==0){
        T::capture.rows[0].values[0]=991;T::capture.rows[T::Capacity-1].values[0]=992;
        CHECK(T::Configure(false,7,11));CHECK(!T::Enabled());
        CHECK(!T::Begin(T::Kind::Draw,120,7,11));T::Binding(120,7,11,{},0);
        CHECK(T::capture.rows[0].values[0]==991 && T::capture.rows[T::Capacity-1].values[0]==992);
        CHECK(T::capture.count==0 && !T::ever_armed.load());CHECK(T::Export(path.c_str(),7,11));
        CHECK(read(path).empty());return 0;
    }
    CHECK(arm());
    if(which==1){
        CHECK(!T::Begin(T::Kind::Prepare,119,7,11));
        auto* row=T::Begin(T::Kind::Prepare,120,7,11);CHECK(row);
        auto surface=std::make_shared<Surface>();std::weak_ptr<Surface> weak=surface;
        T::AddSurface(*row,surface);T::AddRect(*row,Rect{-1,-2,5,6});
        CHECK(surface.use_count()==1 && row->count==24);
        CHECK(row->values[0]==1 && row->values[1]==7 && row->values[2]==19);
        CHECK(row->values[19]==1 && row->values[20]==1 && row->values[21]==3 && row->values[22]==10 && row->values[23]==12);
        surface.reset();CHECK(weak.expired());advance();CHECK(T::Seal(7,11,true));
        CHECK(T::Export(path.c_str(),7,11));CHECK(read(path).find("\"complete\":1")!=std::string::npos);
        CHECK(!T::Export(path.c_str(),7,11));CHECK(!arm());return 0;
    }
    if(which==2){
        auto a=std::make_shared<Surface>(),b=std::make_shared<Surface>();b->remap_trace_id=8;b->texture.handle=455;b->width=b->stride=128;b->is_tiled=false;
        auto* row=T::Begin(T::Kind::Prepare,120,7,11);CHECK(row);T::AddSurface(*row,a);T::AddSurface(*row,b);
        CHECK(row->count==38 && row->values[3]==row->values[22]);
        CHECK(row->values[1]!=row->values[20] && row->values[6]!=row->values[25] && row->values[12]!=row->values[31]);
        advance();CHECK(T::Seal(7,11,true) && T::capture.complete);return 0;
    }
    if(which==3){
        for(unsigned i=0;i<T::Capacity;++i)CHECK(T::Begin(T::Kind::Prepare,120,7,11));
        CHECK(!T::Begin(T::Kind::Prepare,120,7,11));CHECK(T::capture.count==T::Capacity && T::capture.overflow);
        advance();CHECK(T::Seal(7,11,true) && !T::capture.complete);return 0;
    }
    if(which==4){
        auto* row=T::Begin(T::Kind::Prepare,120,7,11);CHECK(row);
        for(unsigned i=0;i<T::Columns;++i)T::Add(*row,i);
        T::Add(*row,999);CHECK(row->count==T::Columns && T::capture.malformed);
        advance();CHECK(T::Seal(7,11,true) && !T::capture.complete);return 0;
    }
    if(which==5){
        CHECK(T::Begin(T::Kind::Prepare,120,7,11));const auto before=T::capture.count;
        std::thread foreign([]{(void)T::Begin(T::Kind::Draw,120,7,12);});foreign.join();
        CHECK(T::capture.count==before);advance();CHECK(T::Seal(7,11,true));
        CHECK(T::capture.foreign_at_seal && !T::capture.complete);return 0;
    }
    if(which==6){
        CHECK(T::Begin(T::Kind::Prepare,120,7,11));advance();CHECK(T::Seal(7,11,true));
        CHECK(T::capture.complete);const auto count=T::capture.count;const auto phase=T::capture.phase;
        std::thread late([]{(void)T::Begin(T::Kind::Draw,120,7,12);});late.join();
        CHECK(T::capture.count==count && T::capture.phase==phase && !T::capture.foreign_at_seal);
        CHECK(T::capture.complete && !T::Enabled());return 0;
    }
    if(which==7){
        const std::array<T::U,12> selected{1,0,41,7,8,9,101,102,103,201,202,203};
        T::Binding(120,7,11,selected,7);T::Draw(120,7,11,4,6,0,41,327,1,0,600,1);
        auto& row=T::capture.rows[1];CHECK(row.count==27 && row.values[12]==1 && row.values[13]==7 && row.values[14]==1 && row.values[16]==41);
        T::Draw(120,7,11,4,6,0,99,327,0,0,601,1);auto& missing=T::capture.rows[2];CHECK(missing.values[12]==0);
        for(unsigned i=14;i<26;++i)CHECK(missing.values[i]==T::Unknown);
        advance();CHECK(T::Seal(7,11,true) && !T::capture.complete);return 0;
    }
    if(which==8){
        CHECK(T::Begin(T::Kind::TransferBegin,120,7,11));CHECK(T::Begin(T::Kind::TransferResolved,120,7,11));T::TransferFinished(120,7,11,1,true,0);
        advance();CHECK(T::Seal(7,11,true) && T::capture.complete);return 0;
    }
    if(which==9){
        CHECK(T::Begin(T::Kind::TransferBegin,120,7,11));T::TransferFinished(120,7,11,1,true,0);
        advance();CHECK(T::Seal(7,11,true) && !T::capture.complete);return 0;
    }
    if(which==10){
        CHECK(T::Begin(T::Kind::Prepare,120,7,11));advance();CHECK(T::Seal(7,11,false) && !T::capture.complete);
        CHECK(!T::Export(path.c_str(),7,11));CHECK(read(path).find("\"complete\":0")!=std::string::npos);return 0;
    }
    if(which==11){
        CHECK(T::Begin(T::Kind::Prepare,120,7,11));CHECK(!T::Begin(T::Kind::Prepare,119,7,11));advance();
        CHECK(T::Seal(7,11,true) && T::capture.malformed && !T::capture.complete);return 0;
    }
    if(which==12){
        T::CoverageUnknown(120,7,11,3,0);advance();
        CHECK(T::Seal(7,11,true) && !T::capture.complete && T::capture.unsupported==1);return 0;
    }
    if(which==13){
        CHECK(T::Begin(T::Kind::TransferBegin,120,7,11));CHECK(T::Begin(T::Kind::TransferResolved,120,7,11));
        T::TransferFinished(120,7,11,1,false,3);advance();
        CHECK(T::Seal(7,11,true) && !T::capture.complete && T::capture.unsupported==1);return 0;
    }
    if(which==14){
        std::array<T::U,12> value{1,0,41,7,0,9,101,102,103,201,202,203};
        T::Binding(120,7,11,value,7);CHECK(T::capture.rows[0].values[1]==7 && T::capture.rows[0].values[6]==0);
        value[3]=value[4]=value[5]=T::Unknown;T::Binding(120,7,11,value,0);
        CHECK(T::capture.rows[1].values[1]==0 && T::capture.rows[1].values[6]==T::Unknown);
        advance();CHECK(T::Seal(7,11,true) && !T::capture.complete && T::capture.unsupported==1);return 0;
    }
    if(which==15){
        CHECK(T::Begin(T::Kind::Prepare,120,7,11));
        std::atomic<bool> loaded{false},sealed{false},late_write{false};
        // Controlled critical interleaving on the actual admission atomic:
        // foreign reads recording, owner seals, delayed foreign CAS must fail.
        // Source audit still establishes that Owner uses this same operation.
        std::thread delayed([&]{
            auto expected=T::admission.load(std::memory_order_acquire);
            loaded.store(true,std::memory_order_release);
            while(!sealed.load(std::memory_order_acquire))std::this_thread::yield();
            late_write.store(T::admission.compare_exchange_strong(expected,expected|2u,std::memory_order_acq_rel),std::memory_order_release);
        });
        while(!loaded.load(std::memory_order_acquire))std::this_thread::yield();
        advance();const bool seal_ok=T::Seal(7,11,true);sealed.store(true,std::memory_order_release);delayed.join();
        CHECK(seal_ok && !late_write.load() && !T::capture.foreign_at_seal && T::capture.complete && !T::Enabled());return 0;
    }
    return 1;
}
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    // Fresh synthetic state per case, no rearm/reset backdoor in runtime header.
    for(unsigned i=0;i<16;++i){const auto pid=fork();if(pid<0)return 3;
        if(pid==0){const auto path=std::string(argv[1])+"/case-"+std::to_string(i)+".jsonl";_exit(run(i,path));}
        int status=0;if(waitpid(pid,&status,0)!=pid || !WIFEXITED(status) || WEXITSTATUS(status)!=0)return 4;
    }
    std::cout<<"16 SYNTHETIC CPU component cases passed; no GL/JNI/device/real producer coverage\n";
}
