#include "signature.h"
#include <setupapi.h>

SignatureInfo VerifyInf(const std::wstring& infFullPath) {
    SignatureInfo r;
    SP_INF_SIGNER_INFO_W si = {};
    si.cbSize = sizeof(si);
    if (SetupVerifyInfFileW(infFullPath.c_str(), nullptr, &si)) {
        r.valid = true;
        r.signer = si.DigitalSigner;
    } else {
        r.error = GetLastError();
    }
    return r;
}

std::wstring InstalledInfPath(const std::wstring& infName) {
    wchar_t win[MAX_PATH] = {};
    GetWindowsDirectoryW(win, MAX_PATH);
    return std::wstring(win) + L"\\INF\\" + infName;
}

bool IsThirdPartyInf(const std::wstring& infName) {
    return infName.size() > 3 && _wcsnicmp(infName.c_str(), L"oem", 3) == 0;
}
