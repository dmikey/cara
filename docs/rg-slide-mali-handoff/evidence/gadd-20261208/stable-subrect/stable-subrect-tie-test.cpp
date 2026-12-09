#include "video_core/renderer_opengl/gl_stable_subrect_tie.h"
#include <cassert>
struct P {unsigned addr,end,stride,width,height,pixel_format;bool is_tiled;};
int main() {
 const P aligned{402653184,402866176,128,128,416,0,false};
 const P shifted{402653216,402866208,128,128,416,0,false};
 assert(OpenGL::PreferStableSubrectTie(aligned,shifted));
 assert(!OpenGL::PreferStableSubrectTie(shifted,aligned));
 assert(!OpenGL::PreferStableSubrectTie(aligned,aligned));
 for (const bool reversed : {false,true}) {
  P winner=reversed?shifted:aligned;
  const P other=reversed?aligned:shifted;
  if(OpenGL::PreferStableSubrectTie(other,winner)) winner=other;
  assert(winner.addr==aligned.addr&&winner.end==aligned.end);
 }
}
