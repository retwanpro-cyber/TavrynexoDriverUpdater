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
