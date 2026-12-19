// ORION Media Center - One file of a ZIP on disk, read in pieces as it inflates.
// Copyright (C) 2026 BlackBearReloaded
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "platform/ps5/zip_stream.hpp"

#include <ctime>
#include <langinfo.h>
#include <archive.h>
#include <archive_entry.h>

#include <vector>

// libarchive asks the C library about the locale and local time, which the
// console's has not got. There is no locale here but UTF-8 names, one byte
// per character as far as the C library's own conversions go (it writes no
// more than that), and file times are kept as they are, in UTC.

// The most bytes a character takes: libarchive sizes its buffers by it when
// it turns names into this "UTF-8" locale's text, and one overran them.
extern "C" int ___mb_cur_max(void)
{
    return 4;
}

extern "C" char *nl_langinfo(nl_item item)
{
    static char utf8[] = "UTF-8";
    static char none[] = "";
    return item == CODESET ? utf8 : none;
}

extern "C" struct tm *localtime_r(const time_t *when, struct tm *out)
{
    // Days since 1970 to a civil date (Howard Hinnant's algorithm).
    const long long seconds = static_cast<long long>(*when);
    long long days = seconds / 86400;
    long long rest = seconds % 86400;
    if (rest < 0)
    {
        rest += 86400;
        --days;
    }
    *out = {};
    out->tm_hour = static_cast<int>(rest / 3600);
    out->tm_min = static_cast<int>(rest / 60 % 60);
    out->tm_sec = static_cast<int>(rest % 60);
    out->tm_wday = static_cast<int>((days % 7 + 11) % 7); // 1970-01-01 was a Thursday
    const long long z = days + 719468;
    const long long era = (z >= 0 ? z : z - 146096) / 146097;
    const long long doe = z - era * 146097;
    const long long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const long long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const long long mp = (5 * doy + 2) / 153;
    const long long day = doy - (153 * mp + 2) / 5 + 1;
    const long long month = mp < 10 ? mp + 3 : mp - 9;
    const long long year = yoe + era * 400 + (month <= 2 ? 1 : 0);
    out->tm_mday = static_cast<int>(day);
    out->tm_mon = static_cast<int>(month - 1);
    out->tm_year = static_cast<int>(year - 1900);
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    static const int kBefore[] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    out->tm_yday = kBefore[month - 1] + static_cast<int>(day) - 1 + (leap && month > 2 ? 1 : 0);
    return out;
}

namespace hui::sys
{

bool read_zip_entry(const std::string &zip, const std::string &entry,
                    const std::function<bool(std::string_view)> &each, std::string *error)
{
    // libarchive's locale and time stand-ins are in game_copy.cpp.
    archive *a = archive_read_new();
    archive_read_support_format_zip(a);
    if (archive_read_open_filename(a, zip.c_str(), 1 << 16) != ARCHIVE_OK)
    {
        *error = std::string("cannot open the archive: ") + archive_error_string(a);
        archive_read_free(a);
        return false;
    }
    bool found = false;
    bool ok = false;
    archive_entry *header = nullptr;
    while (!found && archive_read_next_header(a, &header) == ARCHIVE_OK)
    {
        const char *name = archive_entry_pathname(header);
        if (name == nullptr || entry != name)
        {
            archive_read_data_skip(a);
            continue;
        }
        found = true;
        std::vector<char> buffer(1u << 20);
        la_ssize_t got = 0;
        bool going = true;
        while (going && (got = archive_read_data(a, buffer.data(), buffer.size())) > 0)
            going = each(std::string_view(buffer.data(), static_cast<std::size_t>(got)));
        ok = going && got == 0;
        if (!going)
            *error = "stopped";
        else if (got < 0)
            *error = std::string("the archive is damaged: ") + archive_error_string(a);
    }
    if (!found)
        *error = entry + " is not in the archive";
    archive_read_free(a);
    return ok;
}

} // namespace hui::sys
