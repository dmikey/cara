#include "video_core/renderer_opengl/gl_remap_layout_trace.h"
#include <sstream>
#include <cassert>
struct P {
 unsigned addr=10,end=20,size=10,width=2,height=2,stride=2,res_scale=1,pixel_format=0,type=0;
 bool is_tiled=false;
 int GetInterval() const {return 0;}
};
struct S:P {
 unsigned long remap_trace_id=0;
 struct {unsigned handle=1;} texture;
 bool registered=true;
 struct {unsigned origin=2;int vertex_entry=159;unsigned begin=10,end=20;} last_remap_owner;
 bool CanSubRect(const P&) const {return false;}
 bool IsRegionValid(int) const {return true;}
};
int main(){
 using namespace OpenGL::RemapLayoutTrace;
 setenv("CARA_REMAP_LAYOUT_TRACE","1",1);
 S a,b;a.remap_trace_id=NewID();b.remap_trace_id=NewID();
 assert(a.remap_trace_id==1&&b.remap_trace_id==2);
 Remap(a,b,P{},10,20,121);Remap(a,b,P{},10,20,122);
 Tie(P{},a,b,1,0,10,20,true,121);
 assert(remaps.size()==1&&remap_calls==2&&remap_bytes==20&&ties_seen==1);
 for(unsigned i=0;i<2050;++i){b.addr=100+i;Remap(a,b,P{},10,20,123);}
 assert(remaps.size()==2048&&remap_dropped==3);
 std::ostringstream out;assert(Write(out));assert(out.str().find("\"remap_dropped\":3")!=std::string::npos);
}
