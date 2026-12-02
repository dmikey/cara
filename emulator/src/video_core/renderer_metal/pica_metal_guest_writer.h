// Licensed under GPLv2 or any later version
#pragma once

#include <memory>
#include <optional>
#include "video_core/renderer_metal/pica_metal_native_dependency_proof.h"
#include <span>
#include "common/common_types.h"

namespace Cara {

// One committed producer and its immutable logical backing generation. The
// implementation owns the backing and completion ticket until the last dirty
// interval releases the lease.
enum class MetalGuestWriteStatus { Pending, Complete, Failed };

struct MetalResidencyStamp {
    u64 revision = 0;
    u64 generation = 0;

    bool operator==(const MetalResidencyStamp&) const = default;
};

// Call-local range proof only; no completion or current-authority claim.
struct MetalPublicationCoverage {
    PAddr begin;
    PAddr end;
};

class PicaMetalSubmissionQueue;
class MetalGuestWriter {
public:
    MetalGuestWriter()=default;
    MetalGuestWriter(const MetalGuestWriter&)=delete;
    MetalGuestWriter& operator=(const MetalGuestWriter&)=delete;
    MetalGuestWriter(MetalGuestWriter&&)=delete;
    MetalGuestWriter& operator=(MetalGuestWriter&&)=delete;
    virtual ~MetalGuestWriter() = default;
    // Nonvirtual and self-bound; generic derived writers cannot mint a seal.
    const NativePublicationProof* NativePublishProof() const noexcept {
        return native_publish_proof.self==this ? &native_publish_proof : nullptr;
    }
    virtual MetalGuestWriteStatus Status() const = 0;
    virtual bool Covers(PAddr begin, PAddr end) const = 0;
    virtual std::optional<MetalPublicationCoverage> PublicationCoverage() const { return {}; }

    // Nonzero only for a native texture initialized from a complete certified
    // logical surface. Transfer writers and generic leases make no such claim.
    virtual MetalResidencyStamp Residency() const { return {}; }

    // Wait for the owning command and any required GPU export. Address the
    // subset of the original producer literally, including partial pixels.
    // Return false on any failure. This buffer is private scratch and the
    // implementation never reads/writes guest RAM or calls back into the cache.
    virtual bool ExportGuestBytes(PAddr begin, PAddr end, std::span<u8> output) const = 0;
private:
    friend class PicaMetalSubmissionQueue;
    mutable NativePublicationProof native_publish_proof;
};

using MetalGuestWriterRef = std::shared_ptr<const MetalGuestWriter>;

} // namespace Cara
