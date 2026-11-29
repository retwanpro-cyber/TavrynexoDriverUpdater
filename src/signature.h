#pragma once
#include "common.h"

struct SignatureInfo {
    bool valid = false;
    std::wstring signer;      // e.g. "Microsoft Windows Hardware Compatibility Publisher"
    DWORD error = 0;
};

// Independent driver signature verification (SetupAPI: validates the INF against its signed catalog).
SignatureInfo VerifyInf(const std::wstring& infFullPath);

// Full path of an installed driver package INF (e.g. "oem12.inf" -> C:\Windows\INF\oem12.inf).
std::wstring InstalledInfPath(const std::wstring& infName);

// True for third-party packages published as oemNN.inf (inbox drivers are signed by Windows itself).
bool IsThirdPartyInf(const std::wstring& infName);
