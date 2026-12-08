#include "video_core/renderer_opengl/gl_copy_image_admission.h"
#include <cassert>
#include <iostream>
using namespace OpenGL::CopyImageAdmission;
int main(){
 Image a{true,false,true,true,1,256,256,1,0,0x18000000,262144,0x10000000,262144,0x1003ffff};
 Image b{true,false,true,true,2,256,256,1,0,0x19000000,262144,0x20000000,262144,0x2003ffff};
 Rect full{0,0,256,256};unsigned n=0;
 auto check=[&](Image x,Rect r,Image y,Rect q,Reject expect){assert(Check(x,r,y,q)==expect);++n;};
 check(a,full,b,full,Reject::None);check(a,{16,32,48,64},b,{32,64,64,96},Reject::None);
 {auto x=a;x.registered=false;check(x,full,b,full,Reject::ImageKind);}
 {auto x=a;x.custom=true;check(x,full,b,full,Reject::ImageKind);}
 {auto x=a;x.rgba8=false;check(x,full,b,full,Reject::ImageKind);}
 {auto x=b;x.color=false;check(a,full,x,full,Reject::ImageKind);}
 {auto x=b;x.name=1;check(a,full,x,full,Reject::Storage);}
 {auto x=a;x.name=0;check(x,full,b,full,Reject::Storage);}
 {auto x=a;x.scale=2;check(x,full,b,full,Reject::Storage);}
 {auto x=b;x.max_level=1;check(a,full,x,full,Reject::Storage);}
 check(a,{0,256,256,0},b,full,Reject::RectBounds);
 check(a,{0,0,257,256},b,full,Reject::RectBounds);
 check(a,{0,0,0,256},b,full,Reject::RectBounds);
 check(a,full,b,{0,0,128,256},Reject::Size);
 {auto x=b;x.address=a.address+4;check(a,full,x,full,Reject::GuestAlias);}
 {auto x=a;x.address=UINT64_MAX-10;check(x,full,b,full,Reject::GuestAlias);}
 {auto x=b;x.host=a.host;check(a,full,x,full,Reject::HostAlias);}
 {auto x=a;x.host_available=1;check(x,full,b,full,Reject::HostAlias);}
 {auto x=a;x.last_host++;check(x,full,b,full,Reject::HostAlias);}
 {auto x=a;x.bytes=0;check(x,full,b,full,Reject::GuestAlias);}
 {auto x=b;x.host=0;check(a,full,x,full,Reject::HostAlias);}
 std::cout<<"new copy-admission CPU checks="<<n<<" PASS\n";
}
