// Headless smoke test for BubbleSort. Demonstrates that algorithm classes are
// completely independent of the network layer.
//
// Build & run with CMake (see top-level CMakeLists.txt). Or wire into your
// favourite test framework (GoogleTest / Catch2) — kept minimal here so this
// repo has no extra dependencies.

#include <cassert>
#include <iostream>
#include <vector>

#include "algorithms/sorting/BubbleSort.hpp"
#include "core/ControlSignal.hpp"

int main() {
    using namespace algoviz;

    std::vector<int> data{5, 1, 4, 2, 8, 0, 3};
    algorithms::BubbleSort sort(data);
    ControlSignal control;

    int compares = 0, swaps = 0;
    bool saw_done = false;
    std::vector<int> final_array;

    sort.run(
        [&](StepEvent ev) {
            if (ev.type == "compare") ++compares;
            else if (ev.type == "swap") ++swaps;
            else if (ev.type == "done") {
                saw_done = true;
                final_array = ev.payload.at("array").get<std::vector<int>>();
            }
        },
        control);

    assert(saw_done);
    assert(compares > 0);
    for (std::size_t i = 1; i < final_array.size(); ++i) {
        assert(final_array[i - 1] <= final_array[i]);
    }
    std::cout << "ok: compares=" << compares << " swaps=" << swaps << "\n";
    return 0;
}
