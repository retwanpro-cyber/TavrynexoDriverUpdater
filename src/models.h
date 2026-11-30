#pragma once
#include "common.h"

// A device with an installed driver, as reported by SetupAPI.
struct InstalledDriver {
    std::wstring name, devClass, manufacturer, provider, version, date, infName, instanceId;
    std::vector<std::wstring> hardwareIds, compatibleIds;
    bool problem = false;          // device has a driver-related problem code
    unsigned problemCode = 0;      // CM_PROB_* (0 = none)
};

// A driver update offered by a driver source (Windows Update, vendor catalog, ...).
struct AvailableUpdate {
    std::wstring id, title, devClass, manufacturer, model, hardwareId, driverDate, provider, source;
    std::wstring matchedDevice, installedVersion, installedDate;
    std::vector<std::wstring> matchedInstanceIds;   // every installed device this update applies to
    double sizeMB = 0;
    bool selected = true;
    bool fixesProblem = false;     // applies to a device that is broken / has no driver
    bool notNewer = false;         // offered driver is not newer than the installed one
};

struct BackupInfo {
    std::wstring path, name, when;
    int drivers = 0;
};

struct HistoryEntry {
    std::wstring when, kind, title, detail, result;
};

// One device -> driver mapping saved inside a backup (snapshot.tsv).
struct SnapshotEntry {
    std::wstring instanceId, infName, version, name, devClass;
};

// A row of the "drivers in backup" list (snapshot entry compared with what is installed now).
struct RestoreItem {
    SnapshotEntry e;
    std::wstring curInf, curVersion;
    bool changed = false;       // current driver differs from the backed-up one
    bool selected = false;
};

struct SchedulerStatus {
    bool exists = false;
    bool enabled = false;
    bool hasRun = false;
    std::wstring next, last;
    long lastResult = 0;
};

// Result of the last unattended (scheduled) run, stored in autorun.ini.
struct AutoRunInfo {
    bool valid = false;
    bool seen = true;
    bool reboot = false;
    int action = 0, found = 0, installed = 0, failed = 0;
    std::wstring time, error;
};
