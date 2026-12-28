#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "ArchiveFormat.hpp"

#include <Windows.h>
#include <compressapi.h>

#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

bool ShouldExcludeFile(const std::filesystem::path& p) {
    std::wstring ext = p.extension().wstring();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t ch) {
        return static_cast<wchar_t>(towlower(ch));
    });
    // Exclude debug symbols and temporary files from the user installer payload.
    return ext == L".pdb" || ext == L".ilk" || ext == L".exp" || ext == L".lib";
}

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) {
        return {};
    }
    const int needed = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) {
        std::wcerr << L"Usage: PackPayload <input_dir> <output.bin>\n";
        return 1;
    }

    const std::filesystem::path rootDir(argv[1]);
    const std::filesystem::path outputPath(argv[2]);

    std::error_code ec;
    if (!std::filesystem::exists(rootDir, ec) || !std::filesystem::is_directory(rootDir, ec)) {
        std::wcerr << L"Input directory does not exist: " << rootDir.wstring() << L"\n";
        return 2;
    }

    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(rootDir, ec)) {
        if (ec) {
            std::wcerr << L"Failed enumerating directory.\n";
            return 3;
        }
        if (!entry.is_regular_file(ec)) {
            continue;
        }
        if (ShouldExcludeFile(entry.path())) {
            continue;
        }
        files.push_back(entry.path());
    }

    std::sort(files.begin(), files.end());
    if (files.empty()) {
        std::wcerr << L"No files found to pack in: " << rootDir.wstring() << L"\n";
        return 4;
    }

    std::vector<qbt::installer::ArchiveInputEntry> entries;
    entries.reserve(files.size());

    for (const auto& filePath : files) {
        const std::filesystem::path rel = std::filesystem::relative(filePath, rootDir, ec);
        if (ec) {
            std::wcerr << L"Failed computing relative path.\n";
            return 5;
        }
        std::wstring relW = rel.generic_wstring();
        std::string relUtf8 = WideToUtf8(relW);

        std::ifstream in(filePath, std::ios::binary | std::ios::ate);
        if (!in.is_open()) {
            std::wcerr << L"Cannot open file: " << filePath.wstring() << L"\n";
            return 6;
        }
        const auto pos = in.tellg();
        if (pos < 0) {
            std::wcerr << L"Failed sizing file: " << filePath.wstring() << L"\n";
            return 7;
        }
        const auto size = static_cast<size_t>(pos);
        in.seekg(0, std::ios::beg);

        qbt::installer::ArchiveInputEntry item;
        item.relativePathUtf8 = std::move(relUtf8);
        item.data.resize(size);
        if (size > 0 && !in.read(reinterpret_cast<char*>(item.data.data()), static_cast<std::streamsize>(size))) {
            std::wcerr << L"Failed reading file: " << filePath.wstring() << L"\n";
            return 8;
        }
        entries.push_back(std::move(item));
    }

    std::vector<uint8_t> rawArchive;
    std::string serializeErr;
    if (!qbt::installer::SerializeInnerArchive(entries, rawArchive, serializeErr)) {
        std::cerr << "SerializeInnerArchive failed: " << serializeErr << "\n";
        return 9;
    }

    // Prefer LZMS (high ratio, similar to LZMA, native in Windows 8+ cabinet.dll).
    DWORD algo = COMPRESS_ALGORITHM_LZMS;
    COMPRESSOR_HANDLE compressor = nullptr;
    if (!CreateCompressor(algo, nullptr, &compressor)) {
        algo = COMPRESS_ALGORITHM_MSZIP;
        if (!CreateCompressor(algo, nullptr, &compressor)) {
            std::wcerr << L"CreateCompressor failed: " << GetLastError() << L"\n";
            return 10;
        }
    }

    SIZE_T compressedSize = 0;
    Compress(compressor, rawArchive.data(), rawArchive.size(), nullptr, 0, &compressedSize);
    if (compressedSize == 0) {
        std::wcerr << L"Compress size query failed: " << GetLastError() << L"\n";
        CloseCompressor(compressor);
        return 11;
    }

    std::vector<uint8_t> compressed(compressedSize);
    if (!Compress(compressor, rawArchive.data(), rawArchive.size(), compressed.data(), compressed.size(), &compressedSize)) {
        std::wcerr << L"Compress failed: " << GetLastError() << L"\n";
        CloseCompressor(compressor);
        return 12;
    }
    CloseCompressor(compressor);

    qbt::installer::OuterHeader hdr;
    hdr.compressAlgorithm = algo;
    hdr.uncompressedSize = static_cast<uint64_t>(rawArchive.size());

    std::vector<uint8_t> headerBytes;
    qbt::installer::SerializeOuterHeader(hdr, headerBytes);

    std::filesystem::create_directories(outputPath.parent_path(), ec);
    std::ofstream out(outputPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        std::wcerr << L"Cannot open output file: " << outputPath.wstring() << L"\n";
        return 13;
    }

    out.write(reinterpret_cast<const char*>(headerBytes.data()), static_cast<std::streamsize>(headerBytes.size()));
    out.write(reinterpret_cast<const char*>(compressed.data()), static_cast<std::streamsize>(compressedSize));
    out.flush();
    if (!out.good()) {
        std::wcerr << L"Failed writing output file.\n";
        return 14;
    }

    std::wcout << L"Packed " << entries.size() << L" files ("
               << rawArchive.size() << L" -> " << (headerBytes.size() + compressedSize)
               << L" bytes, algo=" << algo << L")\n";
    return 0;
}
