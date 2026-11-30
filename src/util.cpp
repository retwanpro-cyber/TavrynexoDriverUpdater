#include "util.h"
#include <appmodel.h>
#include <shlobj.h>
#include <cstdarg>
#include <cstdio>

namespace util {

std::wstring Widen(const std::string& s, UINT cp) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(cp, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(cp, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

std::string Narrow(const std::wstring& s) {
    if (s.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string r(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &r[0], n, nullptr, nullptr);
    return r;
}

std::wstring Format(const wchar_t* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    va_list ap2;
    va_copy(ap2, ap);
    int n = _vscwprintf(fmt, ap);
    va_end(ap);
    std::wstring s;
    if (n > 0) {
        s.resize((size_t)n + 1);
        _vsnwprintf_s(&s[0], s.size(), _TRUNCATE, fmt, ap2);
        s.resize((size_t)n);
    }
    va_end(ap2);
    return s;
}

bool EnsureDir(const std::wstring& path) {
    int r = SHCreateDirectoryExW(nullptr, path.c_str(), nullptr);
    return r == ERROR_SUCCESS || r == ERROR_ALREADY_EXISTS || r == ERROR_FILE_EXISTS;
}

std::wstring DataDir() {
    wchar_t buf[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"ProgramData", buf, MAX_PATH);
    std::wstring base = n ? std::wstring(buf, n) : L"C:\\ProgramData";
    std::wstring dir = base + L"\\Tavrynexo\\DriverUpdater";
    EnsureDir(dir);
    return dir;
}

std::wstring BackupsDir() {
    std::wstring dir = DataDir() + L"\\Backups";
    EnsureDir(dir);
    return dir;
}

std::wstring ExePath() {
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    return std::wstring(buf, n);
}

bool IsPackaged() {
    UINT32 len = 0;
    return GetCurrentPackageFullName(&len, nullptr) == ERROR_INSUFFICIENT_BUFFER;
}

std::wstring LaunchPath() {
    // The install folder of an MSIX package contains the package version and changes with every update, so a scheduled
    // task must use the app execution alias declared in AppxManifest.xml, which is stable.
    if (IsPackaged()) {
        wchar_t la[MAX_PATH] = {};
        DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", la, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
            std::wstring alias = std::wstring(la, n) + L"\\Microsoft\\WindowsApps\\TavrynexoDriverUpdater.exe";
            if (GetFileAttributesW(alias.c_str()) != INVALID_FILE_ATTRIBUTES) return alias;
        }
    }
    return ExePath();
}

bool IsElevated() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION te = {};
    DWORD len = 0;
    BOOL ok = GetTokenInformation(token, TokenElevation, &te, sizeof(te), &len);
    CloseHandle(token);
    return ok && te.TokenIsElevated;
}

std::atomic<bool>& CancelFlag() {
    static std::atomic<bool> flag{false};
    return flag;
}

int RunProcess(const std::wstring& cmdLine, std::wstring* output, DWORD timeoutMs, bool cancellable) {
    SECURITY_ATTRIBUTES sa = {sizeof(sa), nullptr, TRUE};
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr;
    si.hStdError = wr;
    si.hStdInput = nullptr;

    PROCESS_INFORMATION pi = {};
    std::wstring cmd = cmdLine;   // CreateProcessW may modify the buffer
    BOOL ok = CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(wr);
    if (!ok) {
        CloseHandle(rd);
        Log(Format(L"RunProcess failed to start (%lu): %s", GetLastError(), cmdLine.c_str()));
        return -1;
    }

    std::atomic<bool> finished{false};
    std::thread watcher;
    if (cancellable) {
        HANDLE proc = pi.hProcess;
        watcher = std::thread([&finished, proc]() {
            while (!finished.load()) {
                if (Cancelled()) { TerminateProcess(proc, 1); break; }
                Sleep(100);
            }
        });
    }

    std::string raw;
    char buf[4096];
    DWORD got = 0;
    while (ReadFile(rd, buf, sizeof(buf), &got, nullptr) && got) raw.append(buf, got);
    CloseHandle(rd);

    DWORD wait = WaitForSingleObject(pi.hProcess, timeoutMs);
    DWORD code = (DWORD)-1;
    if (wait == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 1);
    else GetExitCodeProcess(pi.hProcess, &code);
    finished = true;
    if (watcher.joinable()) watcher.join();
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    if (output) *output = Widen(raw, CP_OEMCP);
    return (int)code;
}

std::wstring Now() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    return Format(L"%04d-%02d-%02d %02d:%02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}

std::wstring NowStamp() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    return Format(L"%04d%02d%02d_%02d%02d%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}

std::wstring RegString(HKEY root, const wchar_t* subKey, const wchar_t* name) {
    HKEY k = nullptr;
    if (RegOpenKeyExW(root, subKey, 0, KEY_READ | KEY_WOW64_64KEY, &k) != ERROR_SUCCESS) return L"";
    wchar_t buf[512] = {};
    DWORD size = sizeof(buf) - sizeof(wchar_t), type = 0;
    std::wstring r;
    if (RegQueryValueExW(k, name, nullptr, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS && type == REG_SZ) r = buf;
    RegCloseKey(k);
    return r;
}

bool ReadTextFile(const std::wstring& path, std::wstring& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz = {};
    GetFileSizeEx(h, &sz);
    std::string data((size_t)sz.QuadPart, '\0');
    DWORD got = 0;
    if (sz.QuadPart > 0) ReadFile(h, &data[0], (DWORD)data.size(), &got, nullptr);
    CloseHandle(h);
    data.resize(got);
    if (data.size() >= 3 && (unsigned char)data[0] == 0xEF && (unsigned char)data[1] == 0xBB && (unsigned char)data[2] == 0xBF) data.erase(0, 3);
    out = Widen(data);
    return true;
}

static bool WriteFileImpl(const std::wstring& path, const std::wstring& text, bool append) {
    HANDLE h = CreateFileW(path.c_str(), append ? FILE_APPEND_DATA : GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                           append ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    std::string u = Narrow(text);
    DWORD w = 0;
    BOOL ok = WriteFile(h, u.data(), (DWORD)u.size(), &w, nullptr);
    CloseHandle(h);
    return ok != FALSE;
}
bool AppendTextFile(const std::wstring& path, const std::wstring& text) { return WriteFileImpl(path, text, true); }
bool WriteTextFile(const std::wstring& path, const std::wstring& text) { return WriteFileImpl(path, text, false); }

std::vector<std::wstring> Split(const std::wstring& s, wchar_t sep) {
    std::vector<std::wstring> r;
    size_t start = 0;
    for (;;) {
        size_t p = s.find(sep, start);
        if (p == std::wstring::npos) { r.push_back(s.substr(start)); break; }
        r.push_back(s.substr(start, p - start));
        start = p + 1;
    }
    return r;
}

std::vector<std::wstring> SplitLines(const std::wstring& text) {
    std::vector<std::wstring> r;
    for (auto& l : Split(text, L'\n')) {
        std::wstring line = l;
        while (!line.empty() && (line.back() == L'\r')) line.pop_back();
        if (!line.empty()) r.push_back(line);
    }
    return r;
}

int CompareVersions(const std::wstring& a, const std::wstring& b) {
    auto pa = Split(a, L'.'), pb = Split(b, L'.');
    size_t n = std::max(pa.size(), pb.size());
    for (size_t i = 0; i < n; ++i) {
        long long x = i < pa.size() ? _wtoi64(pa[i].c_str()) : 0;
        long long y = i < pb.size() ? _wtoi64(pb[i].c_str()) : 0;
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

void Log(const std::wstring& line) {
    static std::mutex m;
    std::lock_guard<std::mutex> lock(m);
    AppendTextFile(DataDir() + L"\\app.log", Now() + L"  " + line + L"\r\n");
}

}  // namespace util
