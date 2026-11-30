#include "engine.h"
#include "backup.h"
#include "driver_scanner.h"
#include "signature.h"
#include "i18n.h"
#include "util.h"
#include <objbase.h>
#include <cwctype>
#include <set>

namespace {
std::wstring Clean(std::wstring s) {
    for (auto& c : s) if (c == L'\t' || c == L'\r' || c == L'\n') c = L' ';
    return s;
}
std::wstring UpperCopy(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towupper(c);
    return s;
}
}  // namespace

Engine::Engine(const Settings& settings) {
    std::vector<std::unique_ptr<IDriverSource>> sources;
    sources.push_back(CreateWindowsUpdateSource());
    if (!settings.catalogUrl.empty()) sources.push_back(CreateCatalogSource(settings.catalogUrl));
    source_ = CreateCompositeSource(std::move(sources));
    LoadSystemInfo();
    ReloadLists();
}

Engine::~Engine() {
    if (worker_.joinable()) worker_.join();
}

void Engine::LoadSystemInfo() {
    SystemInfo si;
    const wchar_t* cv = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    std::wstring product = util::RegString(HKEY_LOCAL_MACHINE, cv, L"ProductName");
    std::wstring build = util::RegString(HKEY_LOCAL_MACHINE, cv, L"CurrentBuildNumber");
    std::wstring disp = util::RegString(HKEY_LOCAL_MACHINE, cv, L"DisplayVersion");
    if (_wtoi(build.c_str()) >= 22000) {
        size_t p = product.find(L"Windows 10");
        if (p != std::wstring::npos) product.replace(p, 10, L"Windows 11");
    }
    si.os = product + (disp.empty() ? L"" : L" " + disp) + (build.empty() ? L"" : L" (" + build + L")");

    wchar_t name[MAX_COMPUTERNAME_LENGTH + 1] = {};
    DWORD n = MAX_COMPUTERNAME_LENGTH + 1;
    if (GetComputerNameW(name, &n)) si.computer = name;

    si.cpu = util::RegString(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString");
    while (!si.cpu.empty() && si.cpu.back() == L' ') si.cpu.pop_back();
    size_t lead = si.cpu.find_first_not_of(L' ');
    if (lead != std::wstring::npos && lead > 0) si.cpu.erase(0, lead);

    const wchar_t* bios = L"HARDWARE\\DESCRIPTION\\System\\BIOS";
    std::wstring bm = util::RegString(HKEY_LOCAL_MACHINE, bios, L"BaseBoardManufacturer");
    std::wstring bp = util::RegString(HKEY_LOCAL_MACHINE, bios, L"BaseBoardProduct");
    si.board = bm + (bm.empty() || bp.empty() ? L"" : L" ") + bp;

    MEMORYSTATUSEX ms = {};
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) si.ram = util::Format(L"%.1f GB", (double)ms.ullTotalPhys / (1024.0 * 1024.0 * 1024.0));

    std::lock_guard<std::mutex> lk(state_.m);
    state_.sys = si;
}

void Engine::Notify() {
    if (hwnd_) PostMessageW(hwnd_, kRefreshMsg, 0, 0);
}

void Engine::SetStatus(S key, float progress) {
    {
        std::lock_guard<std::mutex> lk(state_.m);
        state_.status = i18n::Tr(key);
        state_.progress = progress;
    }
    Notify();
}

void Engine::SetMessage(const std::wstring& msg, bool error) {
    {
        std::lock_guard<std::mutex> lk(state_.m);
        state_.message = msg;
        state_.messageIsError = error;
    }
    Notify();
}

void Engine::AddHistory(const std::wstring& kind, const std::wstring& title, const std::wstring& detail, const std::wstring& result) {
    std::wstring line = util::Now() + L"\t" + kind + L"\t" + Clean(title) + L"\t" + Clean(detail) + L"\t" + Clean(result) + L"\r\n";
    util::AppendTextFile(util::DataDir() + L"\\history.tsv", line);
}

void Engine::ReloadLists() {
    std::vector<BackupInfo> backups = ListBackups();
    std::vector<HistoryEntry> hist;
    std::wstring text;
    if (util::ReadTextFile(util::DataDir() + L"\\history.tsv", text)) {
        for (auto& line : util::SplitLines(text)) {
            auto f = util::Split(line, L'\t');
            if (f.size() < 5) continue;
            hist.push_back({f[0], f[1], f[2], f[3], f[4]});
        }
    }
    std::reverse(hist.begin(), hist.end());   // newest first
    if (hist.size() > 200) hist.resize(200);
    std::lock_guard<std::mutex> lk(state_.m);
    state_.backups = std::move(backups);
    state_.history = std::move(hist);
}

