#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "InstallEngine.hpp"
#include "ArchiveFormat.hpp"
#include "Resource.h"

#include <Windows.h>
#include <ShObjIdl.h>
#include <ShlObj.h>
#include <TlHelp32.h>
#include <compressapi.h>
#include <shellapi.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifndef QBT_INSTALLER_VERSION_WSTR
#define QBT_INSTALLER_VERSION_WSTR L"5.4.0"
#endif

namespace qbt::installer {

namespace {

constexpr wchar_t kAppName[] = L"qBittorrent";
constexpr wchar_t kAppExeName[] = L"qbittorrent.exe";
constexpr wchar_t kUninstallExeName[] = L"qBittorrent-Uninstall.exe";
constexpr wchar_t kShortcutName[] = L"qBittorrent.lnk";
constexpr wchar_t kUninstallKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\qBittorrent";
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kAppRegKey[] = L"Software\\qBittorrent";
constexpr wchar_t kCapabilitiesKey[] = L"Software\\qBittorrent\\Capabilities";
constexpr wchar_t kRegisteredAppsKey[] = L"Software\\RegisteredApplications";

inline const wchar_t* LText(const wchar_t* ar, const wchar_t* en) {
    return InstallEngine::IsArabicUi() ? ar : en;
}

std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), needed);
    return out;
}

std::wstring GetCurrentExePath() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (len == 0) {
            return {};
        }
        if (len < buf.size() - 1) {
            buf.resize(len);
            return buf;
        }
        buf.resize(buf.size() * 2);
    }
}

std::wstring FormatWin32Error(DWORD err) {
    wchar_t* msg = nullptr;
    const DWORD n = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, err, 0, reinterpret_cast<LPWSTR>(&msg), 0, nullptr);
    std::wstring out = (n > 0 && msg) ? std::wstring(msg, n) : (L"Error " + std::to_wstring(err));
    if (msg) {
        LocalFree(msg);
    }
    while (!out.empty() && (out.back() == L'\r' || out.back() == L'\n' || out.back() == L' ')) {
        out.pop_back();
    }
    return out;
}

bool RetryIo(const std::function<bool()>& fn, int maxAttempts = 6, DWORD baseDelayMs = 180) {
    for (int i = 1; i <= maxAttempts; ++i) {
        if (fn()) {
            return true;
        }
        if (i < maxAttempts) {
            Sleep(baseDelayMs * static_cast<DWORD>(i));
        }
    }
    return false;
}

void WriteRegStrValue(HKEY root, const wchar_t* subKey, const wchar_t* valueName, const std::wstring& value) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(root, subKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hKey, nullptr) == ERROR_SUCCESS && hKey) {
        const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
        RegSetValueExW(hKey, valueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), bytes);
        RegCloseKey(hKey);
    }
}

void WriteRegDwordValue(HKEY root, const wchar_t* subKey, const wchar_t* valueName, DWORD value) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(root, subKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &hKey, nullptr) == ERROR_SUCCESS && hKey) {
        RegSetValueExW(hKey, valueName, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
        RegCloseKey(hKey);
    }
}

void StopRunningApp() {
    const DWORD selfPid = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return;
    }

    std::vector<DWORD> pids;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (pe.th32ProcessID != selfPid && _wcsicmp(pe.szExeFile, kAppExeName) == 0) {
                pids.push_back(pe.th32ProcessID);
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);

    // Send graceful WM_CLOSE first so qBittorrent flushes resume data and cleans its tray icon.
    for (DWORD pid : pids) {
        struct EnumCtx { DWORD targetPid; };
        EnumCtx ctx{pid};
        EnumWindows([](HWND hwnd, LPARAM lp) -> BOOL {
            auto* c = reinterpret_cast<EnumCtx*>(lp);
            DWORD winPid = 0;
            GetWindowThreadProcessId(hwnd, &winPid);
            if (winPid == c->targetPid) {
                PostMessageW(hwnd, WM_CLOSE, 0, 0);
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&ctx));
    }

    for (DWORD pid : pids) {
        HANDLE proc = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
        if (proc) {
            if (WaitForSingleObject(proc, 3500) == WAIT_TIMEOUT) {
                TerminateProcess(proc, 0);
                WaitForSingleObject(proc, 2500);
            }
            CloseHandle(proc);
        }
    }
}

