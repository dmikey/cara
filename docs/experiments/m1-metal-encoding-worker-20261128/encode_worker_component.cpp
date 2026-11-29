#include "video_core/renderer_metal/pica_metal_owned_slot_pool.h"
#include "common/host_render_queue.h"
#include <cassert>
#include <atomic>
#include <vector>
#include <future>
#include <iostream>
#include <limits>
using Pool=Cara::MetalOwnedSlotPool<std::vector<unsigned>,2>;
int main(){
 const auto producer=std::this_thread::get_id();
 { Pool pool(128);Common::HostRenderQueue q(4,256);std::promise<void> start,release;auto gate=release.get_future().share();unsigned read=0;
   auto a=pool.Acquire();*a.value={11,12,13};pool.Account(a,64);auto* first=a.value.get();
   q.Submit([p=std::shared_ptr<const std::vector<unsigned>>(a.value),&start,gate,&read]{assert(std::this_thread::get_id()!=std::thread::id{});start.set_value();gate.wait();read=p->at(0);assert(p->at(1)==12&&p->at(2)==13);},64);a.value.reset();start.get_future().get();
   auto b=pool.Acquire();assert(b.value.get()!=first);*b.value={21,22};pool.Account(b,64);
   auto c=pool.Acquire();assert(c.slot==Pool::Unpooled&&c.value.get()!=first&&c.value!=b.value);*c.value={31};
   assert(q.GetStats().live_jobs==1);release.set_value();q.Drain();assert(read==11);
   std::weak_ptr<std::vector<unsigned>> old_b=b.value;b.value.reset();c.value.reset();
   auto d=pool.Acquire();assert(d.value.get()==first);pool.Account(d,112);assert(pool.RetainedBytes()==112&&old_b.expired());
   q.Stop();assert(q.GetStats().live_jobs==0);
 }
 { Pool pool(128);auto a=pool.Acquire(),b=pool.Acquire();*a.value={41};*b.value={42};pool.Account(a,64);pool.Account(b,64);
   auto keep=a.value;pool.Account(a,112);assert(pool.RetainedBytes()==64&&keep->at(0)==41); // busy B cannot be evicted
   auto c=pool.Acquire();assert(c.value!=keep&&c.value!=b.value);pool.Account(c,std::numeric_limits<std::size_t>::max());assert(pool.RetainedBytes()<=128);assert(keep->at(0)==41);
   bool wrong=false;try{pool.Account({keep,1},5);}catch(const std::logic_error&){wrong=true;}assert(wrong);
 }
 { Common::HostRenderQueue q(8,256);std::vector<unsigned> order;
   q.Submit([&]{assert(std::this_thread::get_id()!=producer);order.push_back(1);});
   q.Submit([&]{order.push_back(2);});
   const auto ticket=q.Call([&]{assert((order==std::vector<unsigned>{1,2}));order.push_back(3);return 73;});q.Drain();assert(ticket==73&&order.size()==3);
   bool encoded=false;unsigned clear=19;const auto checked=q.Call([&]{assert(std::this_thread::get_id()!=producer);encoded=true;return clear;});assert(encoded&&checked==19);
   q.Stop();const auto s=q.GetStats();assert(s.errors==0&&s.cancelled==0&&s.live_jobs==0&&s.live_bytes==0&&s.submissions==s.completions);
 }
 { std::promise<void> started,release,enter;auto gate=release.get_future().share();std::atomic<bool> submitted=false;Common::HostRenderQueue q(8,128);
   q.Submit([&]{started.set_value();gate.wait();},80);started.get_future().get();
   std::thread sender([&]{enter.set_value();q.Submit([]{},80);submitted=true;});enter.get_future().get();
   while(q.GetStats().blocked_submissions==0)std::this_thread::yield();assert(!submitted);assert(q.GetStats().live_bytes==80);
   release.set_value();sender.join();q.Drain();q.Stop();assert(submitted&&q.GetStats().high_water_bytes<=128);
 }
 { std::promise<void> started,release,caller_started;auto gate=release.get_future().share();std::atomic<unsigned> cleanup=0;std::atomic<bool> cancelled_call=false;std::weak_ptr<std::vector<unsigned>> weak;
   Common::HostRenderQueue q(8,256,{},[&]{assert(std::this_thread::get_id()!=producer);++cleanup;});
   q.Submit([&]{started.set_value();gate.wait();throw std::runtime_error("owned encoding fault");});started.get_future().get();
   {auto payload=std::make_shared<std::vector<unsigned>>(32,99);weak=payload;q.Submit([payload]{assert(false&&"cancelled draw must not run");},128);}
   std::thread caller([&]{caller_started.set_value();try{q.Call([]{return 1;});}catch(const std::runtime_error&e){cancelled_call=std::string(e.what())=="owned encoding fault";}});caller_started.get_future().get();
   while(q.GetStats().submissions<3)std::this_thread::yield();release.set_value();caller.join();
   bool failed=false;try{q.Stop();}catch(const std::runtime_error&e){failed=std::string(e.what())=="owned encoding fault";}
   assert(failed&&cancelled_call&&cleanup==1&&weak.expired());const auto s=q.GetStats();assert(s.poisoned&&s.errors==1&&s.cancelled==2&&s.live_jobs==0&&s.live_bytes==0);
 }
 std::cout<<"PASS encoder integration: immutable delayed snapshots, pool pin/reuse/idle budget/oversize, FIFO publication barrier, synchronous clear ownership, executing-byte backpressure, first-error propagation, pending cancellation and worker cleanup\n";
}
