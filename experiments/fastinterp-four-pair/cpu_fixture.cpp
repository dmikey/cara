// SPDX-License-Identifier: GPL-2.0-or-later
// Original synthetic ARM instructions; real decoder/interpreter, no guest ROM.
#include <array>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <fstream>
#include <memory>
#include <sstream>
#include <vector>
#include "core/arm/fastinterp/fastinterp.h"
#include "core/arm/fastinterp/arm_tick_counts.h"
#include "core/core.h"
#include "test_memory.h"
namespace Core::FastInterp {
struct DecodeRecordSelfTestAccess {
 static void Configure(ARM_FastInterp&c,bool on,bool al=true,bool chain=true){c.ldr_str_four_pairs_=on;c.ldr_str_four_pairs_census_=true;c.ldr_str_four_pairs_fused_=c.ldr_str_four_pairs_fallback_=0;c.al_dispatch_=al;c.chain_budget_=chain;c.ClearInstructionCache();}
 static void Decode(ARM_FastInterp&c,BasicBlock&b,u32 pc){c.DecodeBlockInto(&b,pc);}
 static u64 Execute(ARM_FastInterp&c,BasicBlock&b){c.stepping_=false;c.halted_=false;return c.ExecuteBlock(&b);}
 static void FastPages(ARM_FastInterp&c,u8**p){c.state_.page_pointers=p;}
 static MemoryRef Registers(ARM_FastInterp&c){return TestMemory(c.state_.regs);}
 static std::pair<u64,u64>Counts(ARM_FastInterp&c){return{c.ldr_str_four_pairs_fused_,c.ldr_str_four_pairs_fallback_};}
};}
using namespace Core::FastInterp;
unsigned checks=0,cases=0,selected=0;void Check(bool b,const char*s){++checks;if(!b)throw std::runtime_error(std::string(s)+" case="+std::to_string(cases));}
u32 Word(bool load,unsigned rd,unsigned rn,int off,unsigned cond=14,u32 extra=0){return(cond<<28)|0x05000000u|(load?1u<<20:0)|(off>=0?1u<<23:0)|(rn<<16)|(rd<<12)|u32(std::abs(off))|extra;}
u32 Branch(u32 pc,u32 to){return 0xea000000u|(((to-pc-8)>>2)&0xffffff);}
struct Snapshot{std::array<u32,16>r{};std::array<u32,64>v{};u32 cpsr{},fpscr{},fpexc{},uprw{},uro{};u64 ticks{};bool fault{};std::array<u8,8*4096>data{};bool operator==(const Snapshot&)const=default;};
struct Fixture{
 Memory::MemorySystem memory;Core::Timing timing;std::array<u32,1024>code{};std::array<u8,8*4096>data{};std::shared_ptr<Memory::PageTable>table=std::make_shared<Memory::PageTable>();std::unique_ptr<ARM_FastInterp>cpu;std::vector<u8*>slow;
 Fixture(){table->attributes[1]=Memory::PageType::Memory;table->pointers[1]=TestMemory(code);auto b=TestMemory(data);for(unsigned j=2;j<10;++j){table->attributes[j]=Memory::PageType::Memory;table->pointers[j]=b+(j-2)*4096;}memory.SetCurrentPageTable(table);cpu=std::make_unique<ARM_FastInterp>(Core::System::GetInstance(),memory,0,timing.GetTimer(0));Reset();slow.assign(table->GetPointerArray().begin(),table->GetPointerArray().end());}
 void Reset(u32 src=0x3000,u32 dst=0x5000,unsigned sr=1,unsigned dr=0,u32 flags=0){memory.SetCurrentPageTable(table);cpu->SetPageTable(table);DecodeRecordSelfTestAccess::FastPages(*cpu,table->GetPointerArray().data());for(unsigned i=0;i<data.size();++i)data[i]=u8(i*37+19+(i>>5));code.fill(0xeafffffe);for(unsigned i=0;i<15;++i)cpu->SetReg(i,0x77000000+i*137);cpu->SetReg(sr,src);cpu->SetReg(dr,dst);cpu->SetCPSR(0x10|flags);cpu->SetPC(0x1000);for(unsigned i=0;i<64;++i)cpu->SetVFPReg(i,0x7f800001+i);cpu->SetVFPSystemReg(VFP_FPSCR,0x0303009f);cpu->SetVFPSystemReg(VFP_FPEXC,0x40000000);cpu->SetCP15Register(CP15_THREAD_UPRW,0x12345678);cpu->SetCP15Register(CP15_THREAD_URO,0x89abcdef);timing.GetTimer(0)->Advance(100000);}
 void Code(unsigned sr=1,unsigned dr=0,int so=0,int wo=0,bool finalalias=false,unsigned prefix=0){for(unsigned i=0;i<prefix;++i)code[i]=0xe1a08008;for(unsigned j=0;j<4;++j){unsigned t=finalalias&&j==3?sr:14;code[prefix+2*j]=Word(true,t,sr,so+4*j);code[prefix+2*j+1]=Word(false,t,dr,wo+4*j);}code[prefix+8]=Branch(0x1000+(prefix+8)*4,0x1800);}
 BasicBlock Decode(bool on,bool al=true,bool chain=true){DecodeRecordSelfTestAccess::Configure(*cpu,on,al,chain);BasicBlock b{};b.start_pc=cpu->GetPC();DecodeRecordSelfTestAccess::Decode(*cpu,b,b.start_pc);return b;}
 Snapshot Save(u64 ticks=0,bool fault=false){Snapshot s;s.ticks=ticks;s.fault=fault;s.cpsr=cpu->GetCPSR();s.fpscr=cpu->GetVFPSystemReg(VFP_FPSCR);s.fpexc=cpu->GetVFPSystemReg(VFP_FPEXC);s.uprw=cpu->GetCP15Register(CP15_THREAD_UPRW);s.uro=cpu->GetCP15Register(CP15_THREAD_URO);for(unsigned i=0;i<16;++i)s.r[i]=cpu->GetReg(i);for(unsigned i=0;i<64;++i)s.v[i]=cpu->GetVFPReg(i);s.data=data;return s;}
 Snapshot Execute(BasicBlock&b){try{return Save(DecodeRecordSelfTestAccess::Execute(*cpu,b));}catch(const std::runtime_error&){return Save(0,true);}}
};
void Metadata(const BasicBlock&a,const BasicBlock&b,bool positive){Check(a.start_pc==b.start_pc&&a.end_pc==b.end_pc&&a.inst_count==b.inst_count,"block schema");bool found=false;for(unsigned i=0;i<=a.inst_count;++i){auto x=a.instructions[i],y=b.instructions[i];if(y.GetOpcode()==Opcode::LdrStrFourPairsImm){found=true;++selected;Check(x.GetOpcode()==Opcode::LdrImm,"source class");y.SetOpcode(Opcode::LdrImm);}Check(x.GetOpcode()==y.GetOpcode()&&x.cond==y.cond&&x.rd==y.rd&&x.ticks==y.ticks&&x.inst_size==y.inst_size,"retained metadata");Check(std::memcmp(&x.vfp4,&y.vfp4,12)==0,"operand payload");}Check(found==positive,"admission");}
struct MMIO:Memory::MMIORegion{ARM_FastInterp*cpu{};std::vector<std::array<u32,4>>trace;unsigned failat=0;bool redirect=false,reschedule=false;bool IsValidAddress(VAddr)override{return true;}u32 Read32(VAddr a)override{trace.push_back({0,a,cpu->GetReg(14),cpu->GetReg(15)});if(redirect)cpu->SetReg(0,0x9040);if(reschedule)cpu->PrepareReschedule();if(failat&&trace.size()==failat)throw std::runtime_error("originalreadfault");return a*17+0x1234;}void Write32(VAddr a,u32 v)override{trace.push_back({1,a,v,cpu->GetReg(15)});if(reschedule)cpu->PrepareReschedule();if(failat&&trace.size()==failat)throw std::runtime_error("originalwritefault");}u8 Read8(VAddr a)override{return Read32(a);}u16 Read16(VAddr a)override{return Read32(a);}u64 Read64(VAddr a)override{return Read32(a);}void Write8(VAddr a,u8 v)override{Write32(a,v);}void Write16(VAddr a,u16 v)override{Write32(a,v);}void Write64(VAddr a,u64 v)override{Write32(a,v);}bool ReadBlock(VAddr,void*,std::size_t)override{return false;}bool WriteBlock(VAddr,const void*,std::size_t)override{return false;}};
int main(int argc,char**argv){try{
 Fixture f;
 if(argc>1){std::ostringstream p;f.cpu->WriteBlockProfile(p);for(auto flag:{"CARA_FASTINTERP_LDR_STR_FOUR_PAIRS","CARA_FASTINTERP_LDR_STR_FOUR_PAIRS_CENSUS"}){bool on=std::getenv(flag)&&std::strcmp(std::getenv(flag),"1")==0;std::string field=std::string(flag).ends_with("CENSUS")?"ldr_str_four_pairs_census_enabled":"ldr_str_four_pairs_enabled";Check(p.str().find("\""+field+"\":"+(on?"true":"false"))!=std::string::npos,"ASCIIflag");}std::cout<<"PASS flags OpcodeCount="<<unsigned(Opcode::OpcodeCount)<<" bytes="<<sizeof(DecodedInst)<<"\n";return 0;}
 // Original-data independent scalar byte oracle, including physical overlap.
 for(bool al:{false,true})for(bool alias:{false,true})for(int delta:{-12,-8,-4,0,4,8,12,64,8192})for(unsigned k=0;k<64;++k){u32 src=0x3800+(k*4),dst=src+delta;f.Reset(src,dst);f.Code(1,0,0,0,alias);auto a=f.Decode(false,al),b=f.Decode(true,al);Metadata(a,b,true);auto ref=f.data;u32 last=0;for(unsigned j=0;j<4;++j){last=0;for(unsigned z=0;z<4;++z)last|=u32(ref[src-0x2000+j*4+z])<<(8*z);for(unsigned z=0;z<4;++z)ref[dst-0x2000+j*4+z]=u8(last>>(8*z));}auto expected=f.Execute(a);f.Reset(src,dst);f.Code(1,0,0,0,alias);auto actual=f.Execute(b);Check(actual==expected&&actual.data==ref,"ordered scalar overlap oracle");u64 rawticks=0;for(unsigned q=0;q<9;++q)rawticks+=Core::TicksForInstruction(false,f.code[q]);Check(actual.ticks==rawticks,"independent sum of all8raw costs plusbranch");Check(DecodeRecordSelfTestAccess::Counts(*f.cpu).first==1,"positive actual fused execution");if(alias)Check(actual.r[1]==last,"final source-base alias");++cases;}
 // Signed offsets, flags, samehost backing under DIFFERENT VAs, and extent edges.
 for(int off:{-4095,-4092,-16,-4,0,4,16,4080,4083})for(u32 addr:{0x3000u,0x3ff0u,0x3ff4u,0x3ffeu})for(bool slow:{false,true})for(unsigned flags:{0u,0xf0000000u}){f.Reset(addr,0x5000,1,0,flags);f.Code(1,0,off,0,true);auto a=f.Decode(false),b=f.Decode(true);Metadata(a,b,true);if(slow){f.slow.assign(f.table->GetPointerArray().begin(),f.table->GetPointerArray().end());f.slow[(addr+off)>>12]=nullptr;DecodeRecordSelfTestAccess::FastPages(*f.cpu,f.slow.data());}auto expected=f.Execute(a);f.Reset(addr,0x5000,1,0,flags);f.Code(1,0,off,0,true);if(slow)DecodeRecordSelfTestAccess::FastPages(*f.cpu,f.slow.data());Check(f.Execute(b)==expected,"offset/page/slow/flags");++cases;}
 auto original=TestMemory(f.data)+4*4096;f.table->pointers[6]=TestMemory(f.data)+4096;
 for(int delta:{-12,-4,0,4,12}){f.Reset(0x3800,0x6800+delta);f.Code();auto a=f.Decode(false),b=f.Decode(true);auto e=f.Execute(a);f.Reset(0x3800,0x6800+delta);f.Code();Check(f.Execute(b)==e&&DecodeRecordSelfTestAccess::Counts(*f.cpu).first==1,"same physical backing alias");++cases;}f.table->pointers[6]=original;
 // Destination-only slow/coherent path and unmappedbaseline behavior.
 for(bool unmapped:{false,true}){u32 dst=unmapped?0xa020:0x5000;f.Reset(0x3000,dst);f.Code();auto a=f.Decode(false),b=f.Decode(true);f.slow.assign(f.table->GetPointerArray().begin(),f.table->GetPointerArray().end());f.slow[dst>>12]=nullptr;DecodeRecordSelfTestAccess::FastPages(*f.cpu,f.slow.data());auto e=f.Execute(a);f.Reset(0x3000,dst);f.Code();DecodeRecordSelfTestAccess::FastPages(*f.cpu,f.slow.data());Check(f.Execute(b)==e&&DecodeRecordSelfTestAccess::Counts(*f.cpu).first==0,"destination coherent/unmapped fallback");++cases;}
 // Every constituent rejection: condition, PC, byte/WB/postindex/register-offset,
 // noncontiguous offsets and base/temporary dependencies. No handler effects.
 for(unsigned slot=0;slot<8;++slot)for(unsigned variant=0;variant<7;++variant){f.Reset();f.Code();u32&v=f.code[slot];if(variant==0)v&=0x0fffffff;if(variant==1)v|=1u<<22;if(variant==2)v|=1u<<21;if(variant==3)v&=~(1u<<24);if(variant==4)v|=1u<<25;if(variant==5)v=(v&~0xf000)|0xf000;if(variant==6)v=(v&~0xfff)|0x80;Metadata(f.Decode(false),f.Decode(true),false);++cases;}
 for(unsigned pair=0;pair<4;++pair)for(unsigned rd:{0u,1u,15u}){f.Reset();f.Code();for(unsigned s:{pair*2,pair*2+1})f.code[s]=(f.code[s]&~0xf000)|(rd<<12);Metadata(f.Decode(false),f.Decode(true),pair==3&&rd==1);++cases;}
 for(unsigned prefix:{0u,1u,15u,22u,23u,24u,30u}){f.Reset();f.Code(1,0,0,0,true,prefix);auto a=f.Decode(false),b=f.Decode(true);Metadata(a,b,prefix+8<=MAX_BLOCK_SIZE-1);auto e=f.Execute(a);f.Reset();f.Code(1,0,0,0,true,prefix);Check(f.Execute(b)==e,"block-end truncation");++cases;}
 f.Reset();f.cpu->SetCPSR(0x30);f.code[0]=0x60086808;Metadata(f.Decode(false),f.Decode(true),false);++cases;
 // Budget fallback must happen before ANY effect; baseline block policy stays.
 for(unsigned budget=0;budget<40;++budget){f.Reset();f.Code();auto a=f.Decode(false),b=f.Decode(true);f.timing.GetTimer(0)->Advance(budget);auto e=f.Execute(a);f.Reset();f.Code();f.timing.GetTimer(0)->Advance(budget);Check(f.Execute(b)==e,"budget differential");if(budget==0)Check(DecodeRecordSelfTestAccess::Counts(*f.cpu).second==1,"zero-budget fallback");++cases;}
 // Real MMIO ordered read/write callbacks, faults and reschedule mutation.
 auto io=std::make_shared<MMIO>();io->cpu=f.cpu.get();f.memory.MapIoRegion(*f.table,0x8000,8192,io);
 for(unsigned fault=0;fault<=8;++fault)for(bool redirect:{false,true})for(bool reschedule:{false,true}){io->failat=fault;io->redirect=redirect;io->reschedule=reschedule;f.Reset(0x8000,0x9000);f.Code();auto a=f.Decode(false),b=f.Decode(true);io->trace.clear();auto e=f.Execute(a);auto trace=io->trace;f.Reset(0x8000,0x9000);f.Code();io->trace.clear();Check(f.Execute(b)==e&&io->trace==trace,"MMIO/fault/reschedule order");Check(DecodeRecordSelfTestAccess::Counts(*f.cpu).first==0&&DecodeRecordSelfTestAccess::Counts(*f.cpu).second==1,"MMIO decline before effects");++cases;}
 f.memory.UnmapRegion(*f.table,0x8000,8192);f.table->special_regions.clear();auto backing=TestMemory(f.data);for(unsigned j=8;j<10;++j){f.table->attributes[j]=Memory::PageType::Memory;f.table->pointers[j]=backing+(j-2)*4096;}
 // Artificial state/current-block/code-page host aliases decline unchanged.
 auto p4=TestMemory(f.data)+2*4096;f.table->pointers[4]=DecodeRecordSelfTestAccess::Registers(*f.cpu);f.Reset(0x4000,0x5000);f.Code();auto sa=f.Decode(false),sb=f.Decode(true);auto se=f.Execute(sa);f.Reset(0x4000,0x5000);f.Code();Check(f.Execute(sb)==se&&DecodeRecordSelfTestAccess::Counts(*f.cpu).first==0,"state hostalias");++cases;f.table->pointers[4]=p4;
 f.Reset(0x3000,0x1f00);f.Code();auto ca=f.Decode(false),cb=f.Decode(true);auto ce=f.Execute(ca);f.Reset(0x3000,0x1f00);f.Code();Check(f.Execute(cb)==ce&&DecodeRecordSelfTestAccess::Counts(*f.cpu).first==0,"current code page decline");++cases;
 // Read aliases of live execution metadata: real memory backing, not a
 // mocked guard. Only first16stableheaderbytes are read; no metadata mutation.
 for(unsigned kind=0;kind<3;++kind){f.Reset(0x4000,0x5000);f.Code();auto a=f.Decode(false),b=f.Decode(true);
  auto bind=[&](BasicBlock&block){
   if(kind==0)f.table->pointers[4]=MemoryRef(std::make_shared<TestArrayMemory>(reinterpret_cast<u8*>(&block),sizeof(block)));
   if(kind==1)f.table->pointers[4]=MemoryRef(std::make_shared<TestArrayMemory>(reinterpret_cast<u8*>(f.table.get()),sizeof(*f.table)));
   if(kind==2){f.slow.assign(f.table->GetPointerArray().begin(),f.table->GetPointerArray().end());f.slow[4]=reinterpret_cast<u8*>(f.slow.data());DecodeRecordSelfTestAccess::FastPages(*f.cpu,f.slow.data());}
  };bind(a);auto e=f.Execute(a);f.Reset(0x4000,0x5000);f.Code();bind(b);Check(f.Execute(b)==e&&DecodeRecordSelfTestAccess::Counts(*f.cpu).first==0,"live block/PTEobject/rawPTE alias decline");f.table->pointers[4]=TestMemory(f.data)+2*4096;++cases;
 }
 // Whole32B decodedspan crosses two ordinarycodepages. A destination in the
 // SECOND codepage must decline even though it misses the first hostpage.
 f.Reset(0x3000,0x2800);f.Code();std::array<u32,9>cross{};std::copy_n(f.code.begin(),9,cross.begin());auto putcross=[&]{for(unsigned j=0;j<9;++j)f.memory.Write32(0x1ff0+j*4,cross[j]);f.cpu->SetPC(0x1ff0);};putcross();auto xa=f.Decode(false),xb=f.Decode(true);Metadata(xa,xb,true);auto xe=f.Execute(xa);f.Reset(0x3000,0x2800);putcross();Check(f.Execute(xb)==xe&&DecodeRecordSelfTestAccess::Counts(*f.cpu).first==0&&DecodeRecordSelfTestAccess::Counts(*f.cpu).second==1,"cross-codepage secondpage alias fallback");++cases;
 // Synthetic NONNULL/nonordinary inconsistentpage guard, explicitly not a GPU
 // coherence proof; original directmacro still defines baseline here.
 f.Reset();f.Code();auto na=f.Decode(false),nb=f.Decode(true);f.table->attributes[3]=Memory::PageType::RasterizerCachedMemory;auto ne=f.Execute(na);f.Reset();f.Code();f.table->attributes[3]=Memory::PageType::RasterizerCachedMemory;Check(f.Execute(nb)==ne&&DecodeRecordSelfTestAccess::Counts(*f.cpu).first==0,"nonnull nonordinary guard");f.table->attributes[3]=Memory::PageType::Memory;++cases;
 // Actual cached-memory coherentread path (no renderer exists in CPUfixture).
 const u32 cached=Memory::VRAM_VADDR;auto physical=f.memory.GetPhysicalPointer(Memory::VRAM_PADDR);for(unsigned j=0;j<16;++j)physical[j]=u8(0x91+j*13);f.table->attributes[cached>>12]=Memory::PageType::RasterizerCachedMemory;f.table->pointers[cached>>12]=nullptr;f.Reset(cached,0x5000);f.Code();auto va=f.Decode(false),vb=f.Decode(true);auto ve=f.Execute(va);f.Reset(cached,0x5000);f.Code();Check(f.Execute(vb)==ve&&DecodeRecordSelfTestAccess::Counts(*f.cpu).first==0,"actual cached read fallback");++cases;
 for(bool on:{false,true}){f.Reset();f.Code();DecodeRecordSelfTestAccess::Configure(*f.cpu,on);auto before=f.data;f.cpu->Step();Check(f.cpu->GetPC()==0x1004&&f.data==before&&DecodeRecordSelfTestAccess::Counts(*f.cpu).first==0,"Step exactly one load/no store");++cases;}
 // Public Run: actual cache, all8 modified words invalidated/reset across warm
 // loops; mixed timer budgets and event sequence/lateness must remain equal.
 for(bool al:{false,true})for(bool chain:{false,true}){std::array<std::vector<Snapshot>,2>traces;std::array<std::vector<std::pair<u64,int>>,2>events;for(unsigned on=0;on<2;++on){Fixture x;x.Reset();x.Code();x.code[8]=Branch(0x1020,0x1000);DecodeRecordSelfTestAccess::Configure(*x.cpu,on,al,chain);auto ev=x.timing.RegisterEvent("fourpair-fixture",[&](u64 d,int late){events[on].emplace_back(d,late);});x.timing.ScheduleEvent(7,ev,0x91,0);for(unsigned slice=0;slice<40;++slice){x.timing.GetTimer(0)->Advance(slice%3==0?1:127);auto start=x.timing.GetTimer(0)->GetDowncount();x.cpu->Run();traces[on].push_back(x.Save(start-x.timing.GetTimer(0)->GetDowncount()));if(slice>=8&&slice<24){unsigned slot=(slice-8)/2;x.code[slot]^=4;x.cpu->InvalidateCacheRange(0x1000+slot*4,4);}if(slice==30)x.cpu->ClearInstructionCache();}x.timing.GetTimer(0)->Advance(1);if(on)Check(DecodeRecordSelfTestAccess::Counts(*x.cpu).first>0,"actual Run positive fused witness");std::ostringstream p;x.cpu->WriteBlockProfile(p);std::ofstream("/private/tmp/cara-ldrstr-fourpair-20261115/profile-"+std::to_string(al)+"-"+std::to_string(chain)+"-"+std::to_string(on)+".json")<<p.str();}Check(!events[0].empty()&&!events[1].empty()&&events[0][0].first==0x91,"positive actual timer event witness");Check(traces[0]==traces[1]&&events[0]==events[1],"Run/timers/selfmod/reset differential");++cases;}
 std::cout<<"PASS "<<cases<<" realCPU cases "<<checks<<" assertions "<<selected<<" selected OpcodeCount="<<unsigned(Opcode::OpcodeCount)<<"\n";return 0;
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
