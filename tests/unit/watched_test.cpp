// Dashboard looks - Tests for jobs that may never return (core/watched.hpp).
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/watched.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>

namespace
{

using namespace std::chrono_literals;

TEST(Watched, AJobThatEndsIsWaitedFor)
{
    const auto done = std::make_shared<int>(0);
    EXPECT_TRUE(hui::run_watched([done](hui::Watch &) { *done = 7; }, 2000ms));
    EXPECT_EQ(*done, 7);
}

TEST(Watched, ASlowJobThatBeatsIsNotGivenUp)
{
    EXPECT_TRUE(hui::run_watched(
        [](hui::Watch &watch)
        {
            for (int i = 0; i < 30; ++i)
            {
                std::this_thread::sleep_for(20ms);
                watch.beat();
            }
        },
        300ms));
}

TEST(Watched, AQuietJobIsLeftBehindAndTold)
{
    struct Shared
    {
        std::atomic<bool> release{false};
        std::atomic<int> told{-1};
    };
    const auto shared = std::make_shared<Shared>();
    const auto start = std::chrono::steady_clock::now();
    EXPECT_FALSE(hui::run_watched(
        [shared](hui::Watch &watch)
        {
            while (!shared->release.load())
                std::this_thread::sleep_for(1ms);
            shared->told = watch.given_up() ? 1 : 0;
        },
        100ms));
    EXPECT_LT(std::chrono::steady_clock::now() - start, 2s);
    shared->release = true;
    for (int i = 0; i < 2000 && shared->told < 0; ++i)
        std::this_thread::sleep_for(1ms);
    EXPECT_EQ(shared->told, 1);
}

} // namespace
