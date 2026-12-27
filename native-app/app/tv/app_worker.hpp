// Single App background worker slot. On Tizen/Emscripten the UI thread must never block in
// join() while a pthread Worker spawned by the job may still await its browser "loaded"
// message, so nonblocking mode defers the join and a single replacement continuation until
// App::tick reaps the finished worker with the browser event loop free.
#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <thread>
#include <utility>

namespace xs::tv::app_detail {

class AppWorker {
public:
    AppWorker() = default;
    ~AppWorker() {
        if (!thread_.joinable()) return;
        if (!nonblocking_ || finished_.load(std::memory_order_acquire)) thread_.join();
        else thread_.detach();
    }
    AppWorker(const AppWorker &) = delete;
    AppWorker &operator=(const AppWorker &) = delete;

    void set_nonblocking(bool enabled) { nonblocking_ = enabled; }
    bool nonblocking() const { return nonblocking_; }
    bool joinable() const { return thread_.joinable(); }
    bool finished() const { return finished_.load(std::memory_order_acquire); }
    bool busy() const { return thread_.joinable() && !finished(); }
    bool has_pending() const { return static_cast<bool>(pending_after_worker_); }

    void start(std::function<void()> job, std::function<void()> on_finished) {
        finished_.store(false, std::memory_order_release);
        thread_ = std::thread([this, job = std::move(job), on_finished = std::move(on_finished)] {
            job();
            finished_.store(true, std::memory_order_release);
            if (on_finished) on_finished();
        });
    }

    // Returns true when the UI thread must return to the event loop; a newer continuation
    // replaces any older pending one so rapid presses collapse cleanly. Leaves continuation
    // untouched when it returns false.
    bool defer(std::function<void()> &continuation) {
        if (!nonblocking_ || !thread_.joinable() || finished_.load(std::memory_order_acquire))
            return false;
        pending_after_worker_ = std::move(continuation);
        return true;
    }

    // Joins a finished worker and runs the latest pending continuation once.
    bool reap() {
        if (!thread_.joinable() || !finished_.load(std::memory_order_acquire)) return false;
        thread_.join();
        auto next = std::move(pending_after_worker_);
        pending_after_worker_ = nullptr;
        if (next) next();
        return true;
    }

    // Never blocks the nonblocking UI thread on a still-running worker; callers that replace
    // a running job must defer() or wait for reap() first.
    void finish() {
        if (!thread_.joinable()) return;
        if (!nonblocking_ || finished_.load(std::memory_order_acquire)) thread_.join();
    }

    void clear_pending() { pending_after_worker_ = nullptr; }

    // Tizen teardown fallback: wait briefly for a cancelled worker, then detach instead of
    // hanging the browser main thread indefinitely.
    void finish_bounded(std::chrono::milliseconds timeout) {
        if (!thread_.joinable()) return;
        if (!nonblocking_) {
            thread_.join();
            return;
        }
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (!finished_.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if (finished_.load(std::memory_order_acquire)) thread_.join();
        else thread_.detach();
    }

private:
    std::thread thread_;
    std::atomic<bool> finished_{true};
    bool nonblocking_ = false;
    std::function<void()> pending_after_worker_;
};

}  // namespace xs::tv::app_detail
