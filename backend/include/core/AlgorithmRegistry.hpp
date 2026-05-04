// AlgorithmRegistry.hpp
// -----------------------------------------------------------------------------
// A simple name -> factory map so the server can spin up an algorithm by id
// from a JSON command. New algorithms register themselves at startup.
// -----------------------------------------------------------------------------
#pragma once

#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

#include "core/IAlgorithm.hpp"

namespace algoviz {

using AlgorithmFactory =
    std::function<std::unique_ptr<IAlgorithm>(const nlohmann::json& params)>;

class AlgorithmRegistry {
public:
    static AlgorithmRegistry& instance() {
        static AlgorithmRegistry r;
        return r;
    }

    void add(const std::string& name, AlgorithmFactory f) {
        factories_[name] = std::move(f);
    }

    std::unique_ptr<IAlgorithm> create(const std::string& name,
                                       const nlohmann::json& params) const {
        auto it = factories_.find(name);
        if (it == factories_.end()) {
            throw std::runtime_error("Unknown algorithm: " + name);
        }
        return it->second(params);
    }

    std::vector<std::string> list() const {
        std::vector<std::string> out;
        out.reserve(factories_.size());
        for (auto& kv : factories_) out.push_back(kv.first);
        return out;
    }

private:
    std::unordered_map<std::string, AlgorithmFactory> factories_;
};

// Helper: register an algorithm at static-init time.
struct AutoRegister {
    AutoRegister(const std::string& name, AlgorithmFactory f) {
        AlgorithmRegistry::instance().add(name, std::move(f));
    }
};

}  // namespace algoviz
