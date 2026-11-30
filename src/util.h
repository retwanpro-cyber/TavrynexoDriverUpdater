#pragma once
#include "common.h"

namespace util {
std::wstring Widen(const std::string& s, UINT cp = CP_UTF8);
std::string Narrow(const std::wstring& s);
std::wstring Format(const wchar_t* fmt, ...);

std::wstring DataDir();      // %ProgramData%\Tavrynexo\DriverUpdater
std::wstring BackupsDir();   // DataDir()\Backups
std::wstring ExePath();
bool IsPackaged();           // true when running from an MSIX package (Microsoft Store build)
std::wstring LaunchPath();   // path other processes (Task Scheduler) must use to start this app
bool EnsureDir(const std::wstring& path);
bool IsElevated();

// Runs a command line hidden, optionally capturing stdout+stderr. Returns exit code, or -1 on failure to start.
// If `cancellable`, the process is terminated as soon as the global cancel flag is raised.
int RunProcess(const std::wstring& cmdLine, std::wstring* output = nullptr, DWORD timeoutMs = 900000, bool cancellable = false);

// Global cooperative cancel flag for the running job (set by the UI "Cancel" button).
std::atomic<bool>& CancelFlag();
inline bool Cancelled() { return CancelFlag().load(); }

std::wstring Now();          // yyyy-MM-dd HH:mm:ss
std::wstring NowStamp();     // yyyyMMdd_HHmmss
std::wstring RegString(HKEY root, const wchar_t* subKey, const wchar_t* name);

bool ReadTextFile(const std::wstring& path, std::wstring& out);
bool AppendTextFile(const std::wstring& path, const std::wstring& text);
bool WriteTextFile(const std::wstring& path, const std::wstring& text);
std::vector<std::wstring> SplitLines(const std::wstring& text);
std::vector<std::wstring> Split(const std::wstring& s, wchar_t sep);

// Compares dotted numeric versions ("31.0.15.4633"): <0, 0, >0. Empty counts as 0.
int CompareVersions(const std::wstring& a, const std::wstring& b);

void Log(const std::wstring& line);
}
