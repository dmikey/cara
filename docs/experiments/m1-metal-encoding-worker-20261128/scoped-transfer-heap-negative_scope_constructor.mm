#include "pica_metal_transfer_heap.h"
void invalid(id<MTLDevice> d,std::array<id<MTLHeap>,2> h){Cara::NativeTransferHeapScope scope(d,h);}
