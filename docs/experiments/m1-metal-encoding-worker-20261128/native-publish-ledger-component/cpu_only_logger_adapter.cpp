// TEST ONLY: assert-only adapter for the destructor Info witness. Never linked into engine.
#include <cassert>
#include <cstdio>
#include <cstring>
#include "common/logging/log.h"
namespace Log {
void FmtLogMessageImpl(Class cls,Level level,const char*,unsigned int,const char*,const char* format,const fmt::format_args&) {
 assert(cls==Class::Render_OpenGL && level==Level::Info);
 assert(std::strcmp(format,"Metal native Publish ledger batches={} original_status_calls_saved={}")==0);
 std::fputs("SYNTHETIC CPU logger: destructor ledger witness\n",stderr);
}
}
