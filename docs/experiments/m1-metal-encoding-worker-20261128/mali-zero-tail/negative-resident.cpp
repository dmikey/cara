#include "gl_shared_vertex_shadow.h"
int main(){OpenGL::SharedVertexShadow s;u8 bytes[8]{};OpenGL::OwnedZeroTailProof p;s.AssignMaterializedZeroTail(bytes,bytes+8,p,1);}
