// ControlSignal.hpp
// -----------------------------------------------------------------------------
// Control-plane primitives shared between the server thread and the algorithm
// worker thread. The algorithm calls `wait_if_paused()` between steps and
// checks `is_cancelled()` to bail out cleanly when the user disconnects or
// requests a reset.
//
// This file is part of the algorithm core (no networking) so unit tests can
// drive algorithms in pause/step mode without a server.
// -----------------------------------------------------------------------------
#pragma once

#include <atomic>
#include <condition_variable>
#include <mutex>

namespace algoviz {

class ControlSignal {
public:
    // Pause / resume ----------------------------------------------------------
    void pause() {
        std::lock_guard<std::mutex> lk(mu_);
        paused_ = true;
    }

    void resume() {
        {
            std::lock_guard<std::mutex> lk(mu_);
            paused_ = false;
            step_credits_ = 0;
        }
        cv_.notify_all();
    }

    // Single-step: release exactly one step from the paused state, then
    // re-pause automatically. Multiple step() calls accumulate credits.
    void step(int n = 1) {
        {
            std::lock_guard<std::mutex> lk(mu_);
            paused_ = true;
            step_credits_ += n;
        }
        cv_.notify_all();
    }

    // Cancellation ------------------------------------------------------------
    void cancel() {
        cancelled_.store(true, std::memory_order_release);
        cv_.notify_all();
    }

    bool is_cancelled() const noexcept {
        return cancelled_.load(std::memory_order_acquire);
    }

    // Speed: a multiplier the algorithm/server may use to scale a per-step
    // delay. 1.0 == "natural" speed. Frontend animation duration is tied to
    // the same value so things look consistent.
    void set_speed(double s) { speed_.store(s, std::memory_order_release); }
    double speed() const noexcept {
        return speed_.load(std::memory_order_acquire);
    }

    // Called by the algorithm BEFORE producing the next step. Returns false if
    // the algorithm should abort (cancellation requested).
    bool wait_if_paused() {
        std::unique_lock<std::mutex> lk(mu_);
        cv_.wait(lk, [&] {
            if (cancelled_.load(std::memory_order_acquire)) return true;
            if (!paused_) return true;
            if (step_credits_ > 0) return true;
            return false;
        });
        if (cancelled_.load(std::memory_order_acquire)) return false;
        if (step_credits_ > 0) {
            --step_credits_;
            // After consuming a credit we *stay* paused. Resume clears it.
        }
        return true;
    }

private:
    mutable std::mutex mu_;
    std::condition_variable cv_;
    bool paused_{false};
    int step_credits_{0};
    std::atomic<bool> cancelled_{false};
    std::atomic<double> speed_{1.0};
};

}  // namespace algoviz
