// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/renderer_metal/pica_metal_captured_vertex_input.h"
#include <iostream>
#include <random>
using namespace Cara;
void Check(bool value,const char* why) {if(!value)throw std::runtime_error(why);}
int main(){try{
 unsigned checks=0;std::mt19937 random(0x38192);
 const std::array<VertexCaptureRange,3> coverage{{{0,256},{512,256},{1024,512}}};
 SinglePassVertexCache cache;
 for(unsigned round=0;round<1200;++round){
  std::vector<u8> memory(2048);for(auto r:coverage)for(std::size_t i=0;i<r.size;++i)memory[r.offset+i]=u8(random());
  const auto constants=std::span(memory).first(256);
  std::vector<PAddr> calls;
  SinglePassVertexBuilder::Read read=[&](PAddr addr,std::span<u8> out){calls.push_back(addr);std::memcpy(out.data(),memory.data()+addr,out.size());return true;};
  auto ticket=cache.Begin(round+1);
  SinglePassVertexBuilder first(2048,constants,coverage,{},true);
  for(unsigned i=1;i<coverage.size();++i)Check(first.Range(coverage[i].offset,coverage[i],read,{}),"Initial read failed");
  auto image=first.Finish();Check(bool(image),"Initial image missing");++checks;
  Check(!first.Finish(),"Duplicate finalization minted a proof");++checks;
  cache.Store(ticket,*image);Check(cache.ResidentBudgetBytes()<=SinglePassVertexCache::Budget,"Budget overflow");++checks;
  const auto held=*image;const auto original=std::vector<std::byte>(held.Bytes().begin(),held.Bytes().end());
  calls.clear();
  const bool alter=round%3==0;
  if(alter)memory[coverage[1].offset+17]^=1;
  SinglePassVertexBuilder::Compare compare=[&](PAddr addr,std::span<const u8> expected,std::vector<u8>& observed)->std::optional<bool>{
   calls.push_back(addr);observed.assign(memory.begin()+addr,memory.begin()+addr+expected.size());
   const bool same=std::memcmp(observed.data(),expected.data(),observed.size())==0;
   // Later callbacks mutate earlier RAM. Its original observed value must be
   // retained, rather than rereading a previously checked span on a miss.
   if(addr==coverage[2].offset)memory[coverage[1].offset]^=7;
   return same;
  };
  const auto initial=memory;
  SinglePassVertexBuilder next(2048,constants,coverage,image,true);
  for(unsigned i=1;i<coverage.size();++i)Check(next.Range(coverage[i].offset,coverage[i],read,compare),"Current read failed");
  auto current=next.Finish();Check(bool(current),"Current proof missing");++checks;
  Check(std::memcmp(current->Bytes().data(),initial.data(),2048)==0,"Read-time image differs from independent full assembly");++checks;
  Check(calls==std::vector<PAddr>({512,1024}),"Required reads reordered/duplicated/skipped");++checks;
  Check(std::equal(held.Bytes().begin(),held.Bytes().end(),original.begin()),"Retained image mutated");++checks;
  if(!alter)Check(current->Bytes().data()==image->Bytes().data(),"Validated hit did not retain its immutable image");
  else Check(current->Bytes().data()!=image->Bytes().data(),"Changed bytes reused old image");++checks;
  // Unavailable borrowed view must invoke the original reader exactly once.
  memory=initial;calls.clear();SinglePassVertexBuilder fallback(2048,constants,coverage,image,true);
  auto unavailable=[](PAddr,std::span<const u8>,std::vector<u8>&)->std::optional<bool>{return std::nullopt;};
  for(unsigned i=1;i<coverage.size();++i)Check(fallback.Range(coverage[i].offset,coverage[i],read,unavailable),"Fallback reader failed");
  Check(bool(fallback.Finish()) && calls==std::vector<PAddr>({512,1024}),"Fallback did not preserve reads");++checks;
  // Failure after a valid prefix cannot mint or publish a hit.
  SinglePassVertexBuilder failed(2048,constants,coverage,image,true);
  auto fail=[&](PAddr addr,std::span<u8> out){if(addr==1024)return false;std::memcpy(out.data(),memory.data()+addr,out.size());return true;};
  Check(failed.Range(512,coverage[1],fail,{}),"Valid failure prefix rejected");
  Check(!failed.Range(1024,coverage[2],fail,{}) && !failed.Finish(),"Failed current read minted a hit");++checks;
  SinglePassVertexBuilder incomplete(2048,constants,coverage,image,false);
  Check(!incomplete.Finish(),"Missing required reads admitted");++checks;
  SinglePassVertexBuilder wrong_order(2048,constants,coverage,image,false);
  Check(!wrong_order.Range(1024,coverage[2],read,{}) && !wrong_order.Finish(),"Reordered reads admitted");++checks;
  // Stale cache tickets cannot replace a reentrant next-frame slot.
  auto stale=cache.Begin(round+10000);auto fresh=cache.Begin(round+20000);
  const auto before=cache.Candidate(fresh);
  cache.Store(stale,*current);const auto after=cache.Candidate(fresh);
  Check(before && after && before->Bytes().data()==after->Bytes().data(),"Stale reentrant ticket published");++checks;
  cache.Store(fresh,*current);Check(bool(cache.Candidate(fresh)),"Current ticket lost");++checks;
 }
 bool bad=false;try{SinglePassVertexBuilder invalid(2048,std::vector<u8>(256),std::array<VertexCaptureRange,2>{{{0,256},{128,20}}},{},false);}catch(const std::invalid_argument&){bad=true;}
 Check(bad,"Overlapping coverage accepted");++checks;
 const std::vector<u8> constants(256,3);SinglePassVertexBuilder seed(512,constants,std::array<VertexCaptureRange,1>{{{0,256}}},{},false);auto image=seed.Finish();Check(bool(image),"Constant-only image failed");++checks;
 // Eviction and backwards frame reset cannot destroy a retained reader.
 auto retained=*image;
 for(unsigned i=0;i<1200;++i){auto t=cache.Begin(40000);cache.Store(t,*image);Check(cache.ResidentBudgetBytes()<=SinglePassVertexCache::Budget,"Cache budget overflow");++checks;}
 cache.Begin(1);Check(!cache.Candidate(cache.Begin(2)) && retained.Bytes().size()==512,"Reset destroyed retained proof");++checks;
 auto first_ticket=cache.Begin(50000);std::optional<CapturedVertexInput> large_held;
 for(unsigned i=0;i<220;++i){
  SinglePassVertexBuilder large(65536,constants,std::array<VertexCaptureRange,1>{{{0,256}}},{},false);
  auto value=large.Finish();Check(bool(value),"Large image failed");
  const auto t=i?cache.Begin(50000):first_ticket;cache.Store(t,*value);
  if(!i)large_held=value;
  Check(cache.ResidentBudgetBytes()<=SinglePassVertexCache::Budget,"Eviction budget overflow");++checks;
 }
 Check(!cache.Candidate(first_ticket) && large_held && large_held->Bytes().size()==65536,"Eviction invalidated retained reader or failed to evict");++checks;

 // A lying borrowed compare is caught by the independent same-observation oracle.
 std::vector<u8> bytes(2048);std::copy(constants.begin(),constants.end(),bytes.begin());
 SinglePassVertexBuilder init(2048,constants,coverage,{},false);auto read=[&](PAddr a,std::span<u8> o){std::memcpy(o.data(),bytes.data()+a,o.size());return true;};
 for(unsigned i=1;i<coverage.size();++i)Check(init.Range(coverage[i].offset,coverage[i],read,{}),"Seed failed");
 auto original=init.Finish();SinglePassVertexBuilder liar(2048,constants,coverage,original,true);
 bad=false;try{liar.Range(512,coverage[1],read,[](PAddr,std::span<const u8> expected,std::vector<u8>& out)->std::optional<bool>{out.assign(expected.begin(),expected.end());out[17]^=1;return true;});}catch(const std::runtime_error&){bad=true;}
 Check(bad && !liar.Finish(),"Lying compare passed oracle");++checks;
 std::cout<<"PASS single pass vertex checks="<<checks<<" cases=1200\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}
