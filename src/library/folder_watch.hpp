// Dashboard looks - Games copied to the console while the app runs: whether their folders changed.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/stack_thread.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace hui::library
{

// A folder's own date changes when a file in it comes, goes or is renamed.
// A look asks only for that date, of each root and of the folders right
// inside it (content/gba): a few dozen small questions, no folder read. One
// whose date changed is listed, look after look, until nothing in it grows
// any more: a copy under way is not a game yet.
class FolderWatch
{
  public:
    explicit FolderWatch(const std::vector<std::string> &roots);
    // True once for each change that has settled.
    bool look();
    int folders() const
    {
        return static_cast<int>(dates_.size());
    }

  private:
    void add_inner(const std::string &root);
    std::string contents() const;

    std::set<std::string> roots_;
    std::map<std::string, std::int64_t> dates_;
    std::set<std::string> changing_;
    std::string seen_; // what the changing folders held at the last look
};

// The same on a thread of its own, asleep between two looks.
class FolderWatcher
{
  public:
    FolderWatcher() = default;
    FolderWatcher(const FolderWatcher &) = delete;
    FolderWatcher &operator=(const FolderWatcher &) = delete;
    ~FolderWatcher();

    // Watches roots from now on; first, when given, runs on the thread.
    void start(std::vector<std::string> roots, int every_ms, std::function<void()> first = {});
    void stop();
    // True once for each settled change.
    bool take_changed()
    {
        return changed_.exchange(false);
    }

  private:
    StackThread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool stop_ = false;
    std::atomic<bool> changed_{false};
};

} // namespace hui::library
