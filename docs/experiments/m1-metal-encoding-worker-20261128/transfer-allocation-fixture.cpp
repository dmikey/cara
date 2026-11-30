#include "pica_metal_transfer_allocation_census.h"
#include <cassert>
#include <limits>
int main(){
 using C=Cara::MetalTransferAllocationCensus;
 C c;c.Record(10,64,2399,true);c.Record(10,64,2400,true);c.Record(10,64,2799,false);c.Record(10,64,2800,true);
 assert(c.used==1 && c.rows[0].buckets[0].calls==1 && c.rows[0].buckets[1].calls==2 && c.rows[0].buckets[2].calls==1);
 assert(c.rows[0].buckets[1].bytes==128 && c.rows[0].buckets[1].failed==1);
 c.Record(10,128,2500,true);c.Record(11,64,2500,true);assert(c.used==3);
 for(unsigned i=3;i<C::Capacity;++i)c.Record(100+i,i,2500,true);
 assert(c.used==C::Capacity && !c.overflow && !c.saturated);
 c.Record(999,64,2500,true);assert(c.overflow && c.used==C::Capacity && c.rows[0].buckets[1].calls==2);
 C overflow;overflow.Record(1,std::numeric_limits<std::uint64_t>::max(),2400,true);overflow.Record(1,std::numeric_limits<std::uint64_t>::max(),2400,false);
 assert(overflow.saturated && overflow.rows[0].buckets[1].bytes==std::numeric_limits<std::uint64_t>::max());
 std::uint64_t maximum=std::numeric_limits<std::uint64_t>::max();assert(!C::Add(maximum,1) && maximum==std::numeric_limits<std::uint64_t>::max());
}
