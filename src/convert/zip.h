// Reads and writes zip files, which Word and OpenOffice documents are. Written in-house,
// and free of Windows. Input is untrusted.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mdpp::convert {

struct ZipEntry {
    std::string name;
    std::string bytes;
    bool stored = false; // Written without compression.
};

// Nothing if it is no zip file, is damaged or encrypted, or grows beyond kLargestZip.
inline constexpr std::size_t kLargestZip = 256u * 1024 * 1024;
std::optional<std::vector<ZipEntry>> ReadZip(std::string_view file);
std::string WriteZip(const std::vector<ZipEntry>& entries);

std::optional<std::string> Inflate(std::string_view packed, std::size_t size);
std::string Deflate(std::string_view bytes);

} // namespace mdpp::convert
