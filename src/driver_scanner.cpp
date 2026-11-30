#include "driver_scanner.h"
#include "util.h"
#include <setupapi.h>
#include <cfgmgr32.h>

namespace {

// DEVPKEY_Device_* (defined locally to avoid INITGUID header-order issues).
const GUID kDevPropGuid = {0xa8b865dd, 0x2e3d, 0x4094, {0xad, 0x97, 0xe5, 0x93, 0xa7, 0x0c, 0x75, 0xd6}};
const DEVPROPKEY kDriverDate     = {kDevPropGuid, 2};
const DEVPROPKEY kDriverVersion  = {kDevPropGuid, 3};
const DEVPROPKEY kDriverInfPath  = {kDevPropGuid, 5};
const DEVPROPKEY kDriverProvider = {kDevPropGuid, 9};

std::wstring RegProp(HDEVINFO h, SP_DEVINFO_DATA& d, DWORD prop) {
    DWORD type = 0, need = 0;
    SetupDiGetDeviceRegistryPropertyW(h, &d, prop, &type, nullptr, 0, &need);
    if (!need) return L"";
    std::vector<BYTE> buf(need + 4, 0);
    if (!SetupDiGetDeviceRegistryPropertyW(h, &d, prop, &type, buf.data(), need, nullptr)) return L"";
    return std::wstring((const wchar_t*)buf.data());
}

std::vector<std::wstring> RegPropMulti(HDEVINFO h, SP_DEVINFO_DATA& d, DWORD prop) {
    std::vector<std::wstring> out;
    DWORD type = 0, need = 0;
    SetupDiGetDeviceRegistryPropertyW(h, &d, prop, &type, nullptr, 0, &need);
    if (!need) return out;
    std::vector<BYTE> buf(need + 4, 0);
    if (!SetupDiGetDeviceRegistryPropertyW(h, &d, prop, &type, buf.data(), need, nullptr)) return out;
    const wchar_t* p = (const wchar_t*)buf.data();
    while (*p) {
        out.emplace_back(p);
        p += wcslen(p) + 1;
    }
    return out;
}

std::wstring DevPropString(HDEVINFO h, SP_DEVINFO_DATA& d, const DEVPROPKEY& key) {
    DEVPROPTYPE t = 0;
    DWORD need = 0;
    SetupDiGetDevicePropertyW(h, &d, &key, &t, nullptr, 0, &need, 0);
    if (!need) return L"";
    std::vector<BYTE> buf(need + 4, 0);
    if (!SetupDiGetDevicePropertyW(h, &d, &key, &t, buf.data(), need, nullptr, 0)) return L"";
    return std::wstring((const wchar_t*)buf.data());
}

std::wstring DevPropDate(HDEVINFO h, SP_DEVINFO_DATA& d, const DEVPROPKEY& key) {
    DEVPROPTYPE t = 0;
    FILETIME ft = {};
    if (!SetupDiGetDevicePropertyW(h, &d, &key, &t, (PBYTE)&ft, sizeof(ft), nullptr, 0) || t != DEVPROP_TYPE_FILETIME) return L"";
    SYSTEMTIME st = {};
    if (!FileTimeToSystemTime(&ft, &st)) return L"";
    return util::Format(L"%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
}

}  // namespace

bool IsDriverProblem(unsigned code) {
    switch (code) {
        case 0:    // no problem
        case 21:   // will be removed
        case 22:   // disabled by user
        case 24:   // not present
        case 45:   // not connected
        case 47:   // prepared for safe removal
            return false;
        default:
            return true;
    }
}

std::vector<InstalledDriver> ScanInstalledDrivers(const std::function<void(float)>& progress) {
    std::vector<InstalledDriver> result;
    HDEVINFO h = SetupDiGetClassDevsW(nullptr, nullptr, nullptr, DIGCF_ALLCLASSES | DIGCF_PRESENT);
    if (h == INVALID_HANDLE_VALUE) {
        util::Log(util::Format(L"SetupDiGetClassDevs failed: %lu", GetLastError()));
        return result;
    }

    // First pass: count devices (for progress).
    SP_DEVINFO_DATA d = {};
    d.cbSize = sizeof(d);
    DWORD total = 0;
    while (SetupDiEnumDeviceInfo(h, total, &d)) ++total;

    for (DWORD i = 0; i < total; ++i) {
        if (util::Cancelled()) break;
        d.cbSize = sizeof(d);
        if (!SetupDiEnumDeviceInfo(h, i, &d)) continue;
        if (progress && (i % 8 == 0)) progress(total ? (float)i / (float)total : 1.0f);

        InstalledDriver dr;
        dr.hardwareIds = RegPropMulti(h, d, SPDRP_HARDWAREID);
        dr.compatibleIds = RegPropMulti(h, d, SPDRP_COMPATIBLEIDS);
        dr.version = DevPropString(h, d, kDriverVersion);

        ULONG status = 0, problem = 0;
        if (CM_Get_DevNode_Status(&status, &problem, d.DevInst, 0) == CR_SUCCESS) {
            dr.problemCode = (unsigned)problem;
            dr.problem = IsDriverProblem(dr.problemCode);
        }

        // Keep devices that have a driver, or that are broken / missing one.
        if (dr.hardwareIds.empty() && dr.version.empty()) continue;
        if (dr.version.empty() && !dr.problem) continue;
        if (dr.version.empty() && dr.problem && dr.hardwareIds.empty()) continue;

        dr.name = RegProp(h, d, SPDRP_FRIENDLYNAME);
        if (dr.name.empty()) dr.name = RegProp(h, d, SPDRP_DEVICEDESC);
        dr.devClass = RegProp(h, d, SPDRP_CLASS);
        dr.manufacturer = RegProp(h, d, SPDRP_MFG);
        dr.provider = DevPropString(h, d, kDriverProvider);
        dr.date = DevPropDate(h, d, kDriverDate);
        dr.infName = DevPropString(h, d, kDriverInfPath);

        wchar_t inst[MAX_DEVICE_ID_LEN] = {};
        if (CM_Get_Device_IDW(d.DevInst, inst, MAX_DEVICE_ID_LEN, 0) == CR_SUCCESS) dr.instanceId = inst;

        result.push_back(std::move(dr));
    }
    SetupDiDestroyDeviceInfoList(h);
    if (progress) progress(1.0f);
    util::Log(util::Format(L"Scanned %zu devices", result.size()));
    return result;
}
