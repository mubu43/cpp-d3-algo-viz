#pragma once

#include <utility>
#include <vector>

#include "core/IAlgorithm.hpp"

namespace algoviz::algorithms {

// Breadth-first search over an undirected graph described by an adjacency
// list. Emits an "init" event with nodes/edges so the frontend can lay out
// the force-directed diagram, then per-step "visit", "discover", and
// "edge_traverse" events.
class BFS : public IAlgorithm {
public:
    using Edge = std::pair<int, int>;

    BFS(int n, std::vector<Edge> edges, int source)
        : n_(n), edges_(std::move(edges)), source_(source) {}

    std::string name() const override { return "bfs"; }
    std::string category() const override { return "graph"; }

    void run(EmitFn emit, ControlSignal& control) override;

private:
    int n_;
    std::vector<Edge> edges_;
    int source_;
    std::uint64_t seq_{0};
    void send(EmitFn& emit, const std::string& type, nlohmann::json payload);
};

}  // namespace algoviz::algorithms
