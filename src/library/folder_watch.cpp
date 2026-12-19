// Dashboard looks - Games copied to the console while the app runs: whether their folders changed.
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "library/folder_watch.hpp"

#include "core/save_file.hpp"
#include "platform/ps5/system.hpp"

#include <chrono>
#include <sys/stat.h>
#include <utility>

namespace hui::library
{
namespace
{

// 0 for a folder that is not there (a drive not plugged in).
std::int64_t date_of(const std::string &folder)
{
    struct stat info{};
    if (::stat(folder.c_str(), &info) != 0)
        return 0;
    return static_cast<std::int64_t>(info.st_mtim.tv_sec) * 1'000'000'000 + info.st_mtim.tv_nsec;
}

} // namespace

FolderWatch::FolderWatch(const std::vector<std::string> &roots) : roots_(roots.begin(), roots.end())
{
    for (const std::string &root : roots_)
    {
        dates_[root] = date_of(root);
        add_inner(root);
    }
}

void FolderWatch::add_inner(const std::string &root)
{
    for (const save::DirectoryEntry &entry : save::list_directory(root))
    {
        if (!entry.directory || entry.name.front() == '.')
            continue;
        const std::string folder = root + "/" + entry.name;
        if (dates_.emplace(folder, 0).second)
            dates_[folder] = date_of(folder);
    }
}

bool FolderWatch::look()
{
    bool moved = false;
    std::vector<std::string> roots_changed;
    for (auto &[folder, date] : dates_)
    {
        const std::int64_t now = date_of(folder);
        if (now == date)
            continue;
        date = now;
        moved = true;
        changing_.insert(folder);
        if (roots_.count(folder) != 0)
            roots_changed.push_back(folder);
    }
    for (const std::string &root : roots_changed)
    {
        const std::size_t before = dates_.size();
        add_inner(root);
        // A new folder's games may still be on their way.
        if (dates_.size() != before)
        {
            for (const auto &[folder, date] : dates_)
            {
                if (folder.rfind(root + "/", 0) == 0)
                    changing_.insert(folder);
            }
        }
    }
    if (changing_.empty())
        return false;
    std::string now = contents();
    if (moved || now != seen_)
    {
        seen_ = std::move(now);
        return false;
    }
    changing_.clear();
    seen_.clear();
    return true;
}

std::string FolderWatch::contents() const
{
    std::string out;
    for (const std::string &folder : changing_)
    {
        for (const save::DirectoryEntry &entry : save::list_directory(folder))
        {
            struct stat info{};
            if (!entry.directory && ::stat((folder + "/" + entry.name).c_str(), &info) == 0)
                out += entry.name + "\t" + std::to_string(info.st_size) + "\n";
        }
    }
    return out;
}

FolderWatcher::~FolderWatcher()
{
    stop();
}

void FolderWatcher::start(std::vector<std::string> roots, int every_ms, std::function<void()> first)
{
    stop();
    stop_ = false;
    thread_.start(
        [this, roots = std::move(roots), every_ms, first = std::move(first)]
        {
            if (first)
                first();
            FolderWatch watch(roots);
            bool told = false;
            std::unique_lock<std::mutex> lock(mutex_);
            while (!wake_.wait_for(lock, std::chrono::milliseconds(every_ms),
                                   [this] { return stop_; }))
            {
                lock.unlock();
                const std::int64_t from = sys::monotonic_us();
                if (watch.look())
                    changed_ = true;
                if (!std::exchange(told, true))
                    sys::log("[LOOKS] games' folders: %d looked at in %lld us", watch.folders(),
                             static_cast<long long>(sys::monotonic_us() - from));
                lock.lock();
            }
        },
        256u << 10);
}

void FolderWatcher::stop()
{
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

} // namespace hui::library
