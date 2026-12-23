#include "zip.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <set>

namespace mdpp::convert {
namespace {

constexpr std::array<std::uint32_t, 256> kCrcTable = [] {
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t i = 0; i < 256; ++i) {
        std::uint32_t value = i;
        for (int bit = 0; bit < 8; ++bit) value = value & 1 ? 0xEDB88320u ^ (value >> 1) : value >> 1;
        table[i] = value;
    }
    return table;
}();

std::uint32_t Crc(std::string_view bytes) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (const char c : bytes) crc = kCrcTable[(crc ^ static_cast<unsigned char>(c)) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

// RFC 1951's tables for lengths and distances.
constexpr int kLengthBase[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr int kLengthBits[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr int kDistanceBase[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr int kDistanceBits[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
constexpr int kLongestCode = 15;

struct Codes {
    std::array<int, kLongestCode + 1> count{};
    std::vector<int> symbols;

    // False if there are more codes than fit.
    bool Make(const std::vector<int>& lengths) {
        count.fill(0);
        for (const int length : lengths) ++count[static_cast<std::size_t>(length)];
        count[0] = 0;
        int left = 1;
        for (int length = 1; length <= kLongestCode; ++length) {
            left = left * 2 - count[static_cast<std::size_t>(length)];
            if (left < 0) return false;
        }
        std::array<int, kLongestCode + 2> offset{};
        for (std::size_t length = 1; length <= kLongestCode; ++length) offset[length + 1] = offset[length] + count[length];
        symbols.assign(lengths.size(), 0);
        for (std::size_t i = 0; i < lengths.size(); ++i) {
            if (lengths[i]) symbols[static_cast<std::size_t>(offset[static_cast<std::size_t>(lengths[i])]++)] = static_cast<int>(i);
        }
        return true;
    }
};

class Unpacker {
public:
    Unpacker(std::string_view in, std::size_t size) : in_(in), size_(size) { out_.reserve(std::min<std::size_t>(size, in.size() * 8 + 64)); }

    std::optional<std::string> Run() {
        bool last = false;
        while (!last) {
            last = Bits(1) != 0;
            const int kind = Bits(2);
            if (bad_ || !(kind == 0 ? Stored() : kind == 1 ? Fixed() : kind == 2 && Dynamic())) return std::nullopt;
        }
        if (bad_ || out_.size() != size_) return std::nullopt;
        return std::move(out_);
    }

private:
    int Bits(int count) {
        while (held_ < count) {
            if (at_ >= in_.size()) {
                bad_ = true;
                return 0;
            }
            hold_ |= static_cast<std::uint32_t>(static_cast<unsigned char>(in_[at_++])) << held_;
            held_ += 8;
        }
        const int value = static_cast<int>(hold_ & ((1u << count) - 1));
        hold_ >>= count;
        held_ -= count;
        return value;
    }

    int Symbol(const Codes& codes) {
        int code = 0, first = 0, index = 0;
        for (std::size_t length = 1; length <= kLongestCode; ++length) {
            code |= Bits(1);
            if (bad_) return -1;
            const int count = codes.count[length];
            if (code - count < first) return codes.symbols[static_cast<std::size_t>(index + code - first)];
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        return -1;
    }

    bool Stored() {
        hold_ = 0;
        held_ = 0;
        if (at_ + 4 > in_.size()) return false;
        const auto byte = [&](std::size_t i) { return static_cast<std::size_t>(static_cast<unsigned char>(in_[at_ + i])); };
        const std::size_t length = byte(0) | byte(1) << 8, check = byte(2) | byte(3) << 8;
        at_ += 4;
        if ((length ^ check) != 0xFFFF || length > in_.size() - at_ || length > size_ - out_.size()) return false;
        out_ += in_.substr(at_, length);
        at_ += length;
        return true;
    }

    bool Fixed() {
        std::vector<int> lengths(288, 8);
        std::fill(lengths.begin() + 144, lengths.begin() + 256, 9);
        std::fill(lengths.begin() + 256, lengths.begin() + 280, 7);
        Codes literals, distances;
        return literals.Make(lengths) && distances.Make(std::vector<int>(30, 5)) && Block(literals, distances);
    }

    bool Dynamic() {
        const int literalCount = Bits(5) + 257, distanceCount = Bits(5) + 1, codeCount = Bits(4) + 4;
        if (bad_ || literalCount > 286 || distanceCount > 30) return false;
        constexpr std::size_t kOrder[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        std::vector<int> lengths(19, 0);
        for (int i = 0; i < codeCount; ++i) lengths[kOrder[i]] = Bits(3);
        Codes codes;
        if (bad_ || !codes.Make(lengths)) return false;
        const auto total = static_cast<std::size_t>(literalCount + distanceCount);
        lengths.clear();
        while (lengths.size() < total) {
            const int symbol = Symbol(codes);
            if (symbol < 0) return false;
            if (symbol < 16) {
                lengths.push_back(symbol);
                continue;
            }
            if (symbol == 16 && lengths.empty()) return false;
            const int value = symbol == 16 ? lengths.back() : 0, times = symbol == 16 ? 3 + Bits(2) : symbol == 17 ? 3 + Bits(3) : 11 + Bits(7);
            if (bad_ || lengths.size() + static_cast<std::size_t>(times) > total) return false;
            lengths.insert(lengths.end(), static_cast<std::size_t>(times), value);
        }
        Codes literals, distances;
        const auto middle = lengths.begin() + literalCount;
        return literals.Make({lengths.begin(), middle}) && distances.Make({middle, lengths.end()}) && Block(literals, distances);
    }

    bool Block(const Codes& literals, const Codes& distances) {
        for (;;) {
            const int symbol = Symbol(literals);
            if (symbol < 0) return false;
            if (symbol == 256) return true;
            if (symbol < 256) {
                if (out_.size() >= size_) return false;
                out_ += static_cast<char>(symbol);
                continue;
            }
            if (symbol > 285) return false;
            const std::size_t length = static_cast<std::size_t>(kLengthBase[symbol - 257] + Bits(kLengthBits[symbol - 257]));
            const int far = Symbol(distances);
            if (far < 0 || far > 29) return false;
            const std::size_t distance = static_cast<std::size_t>(kDistanceBase[far] + Bits(kDistanceBits[far]));
            if (bad_ || distance > out_.size() || length > size_ - out_.size()) return false;
            for (std::size_t i = 0, from = out_.size() - distance; i < length; ++i) out_ += out_[from + i]; // May overlap itself.
        }
    }

    std::string_view in_;
    std::size_t size_, at_ = 0;
    std::uint32_t hold_ = 0;
    int held_ = 0;
    bool bad_ = false;
    std::string out_;
};

class Numbers { // Little-endian fields.
public:
    explicit Numbers(std::string_view file) : file_(file) {}
    std::uint32_t Two(std::size_t at) const { return at + 2 <= file_.size() ? Byte(at) | Byte(at + 1) << 8 : 0; }
    std::uint32_t Four(std::size_t at) const { return Two(at) | Two(at + 2) << 16; }

private:
    std::uint32_t Byte(std::size_t at) const { return static_cast<unsigned char>(file_[at]); }
    std::string_view file_;
};

void Put(std::string& out, std::uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) out += static_cast<char>(value >> (8 * i) & 0xFF);
}

} // namespace

std::optional<std::string> Inflate(std::string_view packed, std::size_t size) { return Unpacker(packed, size).Run(); }

// One block with the fixed codes: simple, and small enough for text.
std::string Deflate(std::string_view bytes) {
    std::string out;
    std::uint32_t hold = 0;
    int held = 0;
    const auto put = [&](std::uint32_t value, int count) {
        hold |= value << held;
        held += count;
        for (; held >= 8; held -= 8, hold >>= 8) out += static_cast<char>(hold & 0xFF);
    };
    const auto code = [&](std::uint32_t value, int count) { // Codes stand with their highest bit first.
        std::uint32_t turned = 0;
        for (int i = 0; i < count; ++i) turned |= (value >> i & 1) << (count - 1 - i);
        put(turned, count);
    };
    const auto literal = [&](int symbol) {
        if (symbol < 144) code(static_cast<std::uint32_t>(0x30 + symbol), 8);
        else if (symbol < 256) code(static_cast<std::uint32_t>(0x190 + symbol - 144), 9);
        else if (symbol < 280) code(static_cast<std::uint32_t>(symbol - 256), 7);
        else code(static_cast<std::uint32_t>(0xC0 + symbol - 280), 8);
    };
    constexpr std::size_t kWindow = 32768, kLongest = 258, kShortest = 3, kBuckets = 1 << 15;
    constexpr int kTries = 32;
    std::vector<std::int64_t> head(kBuckets, -1), before(kWindow, -1);
    const auto bucket = [&](std::size_t at) {
        const auto byte = [&](std::size_t i) { return static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[at + i])); };
        return ((byte(0) | byte(1) << 8 | byte(2) << 16) * 2654435761u) >> 17;
    };
    const auto remember = [&](std::size_t at) {
        if (at + kShortest > bytes.size()) return;
        auto& first = head[bucket(at)];
        before[at % kWindow] = first;
        first = static_cast<std::int64_t>(at);
    };
    put(1, 1); // The last block,
    put(1, 2); // with fixed codes.
    for (std::size_t at = 0; at < bytes.size();) {
        std::size_t best = 0, distance = 0;
        if (at + kShortest <= bytes.size()) {
            std::int64_t from = head[bucket(at)];
            for (int tries = kTries; tries > 0 && from >= 0 && at - static_cast<std::size_t>(from) <= kWindow; --tries) {
                const auto start = static_cast<std::size_t>(from);
                const std::size_t most = std::min(kLongest, bytes.size() - at);
                std::size_t length = 0;
                while (length < most && bytes[start + length] == bytes[at + length]) ++length;
                if (length > best) best = length, distance = at - start;
                const std::int64_t next = before[start % kWindow];
                if (next >= from) break; // Written over since.
                from = next;
            }
        }
        if (best < kShortest) {
            literal(static_cast<unsigned char>(bytes[at]));
            remember(at++);
            continue;
        }
        int symbol = 28;
        while (kLengthBase[symbol] > static_cast<int>(best)) --symbol;
        literal(257 + symbol);
        put(static_cast<std::uint32_t>(static_cast<int>(best) - kLengthBase[symbol]), kLengthBits[symbol]);
        int far = 29;
        while (kDistanceBase[far] > static_cast<int>(distance)) --far;
        code(static_cast<std::uint32_t>(far), 5);
        put(static_cast<std::uint32_t>(static_cast<int>(distance) - kDistanceBase[far]), kDistanceBits[far]);
        for (std::size_t i = 0; i < best; ++i) remember(at + i);
        at += best;
    }
    literal(256);
    if (held) put(0, 8 - held);
    return out;
}

std::optional<std::vector<ZipEntry>> ReadZip(std::string_view file) {
    constexpr std::size_t kEnd = 22, kCentral = 46, kLocal = 30, kLongestNote = 65535;
    if (file.size() < kEnd) return std::nullopt;
    const Numbers numbers(file);
    std::size_t end = file.size() - kEnd;
    const std::size_t lowest = end > kLongestNote ? end - kLongestNote : 0;
    while (numbers.Four(end) != 0x06054B50) {
        if (end == lowest) return std::nullopt;
        --end;
    }
    std::vector<ZipEntry> entries;
    std::set<std::string> names;
    std::size_t at = numbers.Four(end + 16), total = 0;
    for (std::uint32_t left = numbers.Two(end + 10); left > 0; --left) {
        if (at + kCentral > file.size() || numbers.Four(at) != 0x02014B50) return std::nullopt;
        const std::uint32_t flags = numbers.Two(at + 8), method = numbers.Two(at + 10), crc = numbers.Four(at + 16);
        const std::size_t packed = numbers.Four(at + 20), size = numbers.Four(at + 24), nameLength = numbers.Two(at + 28), local = numbers.Four(at + 42);
        if (at + kCentral + nameLength > file.size() || local + kLocal > file.size() || numbers.Four(local) != 0x04034B50) return std::nullopt;
        ZipEntry entry{std::string(file.substr(at + kCentral, nameLength)), {}, method == 0};
        at += kCentral + nameLength + numbers.Two(at + 30) + numbers.Two(at + 32);
        const std::size_t begin = local + kLocal + numbers.Two(local + 26) + numbers.Two(local + 28);
        if ((flags & 1) || (method != 0 && method != 8) || begin > file.size() || packed > file.size() - begin) return std::nullopt;
        if ((total += size) > kLargestZip || !names.insert(entry.name).second) return std::nullopt;
        const std::string_view bytes = file.substr(begin, packed);
        if (method == 0) {
            if (packed != size) return std::nullopt;
            entry.bytes = bytes;
        } else {
            auto unpacked = Inflate(bytes, size);
            if (!unpacked) return std::nullopt;
            entry.bytes = std::move(*unpacked);
        }
        if (Crc(entry.bytes) != crc) return std::nullopt;
        entries.push_back(std::move(entry));
    }
    return entries;
}

std::string WriteZip(const std::vector<ZipEntry>& entries) {
    constexpr std::uint32_t kDate = 0x0021; // 1 January 1980: the same document gives the same file.
    std::string out, central;
    for (const ZipEntry& entry : entries) {
        std::string packed = entry.stored ? std::string() : Deflate(entry.bytes);
        const bool stored = entry.stored || packed.size() >= entry.bytes.size();
        const std::string& bytes = stored ? entry.bytes : packed;
        const auto begin = static_cast<std::uint32_t>(out.size());
        std::string shared;
        const bool ascii = std::ranges::all_of(entry.name, [](char c) { return static_cast<unsigned char>(c) < 0x80; });
        Put(shared, 20, 2);
        Put(shared, ascii ? 0 : 0x800, 2); // The name is UTF-8.
        Put(shared, stored ? 0 : 8, 2);
        Put(shared, 0, 2);
        Put(shared, kDate, 2);
        Put(shared, Crc(entry.bytes), 4);
        Put(shared, static_cast<std::uint32_t>(bytes.size()), 4);
        Put(shared, static_cast<std::uint32_t>(entry.bytes.size()), 4);
        Put(shared, static_cast<std::uint32_t>(entry.name.size()), 2);
        Put(shared, 0, 2);
        Put(out, 0x04034B50, 4);
        out.append(shared).append(entry.name).append(bytes);
        Put(central, 0x02014B50, 4);
        Put(central, 20, 2);
        central += shared;
        Put(central, 0, 2);
        Put(central, 0, 2);
        Put(central, 0, 2);
        Put(central, 0, 4);
        Put(central, begin, 4);
        central += entry.name;
    }
    const auto begin = static_cast<std::uint32_t>(out.size());
    out += central;
    Put(out, 0x06054B50, 4);
    Put(out, 0, 4);
    Put(out, static_cast<std::uint32_t>(entries.size()), 2);
    Put(out, static_cast<std::uint32_t>(entries.size()), 2);
    Put(out, static_cast<std::uint32_t>(central.size()), 4);
    Put(out, begin, 4);
    Put(out, 0, 2);
    return out;
}

} // namespace mdpp::convert
