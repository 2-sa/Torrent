#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace qbt::installer {

// Binary container layout (all integers little-endian):
//   Outer compressed blob (embedded in RCDATA):
//     [4 bytes]  magic            = "QBTP" (0x50544251)
//     [4 bytes]  formatVersion    = 1
//     [4 bytes]  compressAlgo     = COMPRESS_ALGORITHM_LZMS (5) or MSZIP (2)
//     [4 bytes]  reserved         = 0
//     [8 bytes]  uncompressedSize = exact byte length of the unpacked archive
//     [N bytes]  compressedStream = Windows Compression API stream
//
//   Inner unpacked archive:
//     [4 bytes]  magic            = "QBTF" (0x46544251)
//     [4 bytes]  fileCount
//     For each file:
//       [4 bytes]  pathLenBytes   (UTF-8 relative path using '/' separators)
//       [8 bytes]  fileSizeBytes
//       [pathLenBytes]  pathUtf8
//       [fileSizeBytes] fileData

constexpr uint32_t kOuterMagic = 0x50544251U; // "QBTP"
constexpr uint32_t kInnerMagic = 0x46544251U; // "QBTF"
constexpr uint32_t kArchiveVersion = 1U;
constexpr uint64_t kMaxUncompressedArchiveBytes = 512ULL * 1024ULL * 1024ULL; // 512 MiB safety cap
constexpr uint32_t kMaxFileCount = 4096U;
constexpr uint32_t kMaxPathLenBytes = 1024U;

struct OuterHeader {
    uint32_t magic = kOuterMagic;
    uint32_t version = kArchiveVersion;
    uint32_t compressAlgorithm = 0;
    uint32_t reserved = 0;
    uint64_t uncompressedSize = 0;
};

static_assert(sizeof(OuterHeader) == 24, "OuterHeader must be 24 bytes");

struct ArchiveEntryView {
    std::string relativePathUtf8;
    const uint8_t* data = nullptr;
    uint64_t size = 0;
};

struct ArchiveInputEntry {
    std::string relativePathUtf8;
    std::vector<uint8_t> data;
};

inline bool IsValidRelativeArchivePath(std::string_view path) {
    if (path.empty() || path.size() > kMaxPathLenBytes) {
        return false;
    }
    // Reject absolute paths, drive letters, backslashes, or null bytes.
    if (path.front() == '/' || path.front() == '\\') {
        return false;
    }
    if (path.size() >= 2 && path[1] == ':') {
        return false;
    }
    for (char c : path) {
        if (c == '\0' || c == '\\' || c == ':') {
            return false;
        }
    }

    // Reject "." or ".." path segments and empty segments ("//").
    size_t start = 0;
    while (start <= path.size()) {
        const size_t slash = path.find('/', start);
        const std::string_view seg = (slash == std::string_view::npos)
            ? path.substr(start)
            : path.substr(start, slash - start);
        if (seg.empty() || seg == "." || seg == "..") {
            return false;
        }
        if (slash == std::string_view::npos) {
            break;
        }
        start = slash + 1;
    }
    return true;
}

inline void AppendU32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xFFU));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFU));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFU));
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFU));
}

inline void AppendU64(std::vector<uint8_t>& out, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        out.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFFU));
    }
}

inline bool ReadU32(const uint8_t* data, size_t len, size_t& offset, uint32_t& outVal) {
    if (offset + 4 > len) {
        return false;
    }
    outVal = static_cast<uint32_t>(data[offset])
        | (static_cast<uint32_t>(data[offset + 1]) << 8)
        | (static_cast<uint32_t>(data[offset + 2]) << 16)
        | (static_cast<uint32_t>(data[offset + 3]) << 24);
    offset += 4;
    return true;
}

inline bool ReadU64(const uint8_t* data, size_t len, size_t& offset, uint64_t& outVal) {
    if (offset + 8 > len) {
        return false;
    }
    outVal = 0;
    for (int i = 0; i < 8; ++i) {
        outVal |= (static_cast<uint64_t>(data[offset + static_cast<size_t>(i)]) << (i * 8));
    }
    offset += 8;
    return true;
}

inline bool SerializeOuterHeader(const OuterHeader& hdr, std::vector<uint8_t>& out) {
    out.reserve(out.size() + sizeof(OuterHeader));
    AppendU32(out, hdr.magic);
    AppendU32(out, hdr.version);
    AppendU32(out, hdr.compressAlgorithm);
    AppendU32(out, hdr.reserved);
    AppendU64(out, hdr.uncompressedSize);
    return true;
}

