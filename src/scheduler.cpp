#include "scheduler.h"
#include "util.h"

static const wchar_t* kTask = L"Tavrynexo\\DriverUpdater";

bool ApplySchedule(const Settings& s) {
    std::wstring out;
    if (!s.schedEnabled) {
        util::RunProcess(L"schtasks.exe /Delete /TN \"" + std::wstring(kTask) + L"\" /F", &out, 60000);
        return true;
    }
    const wchar_t* sc = s.schedFreq == 0 ? L"DAILY" : (s.schedFreq == 1 ? L"WEEKLY /D SUN" : L"MONTHLY /D 1");
    std::wstring cmd = L"schtasks.exe /Create /F /TN \"" + std::wstring(kTask) + L"\" /TR \"\\\"" + util::ExePath() +
                       L"\\\" --auto\" /SC " + sc + util::Format(L" /ST %02d:00", s.schedHour) + L" /RL HIGHEST /RU SYSTEM";
    int code = util::RunProcess(cmd, &out, 60000);
    util::Log(util::Format(L"schtasks create exit=%d", code));
    return code == 0;
}
