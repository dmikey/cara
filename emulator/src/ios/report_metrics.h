// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <Foundation/Foundation.h>
#include <mach/mach.h>
#include "ios/report_history.h"

namespace Cara::Reports {
inline unsigned MemoryMiB() {
    task_vm_info_data_t info{};
    mach_msg_type_number_t size=TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(),TASK_VM_INFO,reinterpret_cast<task_info_t>(&info),&size)!=KERN_SUCCESS)
        return 0;
    return unsigned(info.phys_footprint>>20);
}
inline NSString* Summary(const History& history) {
    NSMutableString* text=[NSMutableString stringWithFormat:
        @"Memory now %u MiB · Thermal %@\nLast 30 active seconds, oldest first. Times in ms.\n"
        @"sec | refreshes | game FPS | avg | worst @refresh | >33.4 | shader compile/link calls, ms, errors | fence | present | readback",
        MemoryMiB(), (@[@"normal",@"fair",@"serious",@"critical"])[NSProcessInfo.processInfo.thermalState]];
    history.visit([&](const Sample& s) {
        const auto& c=s.work;
        [text appendFormat:@"\n%lld | %u | %@ | %.1f | %.1f @%u | %u | %u %.2f %u | %.2f | %.2f | %.2f",
            (long long)(s.second-history.latest),s.frames,
            s.game_fps>=0?[NSString stringWithFormat:@"%.1f",s.game_fps]:@"–",
            s.elapsed_ms/s.frames,s.worst_ms,s.worst_index,s.late,
            c.builds,c.build_ms,c.failures,c.fence_ms,c.present_ms,c.read_ms];
    });
    return text;
}
}
