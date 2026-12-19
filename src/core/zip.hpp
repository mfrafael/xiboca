// ORION Media Center - ZIP archives in memory: reading them, and storing files in one.
// Copyright (C) 2026 BlackBearReloaded
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hui
{

// The first bytes of the first file in an archive, from the archive's own
// beginning (its first few thousand bytes are enough): what a file's header
// says, without reading or inflating the whole of it. Up to `size` bytes;
// fewer, or none, when the beginning given does not hold them or the entry
// is neither stored nor deflated. Meant for small sizes (a header).
std::string unzip_first_head(std::string_view archive_start, std::size_t size);

// A ZIP holding these files (name, contents), stored as they are: what a
// browser saves and any unzip opens. Meant for a few megabytes of text.
//
//   const std::string archive = zip_files({{"boot.txt", boot}, {"art.txt", art}});
std::string zip_files(const std::vector<std::pair<std::string, std::string>> &files);

} // namespace hui