bool ExtractEmbeddedArchive(
    const std::wstring& targetDir,
    const InstallEngine::ProgressFn& progress,
    uint64_t& outTotalBytes,
    std::wstring& outError) {
    outTotalBytes = 0;
    HMODULE mod = GetModuleHandleW(nullptr);
    HRSRC res = FindResourceW(mod, MAKEINTRESOURCEW(IDR_PAYLOAD), RT_RCDATA);
    if (!res) {
        outError = LText(L"ملفات التثبيت المضمّنة غير موجودة.", L"Embedded payload resource is missing.");
        return false;
    }
    const DWORD totalSize = SizeofResource(mod, res);
    HGLOBAL loaded = LoadResource(mod, res);
    const auto* rawData = loaded ? static_cast<const uint8_t*>(LockResource(loaded)) : nullptr;
    if (!rawData || totalSize <= sizeof(OuterHeader)) {
        outError = LText(L"ملفات التثبيت فارغة أو تالفة.", L"Embedded payload resource is empty.");
        return false;
    }

    OuterHeader hdr{};
    if (!ParseOuterHeader(rawData, totalSize, hdr)) {
        outError = LText(L"ترويسة حزمة التثبيت غير صالحة.", L"Invalid payload header.");
        return false;
    }

    const uint8_t* compPtr = rawData + sizeof(OuterHeader);
    const size_t compLen = static_cast<size_t>(totalSize) - sizeof(OuterHeader);

    struct DecompGuard {
        DECOMPRESSOR_HANDLE handle = nullptr;
        ~DecompGuard() {
            if (handle) {
                CloseDecompressor(handle);
            }
        }
    };
    DecompGuard decomp;
    if (!CreateDecompressor(hdr.compressAlgorithm, nullptr, &decomp.handle)) {
        outError = FormatWin32Error(GetLastError());
        return false;
    }

    std::vector<uint8_t> unpacked;
    try {
        unpacked.resize(static_cast<size_t>(hdr.uncompressedSize));
    } catch (...) {
        outError = LText(L"الذاكرة غير كافية لفك ضغط الملفات.", L"Insufficient memory to extract payload.");
        return false;
    }

    if (progress) {
        progress(22, LText(L"فك ضغط حزمة التثبيت...", L"Decompressing package..."));
    }

    SIZE_T outBytes = 0;
    const BOOL ok = Decompress(
        decomp.handle,
        const_cast<uint8_t*>(compPtr),
        compLen,
        unpacked.data(),
        unpacked.size(),
        &outBytes);
    const DWORD decompErr = ok ? 0 : GetLastError();
    if (!ok || outBytes != hdr.uncompressedSize) {
        outError = FormatWin32Error(decompErr);
        return false;
    }

    std::vector<ArchiveEntryView> entries;
    std::string parseErr;
    if (!ParseInnerArchive(unpacked.data(), unpacked.size(), entries, parseErr)) {
        outError = Utf8ToWide(parseErr);
        return false;
    }

    const std::filesystem::path rootPath(targetDir);
    const size_t totalFiles = entries.size();
    for (size_t i = 0; i < totalFiles; ++i) {
        const auto& entry = entries[i];
        std::wstring relW = Utf8ToWide(entry.relativePathUtf8);
        std::replace(relW.begin(), relW.end(), L'/', L'\\');

        const std::filesystem::path destPath = rootPath / relW;
        const std::filesystem::path tmpPath = destPath.wstring() + L".tmp";

        std::error_code ec;
        std::filesystem::create_directories(destPath.parent_path(), ec);
        if (ec) {
            outError = LText(L"تعذّر إنشاء مجلد فرعي.", L"Failed creating subdirectory.");
            return false;
        }

        const bool wrote = RetryIo([&]() {
            std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
            if (!out.is_open()) {
                return false;
            }
            if (entry.size > 0) {
                out.write(reinterpret_cast<const char*>(entry.data), static_cast<std::streamsize>(entry.size));
            }
            out.flush();
            return out.good();
        });
        if (!wrote) {
            outError = LText(L"تعذّرت كتابة الملف: ", L"Failed writing file: ") + relW;
            return false;
        }

        const bool moved = RetryIo([&]() {
            return MoveFileExW(tmpPath.c_str(), destPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
        });
        if (!moved) {
            const DWORD err = GetLastError();
            std::filesystem::remove(tmpPath, ec);
            outError = FormatWin32Error(err);
            return false;
        }

        outTotalBytes += entry.size;
        if (progress) {
            const int pct = 28 + static_cast<int>(((i + 1) * 46) / std::max<size_t>(1, totalFiles));
            progress(pct, LText(L"استخراج ملفات qBittorrent...", L"Extracting qBittorrent files..."));
        }
    }

    return true;
}

void TryCreateShortcut(const std::wstring& lnkPath, const std::wstring& targetExe, const std::wstring& workDir) {
    if (lnkPath.empty()) {
        return;
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(lnkPath).parent_path(), ec);

    const HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IShellLinkW* link = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) && link) {
        link->SetPath(targetExe.c_str());
        link->SetWorkingDirectory(workDir.c_str());
        link->SetIconLocation(targetExe.c_str(), 0);
        link->SetDescription(L"qBittorrent — BitTorrent Client");

        IPersistFile* pf = nullptr;
        if (SUCCEEDED(link->QueryInterface(IID_PPV_ARGS(&pf))) && pf) {
            pf->Save(lnkPath.c_str(), TRUE);
            pf->Release();
        }
        link->Release();
    }
    if (SUCCEEDED(coHr)) {
        CoUninitialize();
    }
}