bool Engine::Launch(std::function<void()> job) {
    bool expected = false;
    if (!busy_.compare_exchange_strong(expected, true)) return false;
    if (worker_.joinable()) worker_.join();
    worker_ = std::thread([this, job]() {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        try { job(); } catch (...) { util::Log(L"Unhandled exception in worker"); }
        CoUninitialize();
        {
            std::lock_guard<std::mutex> lk(state_.m);
            state_.phase = Phase::Idle;
        }
        busy_ = false;
        Notify();
    });
    return true;
}

bool Engine::StartScan() { return Launch([this] { DoScan(); }); }
bool Engine::StartUpdate() { return Launch([this] { DoUpdate(); }); }
bool Engine::StartBackup() { return Launch([this] { DoBackup(); }); }
bool Engine::StartRestore(const std::wstring& p) { return Launch([this, p] { DoRestore(p); }); }

bool Engine::DoScan() {
    {
        std::lock_guard<std::mutex> lk(state_.m);
        state_.phase = Phase::Scanning;
        state_.message.clear();
        state_.rebootRequired = false;
    }
    SetStatus(S::StReading, 0.02f);

    std::vector<InstalledDriver> installed = ScanInstalledDrivers([this](float p) {
        std::lock_guard<std::mutex> lk(state_.m);
        state_.progress = 0.02f + p * 0.45f;
    });

    SetStatus(S::StSearching, 0.5f);
    std::vector<AvailableUpdate> updates;
    std::wstring err;
    bool ok = source_->Search(installed, updates, err);
    if (!ok) {
        util::Log(L"Search failed: " + err);
        SetMessage(i18n::Tr(S::ErrSearch), true);
        return false;
    }

    // Index every device by all its hardware + compatible ids (upper-case).
    std::vector<std::set<std::wstring>> idSets(installed.size());
    for (size_t i = 0; i < installed.size(); ++i) {
        for (const auto& id : installed[i].hardwareIds) idSets[i].insert(UpperCopy(id));
        for (const auto& id : installed[i].compatibleIds) idSets[i].insert(UpperCopy(id));
    }
    std::map<std::wstring, size_t> byInstance;
    for (size_t i = 0; i < installed.size(); ++i) byInstance[installed[i].instanceId] = i;

    std::set<std::wstring> outdatedInstances;
    int unmatched = 0;
    for (auto& u : updates) {
        // Sources that already matched (catalog) keep their result; otherwise match by hardware id.
        if (u.matchedInstanceIds.empty() && !u.hardwareId.empty()) {
            std::wstring hw = UpperCopy(u.hardwareId);
            for (size_t i = 0; i < installed.size(); ++i)
                if (idSets[i].count(hw)) u.matchedInstanceIds.push_back(installed[i].instanceId);
        }
        if (u.matchedInstanceIds.empty()) {
            ++unmatched;
            continue;
        }
        const InstalledDriver& first = installed[byInstance[u.matchedInstanceIds.front()]];
        if (u.matchedDevice.empty()) {
            u.matchedDevice = first.name;
            u.installedVersion = first.version;
            u.installedDate = first.date;
        }
        for (const auto& inst : u.matchedInstanceIds) {
            outdatedInstances.insert(inst);
            auto it = byInstance.find(inst);
            if (it != byInstance.end() && installed[it->second].problem) u.fixesProblem = true;
        }
        if (!u.installedDate.empty() && !u.driverDate.empty() && u.driverDate <= u.installedDate) u.notNewer = true;
        u.selected = u.fixesProblem || !u.notNewer;
    }
    // Updates that repair broken devices first.
    std::stable_sort(updates.begin(), updates.end(), [](const AvailableUpdate& a, const AvailableUpdate& b) {
        return a.fixesProblem && !b.fixesProblem;
    });

    // Broken devices that no source can fix are listed separately.
    std::vector<InstalledDriver> problems;
    for (const auto& d : installed)
        if (d.problem && !outdatedInstances.count(d.instanceId)) problems.push_back(d);

    {
        std::lock_guard<std::mutex> lk(state_.m);
        state_.totalDevices = (int)installed.size();
        state_.outdatedDevices = (int)outdatedInstances.size() + unmatched;
        state_.problems = std::move(problems);
        state_.installed = std::move(installed);
        state_.updates = std::move(updates);
        state_.scanned = true;
        state_.lastScan = util::Now();
        state_.progress = 1.0f;
        state_.status = i18n::Tr(S::StDone);
    }
    Notify();
    return true;
}

bool Engine::EnsureSnapshot(std::vector<InstalledDriver>& snapshot) {
    {
        std::lock_guard<std::mutex> lk(state_.m);
        snapshot = state_.installed;
    }
    if (snapshot.empty()) snapshot = ScanInstalledDrivers(nullptr);
    return !snapshot.empty();
}

