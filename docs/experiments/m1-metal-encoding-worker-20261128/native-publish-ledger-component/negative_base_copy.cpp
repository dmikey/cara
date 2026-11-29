// Expected COMPILE FAILURE: cannot carry a private producer proof into a new lifetime.
#include "video_core/renderer_metal/pica_metal_guest_writer.h"
struct Clone final:Cara::MetalGuestWriter {
    explicit Clone(const Cara::MetalGuestWriter& source):MetalGuestWriter(source){}
    Cara::MetalGuestWriteStatus Status()const override{return Cara::MetalGuestWriteStatus::Complete;}
    bool Covers(PAddr,PAddr)const override{return true;}
    bool ExportGuestBytes(PAddr,PAddr,std::span<u8>)const override{return true;}
};