std::wstring GetStartMenuShortcutPath() {
    PWSTR raw = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Programs, 0, nullptr, &raw)) && raw) {
        std::wstring p = std::wstring(raw) + L"\\" + kShortcutName;
        CoTaskMemFree(raw);
        return p;
    }
    return {};
}

std::wstring GetDesktopShortcutPath() {
    PWSTR raw = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &raw)) && raw) {
        std::wstring p = std::wstring(raw) + L"\\" + kShortcutName;
        CoTaskMemFree(raw);
        return p;
    }
    return {};
}

void RegisterAssociations(const std::wstring& installDir, const std::wstring& exePath) {
    const std::wstring quotedOpenCmd = L"\"" + exePath + L"\" \"%1\"";
    const std::wstring defaultIcon = L"\"" + exePath + L"\",0";

    WriteRegStrValue(HKEY_CURRENT_USER, kAppRegKey, L"InstallLocation", installDir);
    WriteRegStrValue(HKEY_CURRENT_USER, kCapabilitiesKey, L"ApplicationName", kAppName);
    WriteRegStrValue(HKEY_CURRENT_USER, kCapabilitiesKey, L"ApplicationDescription", L"A BitTorrent client in Qt");
    WriteRegStrValue(HKEY_CURRENT_USER, L"Software\\qBittorrent\\Capabilities\\FileAssociations", L".torrent", L"qBittorrent.File.Torrent");
    WriteRegStrValue(HKEY_CURRENT_USER, L"Software\\qBittorrent\\Capabilities\\UrlAssociations", L"magnet", L"qBittorrent.Url.Magnet");
    WriteRegStrValue(HKEY_CURRENT_USER, kRegisteredAppsKey, kAppName, kCapabilitiesKey);

    WriteRegStrValue(HKEY_CURRENT_USER, L"Software\\Classes\\qBittorrent.File.Torrent", L"", L"Torrent File");
    WriteRegStrValue(HKEY_CURRENT_USER, L"Software\\Classes\\qBittorrent.File.Torrent\\DefaultIcon", L"", defaultIcon);
    WriteRegStrValue(HKEY_CURRENT_USER, L"Software\\Classes\\qBittorrent.File.Torrent\\shell\\open\\command", L"", quotedOpenCmd);

    WriteRegStrValue(HKEY_CURRENT_USER, L"Software\\Classes\\qBittorrent.Url.Magnet", L"", L"Magnet URI");
    WriteRegStrValue(HKEY_CURRENT_USER, L"Software\\Classes\\qBittorrent.Url.Magnet\\DefaultIcon", L"", defaultIcon);
    WriteRegStrValue(HKEY_CURRENT_USER, L"Software\\Classes\\qBittorrent.Url.Magnet\\shell\\open\\command", L"", quotedOpenCmd);

    WriteRegStrValue(HKEY_CURRENT_USER, L"Software\\Classes\\.torrent", L"", L"qBittorrent.File.Torrent");
    WriteRegStrValue(HKEY_CURRENT_USER, L"Software\\Classes\\.torrent", L"Content Type", L"application/x-bittorrent");

    WriteRegStrValue(HKEY_CURRENT_USER, L"Software\\Classes\\magnet", L"", L"URL:Magnet URI");
    WriteRegStrValue(HKEY_CURRENT_USER, L"Software\\Classes\\magnet", L"Content Type", L"application/x-magnet");
    WriteRegStrValue(HKEY_CURRENT_USER, L"Software\\Classes\\magnet", L"URL Protocol", L"");
    WriteRegStrValue(HKEY_CURRENT_USER, L"Software\\Classes\\magnet\\shell\\open\\command", L"", quotedOpenCmd);

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

void UnregisterAssociations() {
    HKEY regApps = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegisteredAppsKey, 0, KEY_SET_VALUE, &regApps) == ERROR_SUCCESS && regApps) {
        RegDeleteValueW(regApps, kAppName);
        RegCloseKey(regApps);
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, kAppRegKey);
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\qBittorrent.File.Torrent");
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\qBittorrent.Url.Magnet");
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