void Engine::DoUpdate() {
    std::vector<AvailableUpdate> chosen;
    {
        std::lock_guard<std::mutex> lk(state_.m);
        state_.phase = Phase::Updating;
        state_.message.clear();
        for (auto& u : state_.updates) if (u.selected) chosen.push_back(u);
    }
    if (chosen.empty()) return;
    if (!util::IsElevated()) { SetMessage(i18n::Tr(S::ErrAdmin), true); return; }

    // 1) mandatory full driver backup
    SetStatus(S::StBackup, 0.02f);
    std::vector<InstalledDriver> snapshot;
    EnsureSnapshot(snapshot);
    std::vector<std::wstring> mustCover;   // devices about to be updated: their current driver package MUST be exported
    for (const auto& u : chosen)
        for (const auto& inst : u.matchedInstanceIds) mustCover.push_back(inst);
    BackupResult br = CreateDriverBackup(snapshot, mustCover, [this](float p) {
        {
            std::lock_guard<std::mutex> lk(state_.m);
            state_.progress = 0.02f + 0.04f * p;   // backup occupies 0.02 .. 0.06 of the bar
        }
        Notify();
    });
    if (!br.ok) {
        AddHistory(L"INSTALL", L"-", L"-", br.cancelled ? L"CANCELLED: backup" : L"FAILED: backup");
        SetMessage(i18n::Tr(S::ErrBackup), true);
        ReloadLists();
        Notify();
        return;
    }
    AddHistory(L"BACKUP", br.path, util::Format(L"%d packages", br.drivers), L"OK");

    // 2) mandatory restore point
    SetStatus(S::StRestorePoint, 0.06f);
    std::wstring rpErr;
    RestorePointResult rp = CreateRestorePoint(L"Tavrynexo Driver Updater", rpErr);
    if (rp == RestorePointResult::ProtectionOff) {
        // System Protection is off: turn it on for the system drive and retry once.
        std::wstring spLog;
        bool enabled = EnableSystemProtection(spLog);
        AddHistory(L"SYSTEM", L"System Protection", L"-", enabled ? L"ENABLED" : L"FAILED: enable");
        if (enabled) {
            rpErr.clear();
            rp = CreateRestorePoint(L"Tavrynexo Driver Updater", rpErr);
        }
    }
    if (rp != RestorePointResult::Ok) {
        AddHistory(L"INSTALL", L"-", L"-", L"FAILED: restore point");
        SetMessage(i18n::Tr(S::ErrRestorePoint), true);
        ReloadLists();
        Notify();
        return;
    }

    std::map<std::wstring, std::wstring> infBefore;   // instanceId -> inf name before the update
    for (const auto& d : snapshot) infBefore[d.instanceId] = d.infName;

    // 3) download + install, one update at a time
    int okCount = 0, failCount = 0;
    bool reboot = false;
    std::vector<AvailableUpdate> installedOk;
    const size_t n = chosen.size();
    for (size_t i = 0; i < n; ++i) {
        const AvailableUpdate& u = chosen[i];
        auto stageCb = [&, i](const IDriverSource::Progress& pr) {
            float base = 0.1f + 0.75f * (float)i / (float)n;
            float span = 0.75f / (float)n;
            bool dl = (pr.stage == IDriverSource::Stage::Downloading);
            float f = std::min(1.0f, std::max(0.0f, pr.fraction));
            {
                std::lock_guard<std::mutex> lk(state_.m);
                state_.status = std::wstring(i18n::Tr(dl ? S::StDownloading : S::StInstalling)) + L" (" + std::to_wstring(i + 1) + L"/" + std::to_wstring(n) + L"): " + u.title;
                // download = first 40% of this update's share of the bar, install = the remaining 60%
                state_.progress = base + span * (dl ? 0.4f * f : 0.4f + 0.6f * f);
            }
            Notify();
        };
        IDriverSource::InstallResult r = source_->Install(u, stageCb);
        std::wstring oldInfo = u.installedVersion.empty() ? L"-" : u.installedVersion;
        AddHistory(L"INSTALL", u.title, oldInfo + L" -> " + u.driverDate + L" [" + u.source + L"]", r.ok ? L"OK" : (L"FAILED: " + r.message));
        if (r.ok) { ++okCount; installedOk.push_back(u); }
        else ++failCount;
        reboot = reboot || r.reboot;
        if (r.cancelled) break;   // cancel flag is global: the remaining updates would only fail immediately
    }

    // 4) independent signature verification of what Windows actually installed; revert anything unsigned.
    if (!installedOk.empty()) {
        SetStatus(S::StVerifying, 0.9f);
        std::vector<InstalledDriver> after = ScanInstalledDrivers(nullptr);
        std::map<std::wstring, const InstalledDriver*> afterBy;
        for (const auto& d : after) afterBy[d.instanceId] = &d;
        std::set<std::wstring> checked;
        for (const auto& u : installedOk) {
            bool bad = false;
            std::wstring signer;
            for (const auto& inst : u.matchedInstanceIds) {
                auto it = afterBy.find(inst);
                if (it == afterBy.end()) continue;
                const std::wstring& inf = it->second->infName;
                if (!IsThirdPartyInf(inf) || inf == infBefore[inst]) continue;   // inbox driver or unchanged
                if (checked.count(inf)) continue;
                checked.insert(inf);
                SignatureInfo sig = VerifyInf(InstalledInfPath(inf));
                if (sig.valid) {
                    signer = sig.signer;
                } else {
                    bad = true;
                    util::RunProcess(L"pnputil.exe /delete-driver " + inf + L" /uninstall /force", nullptr, 300000);
                    util::Log(L"Signature verification failed, reverted: " + inf);
                }
            }
            if (bad) {
                --okCount;
                ++failCount;
                AddHistory(L"VERIFY", u.title, signer, L"FAILED: reverted");
            } else {
                AddHistory(L"VERIFY", u.title, signer.empty() ? L"-" : signer, L"OK");
            }
        }
    }

    {
        std::lock_guard<std::mutex> lk(state_.m);
        std::set<std::wstring> doneIds;
        for (const auto& u : installedOk) doneIds.insert(u.id);
        auto& ups = state_.updates;
        ups.erase(std::remove_if(ups.begin(), ups.end(), [&](const AvailableUpdate& a) { return doneIds.count(a.id) != 0; }), ups.end());
        state_.rebootRequired = reboot;
        state_.progress = 1.0f;
        state_.status = i18n::Tr(S::StDone);
        state_.installed.clear();   // force a fresh snapshot next time
        state_.outdatedDevices = std::max(0, state_.outdatedDevices - okCount);
    }
    SetMessage(util::Format(i18n::Tr(S::ResultFmt), okCount, failCount), failCount > 0 && okCount == 0);
    ReloadLists();
    Notify();
}

