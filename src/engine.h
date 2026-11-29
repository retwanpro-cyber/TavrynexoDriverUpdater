#pragma once
#include "models.h"
#include "driver_source.h"
#include "settings.h"

enum class Phase { Idle, Scanning, Updating, Working };

struct SystemInfo {
    std::wstring os, computer, cpu, board, ram;
};

// Shared application state. The UI thread reads it under `m`; worker threads write under `m`.
struct AppState {
    std::mutex m;
    Phase phase = Phase::Idle;
    float progress = 0;               // 0..1
    std::wstring status;
    std::vector<InstalledDriver> installed;
    std::vector<AvailableUpdate> updates;
    int totalDevices = 0;
    int outdatedDevices = 0;                 // distinct devices that have at least one pending update
    std::vector<InstalledDriver> problems;   // broken / driver-less devices with no update available
    bool scanned = false;
    std::wstring lastScan;
    std::wstring message;             // last result / error line shown in the UI
    bool messageIsError = false;
    bool rebootRequired = false;
    std::vector<BackupInfo> backups;
    std::vector<HistoryEntry> history;
    SystemInfo sys;
};

class Engine {
public:
    static const UINT kRefreshMsg = WM_APP + 1;

    explicit Engine(const Settings& settings);
    ~Engine();

    void SetNotifyWindow(HWND hwnd) { hwnd_ = hwnd; }
    AppState& State() { return state_; }
    const wchar_t* SourceName() const { return source_->Name(); }

    // Asynchronous jobs (return false if another job is running).
    bool StartScan();
    bool StartUpdate();
    bool StartBackup();
    bool StartRestore(const std::wstring& backupPath);

    // Headless run used by the scheduled task (blocking).
    int RunAuto();

    void ReloadLists();   // backups + history

private:
    bool Launch(std::function<void()> job);
    void Notify();
    void SetStatus(S key, float progress);
    void SetMessage(const std::wstring& msg, bool error);
    void AddHistory(const std::wstring& kind, const std::wstring& title, const std::wstring& detail, const std::wstring& result);

    bool DoScan();
    void DoUpdate();
    void DoBackup();
    void DoRestore(const std::wstring& path);
    bool EnsureSnapshot(std::vector<InstalledDriver>& snapshot);
    void LoadSystemInfo();

    AppState state_;
    std::unique_ptr<IDriverSource> source_;
    HWND hwnd_ = nullptr;
    std::thread worker_;
    std::atomic<bool> busy_{false};
};
