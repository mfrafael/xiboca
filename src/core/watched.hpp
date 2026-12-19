// Dashboard looks - Runs a job that may never return, and gives up on it.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

namespace hui
{

// A job's side of it: beat() says it is alive, and given_up() that nobody
// waits for it any more, so it should end without touching anything shared.
class Watch
{
  public:
    void beat()
    {
        beats_.fetch_add(1);
    }
    bool given_up() const
    {
        return given_up_.load();
    }

  private:
    friend bool run_watched(std::function<void(Watch &)> job, std::chrono::milliseconds quiet);
    std::atomic<unsigned> beats_{0};
    std::atomic<bool> given_up_{false};
    std::mutex mutex_;
    std::condition_variable ended_;
    bool done_ = false;
};

// Runs the job on a thread of its own and waits for it. False when it went
// `quiet` long without a beat: its thread is then left behind, so the job
// must own all it uses (hold it in a shared_ptr it captured).
//
// On the console a request has stopped for good inside curl, past every time
// limit curl has, and with it the run of covers it was part of.
inline bool run_watched(std::function<void(Watch &)> job, std::chrono::milliseconds quiet)
{
    const auto watch = std::make_shared<Watch>();
    std::thread(
        [watch, job = std::move(job)]() mutable
        {
            job(*watch);
            job = nullptr; // what it owns goes before anyone hears it ended
            const std::lock_guard<std::mutex> lock(watch->mutex_);
            watch->done_ = true;
            watch->ended_.notify_all();
        })
        .detach();
    std::unique_lock<std::mutex> lock(watch->mutex_);
    unsigned seen = watch->beats_.load();
    auto since = std::chrono::steady_clock::now();
    while (!watch->done_)
    {
        watch->ended_.wait_for(lock, std::min(quiet, std::chrono::milliseconds(250)));
        const auto now = std::chrono::steady_clock::now();
        const unsigned beats = watch->beats_.load();
        if (beats != seen)
        {
            seen = beats;
            since = now;
        }
        else if (!watch->done_ && now - since >= quiet)
        {
            watch->given_up_.store(true);
            return false;
        }
    }
    return true;
}

} // namespace hui
