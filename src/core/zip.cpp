// ORION Media Center - Reading a ZIP archive held in memory (stored and deflated entries).
// Copyright (C) 2026 BlackBearReloaded
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/zip.hpp"

#include "third_party/stb/image.h" // stbi_zlib_decode_noheader_buffer: raw deflate

#include <cstdint>
#include <limits>

namespace hui
{

namespace
{

constexpr std::uint32_t kEndOfDirectory = 0x06054b50;
constexpr std::uint32_t kDirectoryEntry = 0x02014b50;
constexpr std::uint32_t kLocalHeader = 0x04034b50;

std::uint32_t u16(std::string_view bytes, std::size_t at)
{
    return static_cast<std::uint32_t>(static_cast<std::uint8_t>(bytes[at])) |
           static_cast<std::uint32_t>(static_cast<std::uint8_t>(bytes[at + 1])) << 8;
}

std::uint32_t u32(std::string_view bytes, std::size_t at)
{
    return u16(bytes, at) | u16(bytes, at + 2) << 16;
}

// CRC-32 (IEEE 802.3, reflected), as ZIP keeps for each file.
std::uint32_t crc32(std::string_view bytes)
{
    std::uint32_t crc = 0xffffffffu;
    for (const char byte : bytes)
    {
        crc ^= static_cast<std::uint8_t>(byte);
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

void put16(std::string &out, std::uint32_t value)
{
    out += static_cast<char>(value & 0xffu);
    out += static_cast<char>((value >> 8) & 0xffu);
}

void put32(std::string &out, std::uint32_t value)
{
    put16(out, value & 0xffffu);
    put16(out, value >> 16);
}

} // namespace

std::string zip_files(const std::vector<std::pair<std::string, std::string>> &files)
{
    std::string out;
    std::string directory;
    for (const auto &[name, data] : files)
    {
        const auto offset = static_cast<std::uint32_t>(out.size());
        const std::uint32_t crc = crc32(data);
        const auto size = static_cast<std::uint32_t>(data.size());
        const auto name_size = static_cast<std::uint32_t>(name.size());
        // The local header: version 2.0, names in UTF-8 (bit 11), stored,
        // no date (1980-01-01 00:00).
        put32(out, kLocalHeader);
        put16(out, 20);
        put16(out, 0x0800);
        put16(out, 0);
        put16(out, 0);
        put16(out, 0x21);
        put32(out, crc);
        put32(out, size);
        put32(out, size);
        put16(out, name_size);
        put16(out, 0);
        out += name;
        out += data;
        put32(directory, kDirectoryEntry);
        put16(directory, 20);
        put16(directory, 20);
        put16(directory, 0x0800);
        put16(directory, 0);
        put16(directory, 0);
        put16(directory, 0x21);
        put32(directory, crc);
        put32(directory, size);
        put32(directory, size);
        put16(directory, name_size);
        put16(directory, 0); // extra
        put16(directory, 0); // comment
        put16(directory, 0); // disk
        put16(directory, 0); // internal attributes
        put32(directory, 0); // external attributes
        put32(directory, offset);
        directory += name;
    }
    const auto start = static_cast<std::uint32_t>(out.size());
    out += directory;
    put32(out, kEndOfDirectory);
    put16(out, 0);
    put16(out, 0);
    put16(out, static_cast<std::uint32_t>(files.size()));
    put16(out, static_cast<std::uint32_t>(files.size()));
    put32(out, static_cast<std::uint32_t>(directory.size()));
    put32(out, start);
    put16(out, 0);
    return out;
}

std::string unzip_first_head(std::string_view archive_start, std::size_t size)
{
    // The first file's own header opens the archive: 30 bytes, its name,
    // its extra field, then its data.
    if (archive_start.size() < 30 || u32(archive_start, 0) != 0x04034b50u)
        return "";
    const std::uint32_t method = u16(archive_start, 8);
    const std::size_t data = 30u + u16(archive_start, 26) + u16(archive_start, 28);
    if (data >= archive_start.size())
        return "";
    const std::string_view packed = archive_start.substr(data);
    if (method == 0)
        return std::string(packed.substr(0, size));
    if (method != 8)
        return "";
    // Inflating into a buffer too small for the file stops with an error,
    // and what was written by then is the file's beginning. Room to spare:
    // a copy that would cross the buffer's end is not written at all.
    std::string out(size + 4096, '\0');
    const int written = stbi_zlib_decode_noheader_buffer(
        out.data(), static_cast<int>(out.size()), packed.data(), static_cast<int>(packed.size()));
    if (written >= 0 && static_cast<std::size_t>(written) < size)
        out.resize(static_cast<std::size_t>(written));
    else
        out.resize(size);
    return out;
}

} // namespace hui
