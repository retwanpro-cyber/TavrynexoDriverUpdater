#include "backup.h"
#include "util.h"
#include <srrestoreptapi.h>

namespace {

int CountSubdirs(const std::wstring& dir) {
    int n = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && wcscmp(fd.cFileName, L".") != 0 && wcscmp(fd.cFileName, L"..") != 0) ++n;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}

std::wstring Sanitize(std::wstring s) {
    for (auto& c : s) if (c == L'\t' || c == L'\r' || c == L'\n') c = L' ';
    return s;
}

bool StartsWithNoCase(const std::wstring& s, const wchar_t* prefix) {
    size_t n = wcslen(prefix);
    return s.size() >= n && _wcsnicmp(s.c_str(), prefix, n) == 0;
}

}  // namespace

BackupResult CreateDriverBackup(const std::vector<InstalledDriver>& snapshot) {
    BackupResult res;
    std::wstring dir = util::BackupsDir() + L"\\" + util::NowStamp();
    std::wstring drivers = dir + L"\\drivers";
    if (!util::EnsureDir(drivers)) return res;

    std::wstring out;
    int code = util::RunProcess(L"pnputil.exe /export-driver * \"" + drivers + L"\"", &out, 1800000);
    util::Log(util::Format(L"pnputil /export-driver exit=%d", code));
    // 259 = ERROR_NO_MORE_ITEMS (no third-party packages to export) is not an error.
    if (code != 0 && code != 259 && code != 3010) {
        util::Log(L"pnputil output: " + out);
        return res;
    }

    std::wstring snap;
    for (const auto& d : snapshot)
        snap += Sanitize(d.instanceId) + L"\t" + Sanitize(d.infName) + L"\t" + Sanitize(d.version) + L"\t" + Sanitize(d.name) + L"\n";
    util::WriteTextFile(dir + L"\\snapshot.tsv", snap);

    res.ok = true;
    res.path = dir;
    res.drivers = CountSubdirs(drivers);
    return res;
}

bool CreateRestorePoint(const std::wstring& description, std::wstring& error) {
    typedef BOOL(WINAPI * SetRestorePointFn)(PRESTOREPOINTINFOW, PSTATEMGRSTATUS);
    HMODULE mod = LoadLibraryW(L"srclient.dll");
    if (!mod) { error = L"srclient.dll not available"; return false; }
    SetRestorePointFn fn = (SetRestorePointFn)GetProcAddress(mod, "SRSetRestorePointW");
    if (!fn) { FreeLibrary(mod); error = L"SRSetRestorePointW not available"; return false; }

    // Windows normally allows one restore point per 24h; lift that limit temporarily.
    const wchar_t* keyPath = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\SystemRestore";
    const wchar_t* valName = L"SystemRestorePointCreationFrequency";
    HKEY key = nullptr;
    bool haveKey = RegCreateKeyExW(HKEY_LOCAL_MACHINE, keyPath, 0, nullptr, 0, KEY_READ | KEY_WRITE | KEY_WOW64_64KEY, nullptr, &key, nullptr) == ERROR_SUCCESS;
    DWORD oldVal = 0, oldSize = sizeof(oldVal), oldType = 0;
    bool hadOld = false;
    if (haveKey) {
        hadOld = RegQueryValueExW(key, valName, nullptr, &oldType, (LPBYTE)&oldVal, &oldSize) == ERROR_SUCCESS && oldType == REG_DWORD;
        DWORD zero = 0;
        RegSetValueExW(key, valName, 0, REG_DWORD, (const BYTE*)&zero, sizeof(zero));
    }

    RESTOREPOINTINFOW info = {};
    info.dwEventType = BEGIN_SYSTEM_CHANGE;
    info.dwRestorePtType = DEVICE_DRIVER_INSTALL;
    info.llSequenceNumber = 0;
    wcsncpy_s(info.szDescription, description.c_str(), _TRUNCATE);
    STATEMGRSTATUS st = {};
    BOOL ok = fn(&info, &st);
    bool success = ok && st.nStatus == ERROR_SUCCESS;
    if (success) {
        info.dwEventType = END_SYSTEM_CHANGE;
        info.llSequenceNumber = st.llSequenceNumber;
        STATEMGRSTATUS st2 = {};
        fn(&info, &st2);
    } else {
        error = util::Format(L"SRSetRestorePoint status %lu", st.nStatus);
        util::Log(error);
    }

    if (haveKey) {
        if (hadOld) RegSetValueExW(key, valName, 0, REG_DWORD, (const BYTE*)&oldVal, sizeof(oldVal));
        else RegDeleteValueW(key, valName);
        RegCloseKey(key);
    }
    FreeLibrary(mod);
    return success;
}

std::vector<BackupInfo> ListBackups() {
    std::vector<BackupInfo> list;
    std::wstring root = util::BackupsDir();
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return list;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        std::wstring name = fd.cFileName;
        if (name == L"." || name == L"..") continue;
        BackupInfo b;
        b.name = name;
        b.path = root + L"\\" + name;
        // yyyyMMdd_HHmmss -> yyyy-MM-dd HH:mm:ss
        if (name.size() == 15 && name[8] == L'_')
            b.when = name.substr(0, 4) + L"-" + name.substr(4, 2) + L"-" + name.substr(6, 2) + L" " + name.substr(9, 2) + L":" + name.substr(11, 2) + L":" + name.substr(13, 2);
        else b.when = name;
        b.drivers = CountSubdirs(b.path + L"\\drivers");
        list.push_back(std::move(b));
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(list.begin(), list.end(), [](const BackupInfo& a, const BackupInfo& b) { return a.name > b.name; });
    return list;
}

bool RestoreBackup(const std::wstring& backupPath, const std::vector<InstalledDriver>& current, std::wstring& log) {
    std::wstring snapText;
    std::map<std::wstring, std::wstring> snapInf;   // instanceId -> inf name at backup time
    if (util::ReadTextFile(backupPath + L"\\snapshot.tsv", snapText)) {
        for (auto& line : util::SplitLines(snapText)) {
            auto f = util::Split(line, L'\t');
            if (f.size() >= 2) snapInf[f[0]] = f[1];
        }
    }

    // Remove driver packages that were installed after the backup, so that the older, backed-up package wins.
    std::vector<std::wstring> toDelete;
    for (const auto& d : current) {
        auto it = snapInf.find(d.instanceId);
        if (it == snapInf.end()) continue;
        if (!StartsWithNoCase(d.infName, L"oem")) continue;
        if (_wcsicmp(d.infName.c_str(), it->second.c_str()) == 0) continue;
        if (std::find(toDelete.begin(), toDelete.end(), d.infName) == toDelete.end()) toDelete.push_back(d.infName);
    }
    for (const auto& inf : toDelete) {
        std::wstring out;
        int c = util::RunProcess(L"pnputil.exe /delete-driver " + inf + L" /uninstall /force", &out, 300000);
        log += util::Format(L"delete %s -> %d\n", inf.c_str(), c);
    }

    std::wstring out;
    int code = util::RunProcess(L"pnputil.exe /add-driver \"" + backupPath + L"\\drivers\\*.inf\" /subdirs /install", &out, 1800000);
    log += out;
    util::Log(util::Format(L"Restore %s: add-driver exit=%d (deleted %zu newer packages)", backupPath.c_str(), code, toDelete.size()));
    return code == 0 || code == 3010 || code == 259;
}
