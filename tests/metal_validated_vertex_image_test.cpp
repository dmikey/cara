// SPDX-License-Identifier: GPL-2.0-or-later
#define CARA_VERTEX_IMAGE_TEST_ACCESS 1
#include "video_core/renderer_metal/pica_metal_validated_vertex_image.h"
#include <iostream>
#include <random>
#include <type_traits>
namespace Cara {
struct ValidatedVertexImageTestAccess {
    static auto Make(std::vector<u8> bytes, std::vector<ValidatedVertexImage::Range> ranges) {
        return std::shared_ptr<const ValidatedVertexImage>(
            new ValidatedVertexImage(std::move(bytes), std::move(ranges)));
    }
    static bool Reclaim(std::shared_ptr<const ValidatedVertexImage>& p, std::vector<u8>& out) {
        return ValidatedVertexImage::Reclaim(p,out);
    }
};
}
using namespace Cara;
void check(bool x, const char* message) { if(!x) throw std::runtime_error(message); }
int main() { try {
    static_assert(std::is_same_v<decltype(std::declval<const ValidatedVertexImage>().Bytes()),std::span<const std::byte>>);
    unsigned checks=0;std::mt19937 random(0x71821);
    for(unsigned round=0;round<2000;++round) {
        const std::size_t bytes=512+(random()%32)*256;
        std::vector<ValidatedVertexImage::Range> ranges{{0,256}};
        for(std::size_t cursor=256;cursor+64<bytes;) {
            cursor+=random()%64;
            const auto count=std::min<std::size_t>(1+random()%96,bytes-cursor);
            ranges.push_back({cursor,count});cursor+=count+random()%128;
        }
        std::vector<u8> original(bytes);
        for(auto r:ranges)for(std::size_t i=0;i<r.size;++i)original[r.offset+i]=u8(random());
        auto image=ValidatedVertexImageTestAccess::Make(original,ranges);
        auto previous=std::vector<std::byte>(bytes);
        std::memcpy(previous.data(),original.data(),bytes);
        check(image->Matches(image->Bytes()),"Owning span rejected");++checks;
        check(!image->Matches(previous),"Different allocation accepted as owning span");++checks;
        check(!image->Matches(image->Bytes().subspan(1)),"Wrong range accepted");++checks;
        check(image->SameCoverage(ranges) && !image->SameCoverage({}),"Coverage identity failed");++checks;
        check(image->EqualPopulated(previous),"Equal complete image rejected");++checks;
        std::size_t total=0;for(auto r:ranges)total+=r.size;
        check(image->PopulatedBytes()==total,"Compared-byte extent incorrect");++checks;
        // Change a byte inside a randomly chosen LIVE range, including middles.
        const auto target=ranges[random()%ranges.size()];
        previous[target.offset+random()%target.size]^=std::byte{1};
        check(!image->EqualPopulated(previous),"Changed live byte accepted");++checks;
        check(std::memcmp(previous.data(),original.data(),bytes)!=0,"Independent whole-image oracle failed");++checks;
        std::memcpy(previous.data(),original.data(),bytes);
        auto held=image;std::vector<u8> reclaimed;
        check(!ValidatedVertexImageTestAccess::Reclaim(image,reclaimed),"Outstanding lease overwritten");++checks;
        check(image->EqualPopulated(previous) && held->EqualPopulated(previous),"Retained bytes changed");++checks;
        held.reset();auto pointer=image->Bytes().data();
        check(ValidatedVertexImageTestAccess::Reclaim(image,reclaimed),"Sole image not reclaimable");++checks;
        check(!image && reclaimed==original && reinterpret_cast<const void*>(reclaimed.data())==pointer,"Reclaim changed data or allocation");++checks;
    }
    for(auto ranges:std::vector<std::vector<ValidatedVertexImage::Range>>{
        {},{{0,0}},{{513,1}},{{511,2}},{{0,256},{128,64}},{{256,1},{0,1}},{{0,SIZE_MAX}}}) {
        bool rejected=false;try{(void)ValidatedVertexImageTestAccess::Make(std::vector<u8>(512),ranges);}catch(const std::invalid_argument&){rejected=true;}
        check(rejected,"Malformed coverage admitted");++checks;
    }
    bool rejected=false;try{(void)ValidatedVertexImageTestAccess::Make({},{{0,1}});}catch(const std::invalid_argument&){rejected=true;}
    check(rejected,"Empty backing admitted");++checks;
    auto image=ValidatedVertexImageTestAccess::Make(std::vector<u8>(512),{{0,256}});
    std::vector<u8> occupied(1);
    check(!ValidatedVertexImageTestAccess::Reclaim(image,occupied) && image,"Nonempty destination accepted");++checks;
    check(!image->EqualPopulated(std::vector<std::byte>(511)),"Wrong shadow extent accepted");++checks;
    // Explicitly UNTRUSTED synthetic nonzero padding demonstrates why the
    // gameplay diagnostic checks projected decisions against complete bytes.
    auto previous=std::vector<std::byte>(512);previous[400]=std::byte{1};
    check(image->EqualPopulated(previous) && std::memcmp(previous.data(),image->Bytes().data(),512)!=0,"Full oracle failed to expose uncertified padding");++checks;
    std::cout<<"PASS immutable vertex image checks="<<checks<<" cases=2000 malformed=8\n";return 0;
} catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;} }
