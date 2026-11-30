// SOURCE ONLY; NOT EXECUTED. Pure synthetic lifecycle tests, no Metal/guest work.
#include "lifecycle_model.h"
#include <cassert>
#include <thread>
using Model = PublishedBackingReview::Lifecycle<3>;
static Model::Certificate Good() { return {true,false,false,false,true,true,true}; }
int main() {
    { Model off(false); assert(!off.Begin(true)); }
    { Model m(true); assert(!m.Begin(false)); auto a=m.Begin(true); assert(a);
      auto writer=a, exporter=a, view=a, cache=a; const auto g=a->Generation();
      assert(m.Register(a,1)); assert(m.Register(a,1)); assert(m.Register(a,2));
      assert(!m.Begin(true)); assert(m.Observe(g,1,Good()));
      a.reset(); writer.reset(); view.reset(); cache.reset();
      assert(!m.Reusable()); // copied exporter remains; producer alone insufficient
      assert(m.Observe(g,2,Good())); assert(!m.Reusable());
      std::thread release([e=std::move(exporter)]() mutable {e.reset();}); release.join();
      assert(m.Reusable()); auto b=m.Begin(true); assert(b->Generation()!=g);
      assert(!m.Observe(g,1,Good())); assert(!m.Reusable()); // stale stamp cannot certify B
      assert(m.Register(b,3)); const auto g2=b->Generation(); b.reset();
      auto pending=Good(); pending.terminal=false; assert(!m.Observe(g2,3,pending));
      assert(!m.Reusable()); assert(m.Observe(g2,3,Good())); assert(m.Reusable()); }
    { Model m(true); auto a=m.Begin(true); auto g=a->Generation(); assert(m.Register(a,1));
      auto c=Good(); c.predecessors_complete=false; assert(!m.Observe(g,1,c));
      a.reset(); assert(!m.Reusable()); c=Good(); c.validation_complete=false;
      assert(!m.Observe(g,1,c)); assert(!m.Reusable()); }
    for (unsigned failure=0; failure<3; ++failure) {
      Model m(true); auto a=m.Begin(true); auto g=a->Generation(); assert(m.Register(a,1));
      auto c=Good(); if(failure==0)c.command_error=true;
      if(failure==1)c.validation_failed=true; if(failure==2)c.predecessor_failed=true;
      assert(!m.Observe(g,1,c)); a.reset(); assert(m.Poisoned() && !m.Reusable());
      assert(!m.Begin(true)); }
    { Model m(true); auto a=m.Begin(true); auto g=a->Generation();
      for(unsigned i=1;i<=3;++i)assert(m.Register(a,i));
      assert(!m.Register(a,4)); a.reset();
      for(unsigned i=1;i<=3;++i)assert(!m.Observe(g,i,Good()));
      assert(m.Poisoned() && !m.Begin(true)); }
    { Model m(true); auto a=m.Begin(true); auto g=a->Generation(); assert(m.Register(a,1));
      m.UnknownAbandon(g); a.reset(); assert(!m.Reusable()); }
    { Model m(true); auto a=m.Begin(true); a.reset(); assert(!m.Reusable()); } // unregistered producer
    { Model m(true); auto a=m.Begin(true); assert(!m.Register(a,0)); assert(m.Poisoned()); }
    // ASan/TSan, physical memory/zero checks, actual Poll/error/queue behavior,
    // registry lifetime and full gameplay remain distinct future gates.
}
