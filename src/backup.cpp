#include "backup.h"
#include "signature.h"
#include "util.h"
#include <srrestoreptapi.h>
#include <newdev.h>
#include <set>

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

void FindInfs(const std::wstring& dir, std::vector<std::wstring>& out) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        std::wstring name = fd.cFileName;
        if (name == L"." || name == L"..") continue;
        std::wstring full = dir + L"\\" + name;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) FindInfs(full, out);
        } else if (name.size() > 4 && _wcsicmp(name.c_str() + name.size() - 4, L".inf") == 0) {
            out.push_back(full);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

std::wstring Sanitize(std::wstring s) {
    for (auto& c : s) if (c == L'\t' || c == L'\r' || c == L'\n') c = L' ';
    return s;
}

std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

void RemoveDir(const std::wstring& dir) {
    util::RunProcess(L"cmd.exe /c rd /s /q \"" + dir + L"\"", nullptr, 120000);
}

// ---- restore point registry override (24h limit), crash-safe -------------------------------------------------
const wchar_t* kSrKey = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\SystemRestore";
const wchar_t* kSrVal = L"SystemRestorePointCreationFrequency";

std::wstring MarkerPath() { return util::DataDir() + L"\\srfreq.bak"; }

void ApplyRegistryRestore(bool hadOld, DWORD oldVal) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kSrKey, 0, KEY_READ | KEY_WRITE | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS) return;
    if (hadOld) RegSetValueExW(key, kSrVal, 0, REG_DWORD, (const BYTE*)&oldVal, sizeof(oldVal));
    else RegDeleteValueW(key, kSrVal);
    RegCloseKey(key);
}

class FrequencyOverride {
public:
    FrequencyOverride() {
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, kSrKey, 0, nullptr, 0, KEY_READ | KEY_WRITE | KEY_WOW64_64KEY, nullptr, &key_, nullptr) != ERROR_SUCCESS) return;
        DWORD size = sizeof(old_), type = 0;
        hadOld_ = RegQueryValueExW(key_, kSrVal, nullptr, &type, (LPBYTE)&old_, &size) == ERROR_SUCCESS && type == REG_DWORD;
        // Marker first, so a crash between here and the destructor can be repaired at the next start.
        util::WriteTextFile(MarkerPath(), util::Format(L"had=%d\nvalue=%lu\n", hadOld_ ? 1 : 0, old_));
        DWORD zero = 0;
        RegSetValueExW(key_, kSrVal, 0, REG_DWORD, (const BYTE*)&zero, sizeof(zero));
        active_ = true;
        util::Log(L"Restore-point frequency limit lifted temporarily");
    }
    ~FrequencyOverride() {
        if (!active_) { if (key_) RegCloseKey(key_); return; }
        if (hadOld_) RegSetValueExW(key_, kSrVal, 0, REG_DWORD, (const BYTE*)&old_, sizeof(old_));
        else RegDeleteValueW(key_, kSrVal);
        RegCloseKey(key_);
        DeleteFileW(MarkerPath().c_str());
        util::Log(L"Restore-point frequency limit restored");
    }
private:
    HKEY key_ = nullptr;
    bool active_ = false, hadOld_ = false;
    DWORD old_ = 0;
};

}  // namespace

void RecoverRestorePointRegistry() {
    std::wstring text;
    if (!util::ReadTextFile(MarkerPath(), text)) return;
    bool hadOld = false;
    DWORD val = 0;
    for (auto& line : util::SplitLines(text)) {
        if (line.rfind(L"had=", 0) == 0) hadOld = _wtoi(line.c_str() + 4) != 0;
        if (line.rfind(L"value=", 0) == 0) val = (DWORD)_wtoi64(line.c_str() + 6);
    }
    ApplyRegistryRestore(hadOld, val);
    DeleteFileW(MarkerPath().c_str());
    util::Log(L"Recovered restore-point registry value after an interrupted run");
}

