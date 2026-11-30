// CLEARLY SYNTHETIC dependency adapter for the helper state machine ONLY.
// This is NOT the production receipt implementation or its Poll proof.
#pragma once
#import <Metal/Metal.h>
#include <memory>
#include <functional>
namespace Cara {
enum class MetalGuestWriteStatus { Pending, Complete, Failed };
enum class PicaMetalCompletion { Pending, Complete, Failed };
struct SyntheticDependencyState {
    MetalGuestWriteStatus predecessor = MetalGuestWriteStatus::Complete;
    PicaMetalCompletion validation = PicaMetalCompletion::Complete;
    unsigned predecessor_polls = 0, validation_polls = 0;
    std::function<void()> retained_logical; // Explicitly SYNTHETIC receipt -> logical lease cycle.
};
struct MetalProducerPredecessors {
    explicit MetalProducerPredecessors(std::shared_ptr<SyntheticDependencyState> s) : state(s) {}
    MetalGuestWriteStatus Status() const { ++state->predecessor_polls; return state->predecessor; }
    std::shared_ptr<SyntheticDependencyState> state;
};
class PicaMetalValidationReceipt {
public:
    PicaMetalValidationReceipt(id<MTLCommandBuffer> c, std::shared_ptr<SyntheticDependencyState> s)
        : command(c), state(s) {}
    id<MTLCommandBuffer> Command() const { return command; }
    PicaMetalCompletion Poll() const { ++state->validation_polls; return state->validation; }
private:
    id<MTLCommandBuffer> command;
    std::shared_ptr<SyntheticDependencyState> state;
};
}
