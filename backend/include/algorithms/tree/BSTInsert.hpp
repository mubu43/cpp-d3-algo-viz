#pragma once

#include <vector>

#include "core/IAlgorithm.hpp"

namespace algoviz::algorithms {

// Inserts a list of values into a binary-search tree one at a time. Emits
// hierarchical-layout-friendly snapshots so the frontend can use d3.tree().
class BSTInsert : public IAlgorithm {
public:
    explicit BSTInsert(std::vector<int> values) : values_(std::move(values)) {}

    std::string name() const override { return "bst_insert"; }
    std::string category() const override { return "tree"; }

    void run(EmitFn emit, ControlSignal& control) override;

private:
    struct Node {
        int value;
        int id;  // stable id used by d3 keying
        int left{-1};
        int right{-1};
    };

    std::vector<int> values_;
    std::vector<Node> nodes_;  // index 0 = root if non-empty
    int next_id_{0};
    std::uint64_t seq_{0};

    void send(EmitFn& emit, const std::string& type, nlohmann::json payload);
    nlohmann::json snapshot(int idx) const;  // recursive tree-as-json
};

}  // namespace algoviz::algorithms
