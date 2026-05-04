// BubbleSort.hpp / .cpp split is unnecessary for such a small algorithm; the
// implementation is inline-defined in this header for simplicity, but we keep
// the source file to anchor static registration at link time.
#pragma once

#include <vector>

#include "core/AlgorithmRegistry.hpp"
#include "core/IAlgorithm.hpp"

namespace algoviz::algorithms {

class BubbleSort : public IAlgorithm {
public:
    explicit BubbleSort(std::vector<int> data) : data_(std::move(data)) {}

    std::string name() const override { return "bubble_sort"; }
    std::string category() const override { return "sorting"; }

    void run(EmitFn emit, ControlSignal& control) override;

private:
    std::vector<int> data_;
    std::uint64_t seq_{0};

    void send(EmitFn& emit, const std::string& type, nlohmann::json payload);
};

}  // namespace algoviz::algorithms
