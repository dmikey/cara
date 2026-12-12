// SPDX-License-Identifier: GPL-2.0-or-later
// Instrumentation-state unit tests only. No Metal/GPU or guest code executes.
#include "video_core/renderer_metal/pica_metal_frame_cost.hh"
#include <algorithm>
#include <array>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
using namespace Cara::PrivateByteObservation;
static unsigned checks=0;
static void Check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
static auto Get(Metric m){return Totals[m].load(std::memory_order_relaxed);}
static void ResetFixture(){for(auto&x:Totals)x.store(0);OwnerThread.store(0);}
int main(int argc,char**argv){try{
 Check(argc==2,"pass expected observer mode");const bool enabled=std::string(argv[1])=="1";Check(enabled==Enabled(),"observer mode mismatch");ResetFixture();
 Eligible(96);Allocated(96);
 {Validation v(true,false);v.Passed();}
 {Validation v(true,true);}
 {Transaction t;t.Request(5,8);t.CommitAttempt();t.Committed();t.WaitBegin();volatile std::uint64_t work=1;for(unsigned i=1;i<10000;++i)work=work*17u+i;t.WaitEnd();t.CommandCompleted();t.Succeeded();}
 if(!enabled){
  auto stamp=Now();Check(!stamp.valid,"disabled clock unexpectedly read");Check(std::all_of(Totals.begin(),Totals.end(),[](auto&v){return v.load()==0;}),"disabled observer mutated counters");Check(OwnerThread.load()==0,"disabled observer bound a caller");std::ostringstream out;Append(out);Check(out.str().empty(),"disabled observer emitted metrics");std::ostringstream frame;Cara::NativeMetalCost::Append(frame);Check(frame.str().find("private_byte_")==std::string::npos,"disabled private metrics leaked into frame CSV");Check(Get(ClockReads)==0,"disabled clock count nonzero");
 }else{
  Check(Get(EligibleOutputs)==1&&Get(EligibleBytes)==96,"eligibility counts wrong");Check(Get(PrivateAllocations)==1&&Get(PrivateAllocatedBytes)==96,"allocation counts wrong");Check(Get(ValidationCalls)==2&&Get(SharedValidationCalls)==1&&Get(PrivateValidationCalls)==1&&Get(ValidationPassed)==1&&Get(ValidationFailed)==1,"raw validation scopes wrong");Check(Get(ClockFailures)==0&&Get(ClockReads)>0,"actual host clock invalid");Check(Get(ValidationWallNs)>0&&Get(TransactionWallNs)>0,"wall scopes empty");Check(Get(ReadbackRequests)==1&&Get(RequestedBytes)==5&&Get(AlignedBytes)==8,"requested/aligned byte counts wrong");Check(Get(CommitAttempts)==1&&Get(Commits)==1&&Get(Completed)==1&&Get(CommandCheckFailures)==0&&Get(UnclosedCommands)==0,"completion closure wrong");Check(Get(WaitBegins)==1&&Get(WaitEnds)==1&&Get(WaitWallNs)>0,"wait scope wrong");Check(Get(ExportSucceeded)==1&&Get(ExportFailed)==0,"success closure wrong");
  {Transaction t;t.Request(1,4);}Check(Get(ExportCallbacks)==2&&Get(ExportFailed)==1&&Get(Commits)==1,"precommit failure invented a command");
  {Transaction t;t.CommitAttempt();t.Committed();t.WaitBegin();}Check(Get(UnclosedCommands)==1&&Get(ObserverErrors)==1&&Get(WaitBegins)==2&&Get(WaitEnds)==1,"unclosed wait/command not exposed");
  const auto owner=OwnerThread.load();std::thread other([]{Eligible(1);});other.join();Check(owner!=0&&OwnerThread.load()==owner&&Get(CallerMismatches)==1,"foreign caller not exposed");
  Totals[EligibleBytes].store(std::numeric_limits<std::uint64_t>::max()-1);Add(EligibleBytes,2);Check(Get(EligibleBytes)==std::numeric_limits<std::uint64_t>::max()-1&&Get(CounterOverflow)==1,"overflow wrapped silently");
  Elapsed({5,5,true},{4,4,true},TransactionWallNs,TransactionCpuNs);Check(Get(ClockFailures)==1,"backward clock not rejected");
  std::ostringstream out;Append(out);auto text=out.str();Check(std::count(text.begin(),text.end(),'\n')==MetricCount+2,"metric schema incomplete");Check(text.find("private_byte_command_check_failures,")!=std::string::npos,"completion field missing");std::ostringstream frame;Cara::NativeMetalCost::Append(frame);Check(frame.str().find("private_byte_observer_enabled,1,0")!=std::string::npos,"frame CSV did not export process metrics");
 }
 std::cout<<"PASS observer_cpu_mode="<<enabled<<" checks="<<checks<<" synthetic_ledger=1 real_host_clocks="<<enabled<<" no_gpu=1 no_guest=1\n";return 0;
}catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}
