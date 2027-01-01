// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

namespace Cara::Motion {
// Called under the producer lock with its GL context current. A partial
// allocation can leave holes. The display and Metal completion handlers
// retain independent frame leases and never access the released GL objects.
template<class Pool, class Queue, class Release>
void ReleaseProducerFrames(Pool& pool, Queue& waiting, Release release) {
    waiting.clear();
    for (auto& slot : pool) {
        if (!slot) continue;
        release(*slot);
        slot.reset();
    }
}
} // namespace Cara::Motion
