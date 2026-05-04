// IAlgorithm.hpp
// -----------------------------------------------------------------------------
// Abstract base class for every visualizable algorithm. The contract is small
// and intentionally networking-agnostic:
//
//   * The runner calls run(emit, control).
//   * The algorithm produces StepEvents by invoking `emit(...)`.
//   * Between steps it calls `control.wait_if_paused()` and bails out if it
//     returns false (cancellation).
//
// Algorithms NEVER touch sockets, threads, or JSON beyond filling payloads.
// That separation is what makes them easy to unit-test.
// -----------------------------------------------------------------------------
#pragma once

#include <functional>
#include <string>

#include "core/ControlSignal.hpp"
#include "core/StepEvent.hpp"

namespace algoviz {

using EmitFn = std::function<void(StepEvent)>;

class IAlgorithm {
public:
    virtual ~IAlgorithm() = default;

    // Stable identifier: "bubble_sort", "bfs", "bst_insert", ...
    virtual std::string name() const = 0;

    // The category the frontend uses to pick a visualizer module:
    // "sorting" | "graph" | "tree".
    virtual std::string category() const = 0;

    // Run the algorithm to completion (or cancellation). Implementations are
    // expected to:
    //   1. Emit an initial "init" event with enough info for the frontend to
    //      render a starting scene (e.g. the array, the graph, the empty
    //      tree).
    //   2. Emit a granular event per meaningful operation.
    //   3. Emit a final "done" event.
    virtual void run(EmitFn emit, ControlSignal& control) = 0;
};

}  // namespace algoviz
