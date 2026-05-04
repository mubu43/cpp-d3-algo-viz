// Session.hpp
// -----------------------------------------------------------------------------
// One Session == one running algorithm bound to one WebSocket connection.
//
// Lifecycle:
//   * Created when the client sends a {"cmd":"start", "algorithm":"...", ...}.
//   * Owns a worker thread that runs the algorithm to completion or
//     cancellation.
//   * The worker emits StepEvents via a callback that pushes JSON frames onto
//     the WebSocket. The send is fire-and-forget (Crow handles backpressure).
//   * Control commands (pause/resume/step/speed) flip flags on a shared
//     ControlSignal -- they never block the I/O thread.
//   * On disconnect or replacement we cancel the worker and join.
// -----------------------------------------------------------------------------
#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

#include <nlohmann/json.hpp>

#include "core/AlgorithmRegistry.hpp"
#include "core/ControlSignal.hpp"
#include "core/IAlgorithm.hpp"

namespace algoviz {

class Session {
public:
    using SendFn = std::function<void(const std::string&)>;

    explicit Session(SendFn send) : send_(std::move(send)) {}

    ~Session() { stop(); }

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    // Start (or restart) an algorithm. Any previously running one is cancelled
    // first.
    void start(const std::string& algo_name, const nlohmann::json& params) {
        stop();
        control_ = std::make_unique<ControlSignal>();
        auto algo = AlgorithmRegistry::instance().create(algo_name, params);
        running_.store(true);
        worker_ = std::thread([this, algo = std::move(algo)]() mutable {
            try {
                algo->run(
                    [this](StepEvent ev) {
                        // Optional pacing: scale a small delay by 1/speed.
                        // Tiny delays keep the frontend queue from exploding
                        // even in the absence of any frontend throttling.
                        auto s = control_->speed();
                        if (s > 0.0) {
                            auto micros =
                                static_cast<int>(2000.0 / s);  // ~2 ms base
                            if (micros > 0) {
                                std::this_thread::sleep_for(
                                    std::chrono::microseconds(micros));
                            }
                        }
                        send_(ev.to_json().dump());
                    },
                    *control_);
            } catch (const std::exception& e) {
                nlohmann::json err{{"type", "error"},
                                   {"payload", {{"what", e.what()}}}};
                try { send_(err.dump()); } catch (...) {}
            }
            running_.store(false);
        });
    }

    void pause() { if (control_) control_->pause(); }
    void resume() { if (control_) control_->resume(); }
    void step(int n = 1) { if (control_) control_->step(n); }
    void set_speed(double s) { if (control_) control_->set_speed(s); }

    void stop() {
        if (control_) control_->cancel();
        if (worker_.joinable()) worker_.join();
        control_.reset();
        running_.store(false);
    }

    bool running() const { return running_.load(); }

private:
    SendFn send_;
    std::unique_ptr<ControlSignal> control_;
    std::thread worker_;
    std::atomic<bool> running_{false};
};

}  // namespace algoviz
