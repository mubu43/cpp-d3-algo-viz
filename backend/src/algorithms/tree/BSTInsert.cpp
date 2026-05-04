#include "algorithms/tree/BSTInsert.hpp"

#include <random>

#include "core/AlgorithmRegistry.hpp"

namespace algoviz::algorithms {

void BSTInsert::send(EmitFn& emit, const std::string& type,
                     nlohmann::json payload) {
    StepEvent ev;
    ev.type = type;
    ev.payload = std::move(payload);
    ev.seq = ++seq_;
    ev.ts_ms = StepEvent::now_ms();
    emit(std::move(ev));
}

nlohmann::json BSTInsert::snapshot(int idx) const {
    if (idx < 0) return nullptr;
    nlohmann::json j;
    j["id"] = nodes_[idx].id;
    j["value"] = nodes_[idx].value;
    nlohmann::json children = nlohmann::json::array();
    if (nodes_[idx].left != -1) children.push_back(snapshot(nodes_[idx].left));
    if (nodes_[idx].right != -1) children.push_back(snapshot(nodes_[idx].right));
    if (!children.empty()) j["children"] = children;
    return j;
}

void BSTInsert::run(EmitFn emit, ControlSignal& control) {
    send(emit, "init",
         {{"values", values_}, {"algorithm", name()}, {"category", category()}});

    for (int v : values_) {
        if (!control.wait_if_paused()) return;

        if (nodes_.empty()) {
            nodes_.push_back({v, next_id_++});
            send(emit, "insert",
                 {{"value", v},
                  {"path", nlohmann::json::array()},
                  {"tree", snapshot(0)}});
            continue;
        }

        int cur = 0;
        nlohmann::json path = nlohmann::json::array();
        while (true) {
            if (!control.wait_if_paused()) return;
            path.push_back(nodes_[cur].id);
            send(emit, "compare_node",
                 {{"node_id", nodes_[cur].id},
                  {"node_value", nodes_[cur].value},
                  {"insert_value", v}});

            if (v < nodes_[cur].value) {
                if (nodes_[cur].left == -1) {
                    nodes_.push_back({v, next_id_++});
                    nodes_[cur].left = static_cast<int>(nodes_.size()) - 1;
                    send(emit, "insert",
                         {{"value", v}, {"path", path}, {"tree", snapshot(0)}});
                    break;
                }
                cur = nodes_[cur].left;
            } else {
                if (nodes_[cur].right == -1) {
                    nodes_.push_back({v, next_id_++});
                    nodes_[cur].right = static_cast<int>(nodes_.size()) - 1;
                    send(emit, "insert",
                         {{"value", v}, {"path", path}, {"tree", snapshot(0)}});
                    break;
                }
                cur = nodes_[cur].right;
            }
        }
    }

    send(emit, "done", {{"tree", nodes_.empty() ? nlohmann::json(nullptr) : snapshot(0)}});
}

namespace {
::algoviz::AutoRegister _reg(
    "bst_insert",
    [](const nlohmann::json& params) -> std::unique_ptr<IAlgorithm> {
        std::vector<int> values;
        if (params.contains("values")) {
            values = params.at("values").get<std::vector<int>>();
        } else {
            std::mt19937 rng(params.value("seed", 11));
            std::uniform_int_distribution<int> dist(1, 99);
            int size = params.value("size", 12);
            for (int i = 0; i < size; ++i) values.push_back(dist(rng));
        }
        return std::make_unique<BSTInsert>(std::move(values));
    });
}  // namespace

}  // namespace algoviz::algorithms