inline bool ParseOuterHeader(const uint8_t* data, size_t len, OuterHeader& outHdr) {
    if (!data || len < sizeof(OuterHeader)) {
        return false;
    }
    size_t off = 0;
    if (!ReadU32(data, len, off, outHdr.magic)
        || !ReadU32(data, len, off, outHdr.version)
        || !ReadU32(data, len, off, outHdr.compressAlgorithm)
        || !ReadU32(data, len, off, outHdr.reserved)
        || !ReadU64(data, len, off, outHdr.uncompressedSize)) {
        return false;
    }
    if (outHdr.magic != kOuterMagic || outHdr.version != kArchiveVersion) {
        return false;
    }
    if (outHdr.uncompressedSize == 0 || outHdr.uncompressedSize > kMaxUncompressedArchiveBytes) {
        return false;
    }
    return true;
}

inline bool SerializeInnerArchive(const std::vector<ArchiveInputEntry>& entries, std::vector<uint8_t>& outBuffer, std::string& outError) {
    if (entries.empty() || entries.size() > kMaxFileCount) {
        outError = "Archive file count out of range.";
        return false;
    }

    size_t totalBytes = 8;
    for (const auto& e : entries) {
        if (!IsValidRelativeArchivePath(e.relativePathUtf8)) {
            outError = "Invalid relative path in archive: " + e.relativePathUtf8;
            return false;
        }
        totalBytes += 12 + e.relativePathUtf8.size() + e.data.size();
    }
    if (totalBytes > kMaxUncompressedArchiveBytes) {
        outError = "Uncompressed archive exceeds safety limit.";
        return false;
    }

    outBuffer.clear();
    outBuffer.reserve(totalBytes);
    AppendU32(outBuffer, kInnerMagic);
    AppendU32(outBuffer, static_cast<uint32_t>(entries.size()));

    for (const auto& e : entries) {
        AppendU32(outBuffer, static_cast<uint32_t>(e.relativePathUtf8.size()));
        AppendU64(outBuffer, static_cast<uint64_t>(e.data.size()));
        outBuffer.insert(outBuffer.end(), e.relativePathUtf8.begin(), e.relativePathUtf8.end());
        outBuffer.insert(outBuffer.end(), e.data.begin(), e.data.end());
    }
    return true;
}

inline bool ParseInnerArchive(const uint8_t* data, size_t len, std::vector<ArchiveEntryView>& outEntries, std::string& outError) {
    outEntries.clear();
    if (!data || len < 8) {
        outError = "Archive buffer is too small.";
        return false;
    }

    size_t offset = 0;
    uint32_t magic = 0;
    uint32_t fileCount = 0;
    if (!ReadU32(data, len, offset, magic) || !ReadU32(data, len, offset, fileCount)) {
        outError = "Failed reading archive header.";
        return false;
    }
    if (magic != kInnerMagic) {
        outError = "Invalid archive magic.";
        return false;
    }
    if (fileCount == 0 || fileCount > kMaxFileCount) {
        outError = "Invalid archive file count.";
        return false;
    }

    outEntries.reserve(fileCount);
    for (uint32_t i = 0; i < fileCount; ++i) {
        uint32_t pathLen = 0;
        uint64_t fileSize = 0;
        if (!ReadU32(data, len, offset, pathLen) || !ReadU64(data, len, offset, fileSize)) {
            outError = "Truncated archive entry header.";
            return false;
        }
        if (pathLen == 0 || pathLen > kMaxPathLenBytes || offset + pathLen > len) {
            outError = "Invalid archive entry path length.";
            return false;
        }
        std::string relPath(reinterpret_cast<const char*>(data + offset), pathLen);
        offset += pathLen;

        if (!IsValidRelativeArchivePath(relPath)) {
            outError = "Rejected unsafe relative path in archive.";
            return false;
        }
        if (fileSize > len - offset) {
            outError = "Truncated archive entry data.";
            return false;
        }

        ArchiveEntryView view;
        view.relativePathUtf8 = std::move(relPath);
        view.data = data + offset;
        view.size = fileSize;
        offset += static_cast<size_t>(fileSize);
        outEntries.push_back(std::move(view));
    }

    if (offset != len) {
        outError = "Trailing unexpected bytes in archive.";
        return false;
    }
    return true;
}

} // namespace qbt::installer
