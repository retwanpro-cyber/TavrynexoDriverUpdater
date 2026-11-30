#include "settings.h"
#include "util.h"

static std::wstring IniPath() { return util::DataDir() + L"\\settings.ini"; }

void Settings::Load() {
    std::wstring p = IniPath();
    int sys = (int)i18n::DetectSystemLanguage();
    int l = (int)GetPrivateProfileIntW(L"General", L"Language", sys, p.c_str());
    lang = (l >= 0 && l <= 3) ? (Lang)l : Lang::English;
    schedEnabled = GetPrivateProfileIntW(L"Scheduler", L"Enabled", 0, p.c_str()) != 0;
    schedFreq = std::max(0, std::min(2, (int)GetPrivateProfileIntW(L"Scheduler", L"Frequency", 1, p.c_str())));
    schedHour = std::max(0, std::min(23, (int)GetPrivateProfileIntW(L"Scheduler", L"Hour", 3, p.c_str())));
    autoAction = std::max(0, std::min(1, (int)GetPrivateProfileIntW(L"Scheduler", L"Action", 0, p.c_str())));
    wchar_t url[1024] = {};
    GetPrivateProfileStringW(L"Sources", L"CatalogUrl", L"", url, 1024, p.c_str());
    catalogUrl = url;
}

void Settings::Save() const {
    std::wstring p = IniPath();
    WritePrivateProfileStringW(L"General", L"Language", util::Format(L"%d", (int)lang).c_str(), p.c_str());
    WritePrivateProfileStringW(L"Scheduler", L"Enabled", schedEnabled ? L"1" : L"0", p.c_str());
    WritePrivateProfileStringW(L"Scheduler", L"Frequency", util::Format(L"%d", schedFreq).c_str(), p.c_str());
    WritePrivateProfileStringW(L"Scheduler", L"Hour", util::Format(L"%d", schedHour).c_str(), p.c_str());
    WritePrivateProfileStringW(L"Scheduler", L"Action", util::Format(L"%d", autoAction).c_str(), p.c_str());
    WritePrivateProfileStringW(L"Sources", L"CatalogUrl", catalogUrl.c_str(), p.c_str());
}