void Engine::DoBackup() {
    {
        std::lock_guard<std::mutex> lk(state_.m);
        state_.phase = Phase::Working;
        state_.message.clear();
    }
    SetStatus(S::StBackup, 0.2f);
    std::vector<InstalledDriver> snapshot;
    EnsureSnapshot(snapshot);
    BackupResult br = CreateDriverBackup(snapshot, {}, [this](float p) {
        {
            std::lock_guard<std::mutex> lk(state_.m);
            state_.progress = 0.2f + 0.75f * p;
        }
        Notify();
    });
    if (br.ok) {
        AddHistory(L"BACKUP", br.path, util::Format(L"%d packages", br.drivers), L"OK");
        SetMessage(i18n::Tr(S::BackupDone), false);
    } else {
        SetMessage(i18n::Tr(S::ErrBackup), true);
    }
    {
        std::lock_guard<std::mutex> lk(state_.m);
        state_.progress = 1.0f;
    }
    ReloadLists();
    Notify();
}

void Engine::DoRestore(const std::wstring& path) {
    {
        std::lock_guard<std::mutex> lk(state_.m);
        state_.phase = Phase::Working;
        state_.message.clear();
    }
    if (!util::IsElevated()) { SetMessage(i18n::Tr(S::ErrAdmin), true); return; }
    SetStatus(S::StRestoring, 0.3f);
    std::vector<InstalledDriver> current = ScanInstalledDrivers(nullptr);
    std::wstring log;
    bool ok = RestoreBackup(path, current, log);
    AddHistory(L"RESTORE", path, L"-", ok ? L"OK" : L"FAILED");
    SetMessage(i18n::Tr(ok ? S::RestoreDone : S::ErrBackup), !ok);
    {
        std::lock_guard<std::mutex> lk(state_.m);
        state_.progress = 1.0f;
        state_.installed.clear();
    }
    ReloadLists();
    Notify();
}

int Engine::RunAuto() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    util::Log(L"--auto run started");
    int rc = 0;
    if (!DoScan()) rc = 2;
    else {
        bool any;
        {
            std::lock_guard<std::mutex> lk(state_.m);
            any = !state_.updates.empty();
            for (auto& u : state_.updates) u.selected = true;
        }
        if (any) DoUpdate();
    }
    util::Log(L"--auto run finished");
    CoUninitialize();
    return rc;
}
