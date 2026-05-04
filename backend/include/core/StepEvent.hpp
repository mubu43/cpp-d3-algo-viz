// StepEvent.hpp
// -----------------------------------------------------------------------------
// A StepEvent describes one atomic, *visualizable* operation an algorithm
// performs (e.g. "compared indices 3 and 4", "visited node 7", "rotated subtree
// rooted at X"). Algorithms emit StepEvents through a callback; they have no
// knowledge of how / where the events are rendered.
//
// Design notes:
//   * The struct is intentionally schema-light. Each event carries a `type`
//     string and a free-form JSON `payload`. This keeps the C++ side small and
//     pushes schema decisions into the algorithm + visualizer pair (which must
//     agree on payload shape).
//   * We use nlohmann::json so payloads serialize trivially to the wire format
//     consumed by the JS frontend.
//   * Events should be cheap to construct; the algorithm may produce thousands
//     per second. The server layer is responsible for any throttling or
//     batching before broadcast.
// -----------------------------------------------------------------------------
#pragma once

#include <chrono>
#include <cstdint>
#include <string>

#include <nlohmann/json.hpp>

namespace algoviz {

struct StepEvent {
    // A short, stable string identifying the event class. Examples:
    //   sorting:  "compare", "swap", "set", "highlight", "done"
    //   graph:    "visit", "discover", "edge_relax", "frontier_push"
    //   tree:     "compare_node", "insert", "rotate_left", "rotate_right"
    std::string type;

    // Free-form payload. The shape is a contract between an algorithm and its
    // visualizer module on the frontend.
    nlohmann::json payload;

    // Monotonic logical timestamp assigned by the algorithm runner. Helps the
    // frontend re-order events if a transport ever re-orders them, and makes
    // logs easier to debug. Not the wall clock.
    std::uint64_t seq{0};

    // Wall-clock timestamp (ms since epoch) when the event was created. Used
    // mostly for diagnostics / timelines on the frontend.
    std::int64_t ts_ms{0};

    static std::int64_t now_ms() {
        using namespace std::chrono;
        return duration_cast<milliseconds>(
                   system_clock::now().time_since_epoch())
            .count();
    }

    // Serialize to a compact JSON object suitable for sending over WebSocket.
    nlohmann::json to_json() const {
        return nlohmann::json{
            {"type", type},
            {"seq", seq},
            {"ts", ts_ms},
            {"payload", payload},
        };
    }
};

}  // namespace algoviz
