#pragma once
#include "models.h"

// Abstraction over where driver updates come from.
// The default implementation uses the Windows Update Agent API. A private
// server (own driver database) can be added later by implementing this interface.
class IDriverSource {
public:
    struct InstallResult {
        bool ok = false;
        bool reboot = false;
        bool cancelled = false;
        std::wstring message;
    };
    enum class Stage { Downloading, Installing };
    // Real progress of the current stage (fraction 0..1, sizes in MB when known).
    struct Progress {
        Stage stage = Stage::Downloading;
        float fraction = 0;
        double doneMB = 0, totalMB = 0;
    };

    virtual ~IDriverSource() = default;
    virtual const wchar_t* Name() const = 0;

    // Finds driver updates applicable to this PC. `installed` is the current device/driver inventory.
    // Must be called from a COM-initialized thread.
    virtual bool Search(const std::vector<InstalledDriver>& installed, std::vector<AvailableUpdate>& out, std::wstring& error) = 0;

    // Downloads and installs one update returned by Search(). Only drivers with a valid signature are accepted.
    virtual InstallResult Install(const AvailableUpdate& update, const std::function<void(const Progress&)>& onProgress) = 0;
};

std::unique_ptr<IDriverSource> CreateWindowsUpdateSource();

// Vendor / own-server catalog (JSON). Every package is checked with SHA-256 and its INF signatures before install.
std::unique_ptr<IDriverSource> CreateCatalogSource(const std::wstring& catalogUrl);

// Merges several sources; Install() is routed to the source that produced the update.
std::unique_ptr<IDriverSource> CreateCompositeSource(std::vector<std::unique_ptr<IDriverSource>> sources);
