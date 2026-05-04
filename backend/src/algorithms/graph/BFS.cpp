#include "algorithms/graph/BFS.hpp"

#include <queue>
#include <random>
#include <vector>

#include "core/AlgorithmRegistry.hpp"

namespace algoviz::algorithms {

void BFS::send(EmitFn& emit, const std::string& type, nlohmann::json payload) {
    StepEvent ev;
    ev.type = type;
    ev.payload = std::move(payload);
    ev.seq = ++seq_;
    ev.ts_ms = StepEvent::now_ms();
    emit(std::move(ev));
}

void BFS::run(EmitFn emit, ControlSignal& control) {
    std::vector<std::vector<int>> adj(n_);
    nlohmann::json edges_json = nlohmann::json::array();
    for (auto [u, v] : edges_) {
        adj[u].push_back(v);
        adj[v].push_back(u);
        edges_json.push_back({{"source", u}, {"target", v}});
    }
    nlohmann::json nodes_json = nlohmann::json::array();
    for (int i = 0; i < n_; ++i) nodes_json.push_back({{"id", i}});

    send(emit, "init",
         {{"nodes", nodes_json},
          {"edges", edges_json},
          {"source", source_},
          {"algorithm", name()},
          {"category", category()}});

    std::vector<int> dist(n_, -1);
    std::queue<int> q;
    q.push(source_);
    dist[source_] = 0;
    send(emit, "discover", {{"node", source_}, {"dist", 0}});

    while (!q.empty()) {
        if (!control.wait_if_paused()) return;
        int u = q.front();
        q.pop();
        send(emit, "visit", {{"node", u}, {"dist", dist[u]}});

        for (int v : adj[u]) {
            if (!control.wait_if_paused()) return;
            send(emit, "edge_traverse", {{"u", u}, {"v", v}});
            if (dist[v] == -1) {
                dist[v] = dist[u] + 1;
                q.push(v);
                send(emit, "discover",
                     {{"node", v}, {"from", u}, {"dist", dist[v]}});
            }
        }
    }

    send(emit, "done", {{"dist", dist}});
}

namespace {
::algoviz::AutoRegister _reg(
    "bfs", [](const nlohmann::json& params) -> std::unique_ptr<IAlgorithm> {
        int n = params.value("n", 12);
        int source = params.value("source", 0);
        std::vector<BFS::Edge> edges;
        if (params.contains("edges")) {
            for (auto& e : params.at("edges")) {
                edges.emplace_back(e.at(0).get<int>(), e.at(1).get<int>());
            }
        } else {
            // Random sparse graph.
            std::mt19937 rng(params.value("seed", 7));
            std::uniform_int_distribution<int> dist(0, n - 1);
            int m = params.value("m", n + n / 2);
            for (int i = 0; i < m; ++i) {
                int a = dist(rng), b = dist(rng);
                if (a != b) edges.emplace_back(a, b);
            }
        }
        return std::make_unique<BFS>(n, std::move(edges), source);
    });
}  // namespace

}  // namespace algoviz::algorithms