BackupResult CreateDriverBackup(const std::vector<InstalledDriver>& snapshot, const std::vector<std::wstring>& mustCover,
                                const std::function<void(float)>& progress) {
    BackupResult res;
    std::wstring dir = util::BackupsDir() + L"\\" + util::NowStamp();
    std::wstring drivers = dir + L"\\drivers";
    if (!util::EnsureDir(drivers)) return res;

    std::set<std::wstring> packages, critical;
    for (const auto& d : snapshot)
        if (IsThirdPartyInf(d.infName)) packages.insert(Lower(d.infName));
    for (const auto& inst : mustCover)
        for (const auto& d : snapshot)
            if (d.instanceId == inst && IsThirdPartyInf(d.infName)) critical.insert(Lower(d.infName));

    int exported = 0, failedCritical = 0, failedOther = 0;
    size_t i = 0;
    for (const auto& pkg : packages) {
        if (util::Cancelled()) { RemoveDir(dir); res.cancelled = true; return res; }
        std::wstring folder = drivers + L"\\" + pkg;
        util::EnsureDir(folder);
        std::wstring out;
        int code = util::RunProcess(L"pnputil.exe /export-driver " + pkg + L" \"" + folder + L"\"", &out, 300000, true);
        if (util::Cancelled()) { RemoveDir(dir); res.cancelled = true; return res; }
        if (code == 0) ++exported;
        else {
            util::Log(util::Format(L"export-driver %s failed (%d): %s", pkg.c_str(), code, out.c_str()));
            if (critical.count(pkg)) ++failedCritical; else ++failedOther;
        }
        ++i;
        if (progress) progress((float)i / (float)packages.size());
    }
    if (failedCritical > 0) { RemoveDir(dir); return res; }

    std::wstring snap;
    for (const auto& d : snapshot)
        snap += Sanitize(d.instanceId) + L"\t" + Sanitize(d.infName) + L"\t" + Sanitize(d.version) + L"\t" + Sanitize(d.name) + L"\t" + Sanitize(d.devClass) + L"\n";
    util::WriteTextFile(dir + L"\\snapshot.tsv", snap);

    if (failedOther > 0) util::Log(util::Format(L"Backup: %d unrelated packages could not be exported", failedOther));
    res.ok = true;
    res.path = dir;
    res.drivers = exported;
    return res;
}

RestorePointResult CreateRestorePoint(const std::wstring& description, std::wstring& error) {
    typedef BOOL(WINAPI * SetRestorePointFn)(PRESTOREPOINTINFOW, PSTATEMGRSTATUS);
    HMODULE mod = LoadLibraryW(L"srclient.dll");
    if (!mod) { error = L"srclient.dll not available"; return RestorePointResult::Failed; }
    SetRestorePointFn fn = (SetRestorePointFn)GetProcAddress(mod, "SRSetRestorePointW");
    if (!fn) { FreeLibrary(mod); error = L"SRSetRestorePointW not available"; return RestorePointResult::Failed; }

    RestorePointResult result = RestorePointResult::Failed;
    {
        FrequencyOverride override_;   // restored when this scope ends, whatever happens
        RESTOREPOINTINFOW info = {};
        info.dwEventType = BEGIN_SYSTEM_CHANGE;
        info.dwRestorePtType = DEVICE_DRIVER_INSTALL;
        info.llSequenceNumber = 0;
        wcsncpy_s(info.szDescription, description.c_str(), _TRUNCATE);
        STATEMGRSTATUS st = {};
        BOOL ok = fn(&info, &st);
        if (ok && st.nStatus == ERROR_SUCCESS) {
            info.dwEventType = END_SYSTEM_CHANGE;
            info.llSequenceNumber = st.llSequenceNumber;
            STATEMGRSTATUS st2 = {};
            fn(&info, &st2);
            result = RestorePointResult::Ok;
        } else {
            error = util::Format(L"SRSetRestorePoint status %lu", st.nStatus);
            util::Log(error);
            result = (st.nStatus == ERROR_SERVICE_DISABLED) ? RestorePointResult::ProtectionOff : RestorePointResult::Failed;
        }
    }
    FreeLibrary(mod);
    return result;
}