void RegisterUninstall(
    const std::wstring& installDir,
    const std::wstring& exePath,
    const std::wstring& uninstallerPath,
    bool hasUninstaller,
    uint64_t totalInstalledBytes) {
    WriteRegStrValue(HKEY_CURRENT_USER, kUninstallKey, L"DisplayName", kAppName);
    WriteRegStrValue(HKEY_CURRENT_USER, kUninstallKey, L"DisplayVersion", QBT_INSTALLER_VERSION_WSTR);
    WriteRegStrValue(HKEY_CURRENT_USER, kUninstallKey, L"Publisher", L"qBittorrent Modern UI");
    WriteRegStrValue(HKEY_CURRENT_USER, kUninstallKey, L"URLInfoAbout", L"https://github.com/2-sa/Torrent");
    WriteRegStrValue(HKEY_CURRENT_USER, kUninstallKey, L"InstallLocation", installDir);
    WriteRegStrValue(HKEY_CURRENT_USER, kUninstallKey, L"DisplayIcon", L"\"" + exePath + L"\",0");
    if (hasUninstaller) {
        WriteRegStrValue(HKEY_CURRENT_USER, kUninstallKey, L"UninstallString", L"\"" + uninstallerPath + L"\" --uninstall");
    }
    WriteRegDwordValue(HKEY_CURRENT_USER, kUninstallKey, L"NoModify", 1);
    WriteRegDwordValue(HKEY_CURRENT_USER, kUninstallKey, L"NoRepair", 1);
    const DWORD sizeKb = static_cast<DWORD>(std::max<uint64_t>(1024ULL, totalInstalledBytes / 1024ULL));
    WriteRegDwordValue(HKEY_CURRENT_USER, kUninstallKey, L"EstimatedSize", sizeKb);
}

std::wstring ResolveInstalledDir() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kUninstallKey, 0, KEY_QUERY_VALUE, &hKey) == ERROR_SUCCESS && hKey) {
        wchar_t buf[MAX_PATH]{};
        DWORD bytes = sizeof(buf);
        DWORD type = 0;
        const LSTATUS st = RegQueryValueExW(hKey, L"InstallLocation", nullptr, &type, reinterpret_cast<BYTE*>(buf), &bytes);
        RegCloseKey(hKey);
        if (st == ERROR_SUCCESS && type == REG_SZ && buf[0] != L'\0') {
            return std::wstring(buf);
        }
    }
    return InstallEngine::DefaultInstallDirectory();
}

} // namespace

bool InstallEngine::IsArabicUi() {
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_ARABIC;
}

std::wstring InstallEngine::DefaultInstallDirectory() {
    PWSTR raw = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw)) && raw) {
        std::wstring dir = std::wstring(raw) + L"\\qBittorrent";
        CoTaskMemFree(raw);
        return dir;
    }
    return L"C:\\Users\\Public\\qBittorrent";
}

