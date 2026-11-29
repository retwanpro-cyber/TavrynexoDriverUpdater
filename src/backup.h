#pragma once
#include "models.h"

struct BackupResult {
    bool ok = false;
    std::wstring path;
    int drivers = 0;
};

// Exports every third-party driver package (pnputil /export-driver) and stores a snapshot of the current
// device -> driver mapping so the state can be restored later.
BackupResult CreateDriverBackup(const std::vector<InstalledDriver>& snapshot);

// Creates a Windows System Restore point (device driver install). Returns false if System Protection is off.
bool CreateRestorePoint(const std::wstring& description, std::wstring& error);

std::vector<BackupInfo> ListBackups();

// Rolls devices back to the backed-up drivers. `log` receives the pnputil output.
bool RestoreBackup(const std::wstring& backupPath, const std::vector<InstalledDriver>& current, std::wstring& log);