bool EnableSystemProtection(std::wstring& log) {
    std::wstring out;
    int code = util::RunProcess(
        L"powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"Enable-ComputerRestore -Drive ($env:SystemDrive + '\\')\"",
        &out, 180000);
    log = out;
    util::Log(util::Format(L"Enable-ComputerRestore exit=%d %s", code, out.c_str()));
    if (code != 0) return false;
    // Give System Restore a usable amount of disk space (best effort; fails harmlessly if already configured).
    wchar_t drv[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"SystemDrive", drv, MAX_PATH);
    if (n > 0) {
        std::wstring d(drv, n);
        util::RunProcess(L"vssadmin.exe resize shadowstorage /for=" + d + L" /on=" + d + L" /maxsize=5%", &out, 60000);
    }
    return true;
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

std::vector<SnapshotEntry> ReadSnapshot(const std::wstring& backupPath) {
    std::vector<SnapshotEntry> out;
    std::wstring text;
    if (!util::ReadTextFile(backupPath + L"\\snapshot.tsv", text)) return out;
    for (auto& line : util::SplitLines(text)) {
        auto f = util::Split(line, L'\t');
        if (f.size() < 4) continue;
        SnapshotEntry e;
        e.instanceId = f[0];
        e.infName = f[1];
        e.version = f[2];
        e.name = f[3];
        if (f.size() > 4) e.devClass = f[4];
        out.push_back(std::move(e));
    }
    return out;
}

bool HasPackageLayout(const std::wstring& backupPath) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((backupPath + L"\\drivers\\oem*.inf").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    FindClose(h);
    return dir;
}

RestoreOutcome RestoreOneDriver(const std::wstring& backupPath, const SnapshotEntry& e, const InstalledDriver* cur, int sharedUse) {
    RestoreOutcome r;
    bool curThirdParty = cur && IsThirdPartyInf(cur->infName);
    bool differs = cur && _wcsicmp(cur->infName.c_str(), e.infName.c_str()) != 0;

    // Case 1: the device used an inbox Windows driver at backup time -> removing the newer package makes Windows fall back to it.
    if (!IsThirdPartyInf(e.infName)) {
        if (!curThirdParty || !differs) { r.ok = true; r.message = L"OK"; return r; }
        if (sharedUse > 1) { r.message = L"package shared with other devices"; return r; }
        std::wstring out;
        int c = util::RunProcess(L"pnputil.exe /delete-driver " + cur->infName + L" /uninstall /force", &out, 300000);
        r.ok = (c == 0 || c == 3010);
        r.reboot = (c == 3010);
        r.message = r.ok ? L"OK" : util::Format(L"pnputil exit %d", c);
        return r;
    }

    // Case 2: restore the backed-up third-party package.
    std::vector<std::wstring> infs;
    FindInfs(backupPath + L"\\drivers\\" + e.infName, infs);
    if (infs.empty()) { r.message = L"package missing in backup"; return r; }
    const std::wstring& inf = infs.front();

    DWORD lastErr = 0;
    bool done = false;
    if (cur) {
        for (const auto& hw : cur->hardwareIds) {
            BOOL reboot = FALSE;
            if (UpdateDriverForPlugAndPlayDevicesW(nullptr, hw.c_str(), inf.c_str(), INSTALLFLAG_FORCE | INSTALLFLAG_NONINTERACTIVE, &reboot)) {
                done = true;
                r.reboot = (reboot != FALSE);
                break;
            }
            lastErr = GetLastError();
        }
    }
    if (!done) {
        // Fallback: remove the newer package (only if no other device uses it), then add the old one.
        if (curThirdParty && differs && sharedUse <= 1)
            util::RunProcess(L"pnputil.exe /delete-driver " + cur->infName + L" /uninstall /force", nullptr, 300000);
        std::wstring out;
        int c = util::RunProcess(L"pnputil.exe /add-driver \"" + inf + L"\" /install", &out, 900000);
        if (c == 0 || c == 3010) { done = true; r.reboot = (c == 3010); }
        else lastErr = (DWORD)c;
    }
    r.ok = done;
    r.message = done ? L"OK" : util::Format(L"error %lu", lastErr);
    util::Log(util::Format(L"Restore driver %s (%s): %s", e.name.c_str(), e.infName.c_str(), r.message.c_str()));
    return r;
}

bool RestoreBackup(const std::wstring& backupPath, const std::vector<InstalledDriver>& current, std::wstring& log) {
    std::map<std::wstring, std::wstring> snapInf;
    for (auto& e : ReadSnapshot(backupPath)) snapInf[e.instanceId] = e.infName;

    std::vector<std::wstring> toDelete;
    for (const auto& d : current) {
        auto it = snapInf.find(d.instanceId);
        if (it == snapInf.end() || !IsThirdPartyInf(d.infName)) continue;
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
    util::Log(util::Format(L"Legacy restore %s: add-driver exit=%d", backupPath.c_str(), code));
    return code == 0 || code == 3010 || code == 259;
}
