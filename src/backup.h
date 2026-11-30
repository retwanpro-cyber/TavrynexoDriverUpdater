#pragma once
#include "models.h"

struct BackupResult {
    bool ok = false;
    bool cancelled = false;
    std::wstring path;
    int drivers = 0;
};

// Exports every third-party driver package used by a present device (one `pnputil /export-driver` per package, so each
// package lives in drivers\oemNN.inf) and stores the device -> driver snapshot. Fails if a package that belongs to one of
// `mustCover` (instance ids about to be updated) cannot be exported.
BackupResult CreateDriverBackup(const std::vector<InstalledDriver>& snapshot, const std::vector<std::wstring>& mustCover,
                                const std::function<void(float)>& progress);

enum class RestorePointResult { Ok, ProtectionOff, Failed };

// Creates a Windows System Restore point. The 24h creation limit is lifted temporarily; the registry value is restored
// afterwards (crash-safe: a marker file lets RecoverRestorePointRegistry() undo it at the next start).
RestorePointResult CreateRestorePoint(const std::wstring& description, std::wstring& error);
void RecoverRestorePointRegistry();

// Turns System Protection on for the system drive (PowerShell Enable-ComputerRestore).
bool EnableSystemProtection(std::wstring& log);

std::vector<BackupInfo> ListBackups();
std::vector<SnapshotEntry> ReadSnapshot(const std::wstring& backupPath);
bool HasPackageLayout(const std::wstring& backupPath);

struct RestoreOutcome {
    bool ok = false;
    bool reboot = false;
    std::wstring message;
};

// Restores ONE device's driver from a backup. `current` = the device as installed now (null if unknown),
// `sharedUse` = number of present devices that currently use the same installed package.
// Order: UpdateDriverForPlugAndPlayDevices(FORCE) (no deletion, works for in-use drivers with a pending restart),
// then pnputil fallback (delete newer package + add old one).
RestoreOutcome RestoreOneDriver(const std::wstring& backupPath, const SnapshotEntry& entry, const InstalledDriver* current, int sharedUse);

// Legacy bulk restore for backups made by v1 (drivers\*.inf /subdirs).
bool RestoreBackup(const std::wstring& backupPath, const std::vector<InstalledDriver>& current, std::wstring& log);
