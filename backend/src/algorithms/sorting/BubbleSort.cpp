#include "algorithms/sorting/BubbleSort.hpp"

#include <random>

namespace algoviz::algorithms {

void BubbleSort::send(EmitFn& emit, const std::string& type,
                      nlohmann::json payload) {
    StepEvent ev;
    ev.type = type;
    ev.payload = std::move(payload);
    ev.seq = ++seq_;
    ev.ts_ms = StepEvent::now_ms();
    emit(std::move(ev));
}

void BubbleSort::run(EmitFn emit, ControlSignal& control) {
    // 1. Initial scene
    send(emit, "init",
         {{"array", data_}, {"algorithm", name()}, {"category", category()}});

    const std::size_t n = data_.size();
    for (std::size_t i = 0; i < n; ++i) {
        bool swapped = false;
        for (std::size_t j = 0; j + 1 < n - i; ++j) {
            if (!control.wait_if_paused()) return;

            send(emit, "compare",
                 {{"i", j}, {"j", j + 1}, {"a", data_[j]}, {"b", data_[j + 1]}});

            if (data_[j] > data_[j + 1]) {
                if (!control.wait_if_paused()) return;
                std::swap(data_[j], data_[j + 1]);
                swapped = true;
                send(emit, "swap",
                     {{"i", j},
                      {"j", j + 1},
                      {"a", data_[j]},
                      {"b", data_[j + 1]},
                      {"array", data_}});
            }
        }
        send(emit, "mark_sorted", {{"index", n - i - 1}});
        if (!swapped) break;
    }

    send(emit, "done", {{"array", data_}});
}

// --- registration ----------------------------------------------------------
namespace {
::algoviz::AutoRegister _reg(
    "bubble_sort", [](const nlohmann::json& params) -> std::unique_ptr<IAlgorithm> {
        std::vector<int> data;
        if (params.contains("array")) {
            data = params.at("array").get<std::vector<int>>();
        } else {
            // Default: a small random array.
            std::mt19937 rng(params.value("seed", 42));
            int size = params.value("size", 24);
            std::uniform_int_distribution<int> dist(5, 100);
            for (int i = 0; i < size; ++i) data.push_back(dist(rng));
        }
        return std::make_unique<BubbleSort>(std::move(data));
    });
}  // namespace

}  // namespace algoviz::algorithms