InstallResult InstallEngine::Install(const ProgressFn& progress) {
    InstallResult result;
    const std::wstring targetDir = DefaultInstallDirectory();
    const std::wstring exePath = targetDir + L"\\" + kAppExeName;
    const std::wstring uninstallerPath = targetDir + L"\\" + kUninstallExeName;

    if (progress) {
        progress(10, LText(L"إغلاق النسخة السابقة...", L"Closing running instance..."));
    }
    StopRunningApp();

    if (progress) {
        progress(16, LText(L"تجهيز مجلد التثبيت...", L"Preparing install folder..."));
    }
    std::error_code ec;
    std::filesystem::create_directories(targetDir, ec);
    if (ec) {
        result.stepLabel = LText(L"إنشاء مجلد التثبيت", L"Create install directory");
        result.errorDetail = Utf8ToWide(ec.message());
        return result;
    }

    uint64_t totalBytes = 0;
    std::wstring err;
    if (!ExtractEmbeddedArchive(targetDir, progress, totalBytes, err)) {
        result.stepLabel = LText(L"استخراج ملفات البرنامج", L"Extract application files");
        result.errorDetail = err;
        return result;
    }

    if (progress) {
        progress(78, LText(L"تجهيز أداة الإزالة...", L"Preparing uninstaller..."));
    }
    bool hasUninstaller = false;
    const std::wstring selfPath = GetCurrentExePath();
    if (!selfPath.empty()) {
        if (_wcsicmp(selfPath.c_str(), uninstallerPath.c_str()) == 0) {
            hasUninstaller = true;
        } else {
            hasUninstaller = RetryIo([&]() {
                return CopyFileW(selfPath.c_str(), uninstallerPath.c_str(), FALSE) != FALSE;
            }, 3, 150);
        }
    }

    if (progress) {
        progress(85, LText(L"إنشاء الاختصارات...", L"Creating shortcuts..."));
    }
    TryCreateShortcut(GetStartMenuShortcutPath(), exePath, targetDir);
    TryCreateShortcut(GetDesktopShortcutPath(), exePath, targetDir);

    if (progress) {
        progress(93, LText(L"تسجيل روابط التورنت...", L"Registering torrent links..."));
    }
    RegisterAssociations(targetDir, exePath);
    RegisterUninstall(targetDir, exePath, uninstallerPath, hasUninstaller, totalBytes);

    if (progress) {
        progress(100, LText(L"اكتمل التثبيت!", L"Installation complete!"));
    }
    result.success = true;
    result.installedExePath = exePath;
    return result;
}

InstallResult InstallEngine::Uninstall(const ProgressFn& progress) {
    InstallResult result;
    const std::wstring installDir = ResolveInstalledDir();

    if (progress) {
        progress(18, LText(L"إغلاق qBittorrent...", L"Closing qBittorrent..."));
    }
    StopRunningApp();

    if (progress) {
        progress(42, LText(L"حذف الاختصارات...", L"Removing shortcuts..."));
    }
    std::error_code ec;
    const std::wstring startLnk = GetStartMenuShortcutPath();
    if (!startLnk.empty()) {
        std::filesystem::remove(startLnk, ec);
    }
    const std::wstring deskLnk = GetDesktopShortcutPath();
    if (!deskLnk.empty()) {
        std::filesystem::remove(deskLnk, ec);
    }

    if (progress) {
        progress(66, LText(L"تنظيف السجل...", L"Cleaning registry..."));
    }
    HKEY runKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKey, 0, KEY_SET_VALUE, &runKey) == ERROR_SUCCESS && runKey) {
        RegDeleteValueW(runKey, kAppName);
        RegCloseKey(runKey);
    }
    UnregisterAssociations();
    RegDeleteTreeW(HKEY_CURRENT_USER, kUninstallKey);

    if (progress) {
        progress(86, LText(L"حذف الملفات...", L"Removing files..."));
    }
    const std::filesystem::path dirPath(installDir);
    const bool safeDir = !installDir.empty()
        && installDir.find(L'"') == std::wstring::npos
        && _wcsicmp(dirPath.filename().c_str(), L"qBittorrent") == 0;

    if (safeDir) {
        // Delete everything we can right away (except the running uninstaller itself).
        for (const auto& entry : std::filesystem::directory_iterator(dirPath, ec)) {
            if (_wcsicmp(entry.path().filename().c_str(), kUninstallExeName) == 0) {
                continue;
            }
            std::filesystem::remove_all(entry.path(), ec);
        }

        // Schedule delayed self-removal for the remaining uninstaller binary and folder.
        std::wstring cmdLine = L"cmd.exe /c for /l %i in (1,1,12) do (rmdir /s /q \""
            + installDir + L"\" 2>nul & if not exist \"" + installDir + L"\" exit /b 0)";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(nullptr, cmdLine.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
    }

    if (progress) {
        progress(100, LText(L"أُزيل qBittorrent بنجاح.", L"qBittorrent removed."));
    }
    result.success = true;
    return result;
}

bool InstallEngine::LaunchInstalledApp(const std::wstring& exePath) {
    if (exePath.empty()) {
        return false;
    }
    const std::wstring workDir = std::filesystem::path(exePath).parent_path().wstring();
    HINSTANCE res = ShellExecuteW(
        nullptr, L"open", exePath.c_str(), nullptr,
        workDir.empty() ? nullptr : workDir.c_str(), SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(res) > 32;
}

} // namespace qbt::installer
