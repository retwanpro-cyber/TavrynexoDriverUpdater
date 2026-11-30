#include "driver_source.h"
#include "json.h"
#include "signature.h"
#include "util.h"
#include <bcrypt.h>
#include <urlmon.h>
#include <wininet.h>
#include <set>

namespace {

struct Entry {
    std::wstring id, title, vendor, devClass, version, date, url, sha256, type;
    std::vector<std::wstring> patterns;   // upper-case hardware-id patterns, trailing '*' = prefix match
    double sizeMB = 0;
};

std::wstring Upper(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towupper(c);
    return s;
}

std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

bool IsHttps(const std::wstring& u) { return u.size() > 8 && _wcsnicmp(u.c_str(), L"https://", 8) == 0; }
bool IsLocal(const std::wstring& u) { return u.size() > 2 && (u[1] == L':' || u.compare(0, 2, L"\\\\") == 0); }

bool Sha256File(const std::wstring& path, std::wstring& hex) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return false;
    DWORD objLen = 0, cb = 0;
    BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen, sizeof(objLen), &cb, 0);
    std::vector<UCHAR> obj(objLen);
    bool ok = BCryptCreateHash(alg, &h, obj.data(), objLen, nullptr, 0, 0) >= 0;
    HANDLE f = ok ? CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr) : INVALID_HANDLE_VALUE;
    if (f == INVALID_HANDLE_VALUE) ok = false;
    if (ok) {
        std::vector<UCHAR> buf(1 << 20);
        DWORD got = 0;
        while (ReadFile(f, buf.data(), (DWORD)buf.size(), &got, nullptr) && got) {
            if (BCryptHashData(h, buf.data(), got, 0) < 0) { ok = false; break; }
        }
        CloseHandle(f);
    }
    UCHAR digest[32] = {};
    if (ok) ok = BCryptFinishHash(h, digest, sizeof(digest), 0) >= 0;
    if (h) BCryptDestroyHash(h);
    BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok) return false;
    hex.clear();
    const wchar_t* d = L"0123456789abcdef";
    for (UCHAR b : digest) { hex.push_back(d[b >> 4]); hex.push_back(d[b & 15]); }
    return true;
}

// Progress + cancel hook for URLDownloadToFile.
class DownloadCallback : public IBindStatusCallback {
public:
    std::function<void(ULONG, ULONG)> onProgress;
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (riid == IID_IUnknown || riid == IID_IBindStatusCallback) { *ppv = static_cast<IBindStatusCallback*>(this); return S_OK; }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return 1; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }
    STDMETHODIMP OnStartBinding(DWORD, IBinding*) override { return S_OK; }
    STDMETHODIMP GetPriority(LONG*) override { return E_NOTIMPL; }
    STDMETHODIMP OnLowResource(DWORD) override { return S_OK; }
    STDMETHODIMP OnProgress(ULONG done, ULONG total, ULONG, LPCWSTR) override {
        if (onProgress) onProgress(done, total);
        return util::Cancelled() ? E_ABORT : S_OK;
    }
    STDMETHODIMP OnStopBinding(HRESULT, LPCWSTR) override { return S_OK; }
    STDMETHODIMP GetBindInfo(DWORD*, BINDINFO*) override { return E_NOTIMPL; }
    STDMETHODIMP OnDataAvailable(DWORD, DWORD, FORMATETC*, STGMEDIUM*) override { return E_NOTIMPL; }
    STDMETHODIMP OnObjectAvailable(REFIID, IUnknown*) override { return E_NOTIMPL; }
};

bool Download(const std::wstring& url, const std::wstring& dest, const std::function<void(ULONG, ULONG)>& onProgress = nullptr) {
    if (IsLocal(url)) return CopyFileW(url.c_str(), dest.c_str(), FALSE) != FALSE;
    if (!IsHttps(url)) return false;   // HTTPS only
    DeleteUrlCacheEntryW(url.c_str());
    DeleteFileW(dest.c_str());
    DownloadCallback cb;
    cb.onProgress = onProgress;
    HRESULT hr = URLDownloadToFileW(nullptr, url.c_str(), dest.c_str(), 0, &cb);
    if (FAILED(hr)) util::Log(util::Format(L"Download failed 0x%08X: %s", (unsigned)hr, url.c_str()));
    return SUCCEEDED(hr);
}

void FindInfs(const std::wstring& dir, std::vector<std::wstring>& out) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        std::wstring name = fd.cFileName;
        if (name == L"." || name == L"..") continue;
        std::wstring full = dir + L"\\" + name;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) FindInfs(full, out);
        } else if (name.size() > 4 && _wcsicmp(name.c_str() + name.size() - 4, L".inf") == 0) {
            out.push_back(full);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

std::wstring SafeName(std::wstring s) {
    for (auto& c : s) if (!iswalnum(c) && c != L'-' && c != L'_' && c != L'.') c = L'_';
    return s;
}

bool Matches(const Entry& e, const InstalledDriver& d) {
    auto test = [&](const std::vector<std::wstring>& ids) {
        for (const auto& raw : ids) {
            std::wstring id = Upper(raw);
            for (const auto& p : e.patterns) {
                if (!p.empty() && p.back() == L'*') {
                    if (id.compare(0, p.size() - 1, p, 0, p.size() - 1) == 0) return true;
                } else if (id == p) return true;
            }
        }
        return false;
    };
    return test(d.hardwareIds) || test(d.compatibleIds);
}

class CatalogSource : public IDriverSource {
public:
    explicit CatalogSource(const std::wstring& url) : url_(url) {}
    const wchar_t* Name() const override { return L"Catalog"; }

    bool Search(const std::vector<InstalledDriver>& installed, std::vector<AvailableUpdate>& out, std::wstring& error) override {
        out.clear();
        entries_.clear();
        std::wstring text;
        std::wstring local = util::DataDir() + L"\\catalog.json";
        if (IsLocal(url_)) {
            if (!util::ReadTextFile(url_, text)) { error = L"Cannot read catalog file"; return false; }
        } else {
            if (!Download(url_, local) || !util::ReadTextFile(local, text)) { error = L"Cannot download catalog (HTTPS required)"; return false; }
        }
        json::Value root;
        if (!json::Parse(text, root)) { error = L"Invalid catalog JSON"; return false; }
        const json::Value* list = root.Get(L"drivers");
        if (!list || list->type != json::Value::Array) { error = L"Catalog has no 'drivers' array"; return false; }

        for (const auto& d : list->arr) {
            Entry e;
            e.id = d.Str(L"id");
            e.title = d.Str(L"title");
            e.vendor = d.Str(L"vendor");
            e.devClass = d.Str(L"class");
            e.version = d.Str(L"version");
            e.date = d.Str(L"date");
            e.url = d.Str(L"url");
            e.sha256 = Lower(d.Str(L"sha256"));
            e.type = Lower(d.Str(L"type", L"zip"));
            e.sizeMB = d.Num(L"size_mb");
            if (const json::Value* hw = d.Get(L"hardware_ids"))
                if (hw->type == json::Value::Array)
                    for (const auto& p : hw->arr) if (p.type == json::Value::String) e.patterns.push_back(Upper(p.s));
            if (e.id.empty() || e.title.empty() || e.url.empty() || e.sha256.size() != 64 || e.patterns.empty()) {
                util::Log(L"Catalog entry skipped (missing id/title/url/sha256/hardware_ids): " + e.id);
                continue;
            }
            if (!IsHttps(e.url) && !IsLocal(e.url)) { util::Log(L"Catalog entry skipped (not HTTPS): " + e.id); continue; }

            AvailableUpdate u;
            for (const auto& inst : installed) {
                if (!Matches(e, inst)) continue;
                if (!inst.version.empty() && util::CompareVersions(e.version, inst.version) <= 0) continue;   // already up to date
                if (u.matchedInstanceIds.empty()) {
                    u.matchedDevice = inst.name;
                    u.installedVersion = inst.version;
                    u.installedDate = inst.date;
                }
                u.matchedInstanceIds.push_back(inst.instanceId);
            }
            if (u.matchedInstanceIds.empty()) continue;
            u.id = L"catalog:" + e.id;
            u.title = e.title;
            u.devClass = e.devClass;
            u.manufacturer = e.vendor;
            u.driverDate = e.date;
            u.provider = e.vendor;
            u.sizeMB = e.sizeMB;
            u.hardwareId = e.patterns.front();
            entries_[u.id] = e;
            out.push_back(std::move(u));
        }
        util::Log(util::Format(L"Catalog returned %zu applicable updates", out.size()));
        return true;
    }

    InstallResult Install(const AvailableUpdate& u, const std::function<void(const Progress&)>& onProgress) override {
        InstallResult r;
        auto it = entries_.find(u.id);
        if (it == entries_.end()) { r.message = L"Update is no longer available. Scan again."; return r; }
        const Entry& e = it->second;

        std::wstring base = util::DataDir() + L"\\Downloads\\" + SafeName(e.id);
        std::wstring extract = base + L"\\x";
        util::EnsureDir(extract);
        std::wstring pkg = base + (e.type == L"cab" ? L"\\package.cab" : L"\\package.zip");

        auto report = [&](Stage st, float f, double done, double total) { if (onProgress) onProgress({st, f, done, total}); };
        report(Stage::Downloading, 0.0f, 0, e.sizeMB);
        bool dlOk = Download(e.url, pkg, [&](ULONG done, ULONG total) {
            float f = total ? (float)done / (float)total : 0.0f;
            double totalMB = total ? total / 1048576.0 : e.sizeMB;
            report(Stage::Downloading, f, done / 1048576.0, totalMB);
        });
        if (util::Cancelled()) { Cleanup(base); r.cancelled = true; r.message = L"Cancelled"; return r; }
        if (!dlOk) { r.message = L"Download failed"; Cleanup(base); return r; }

        std::wstring hash;
        if (!Sha256File(pkg, hash) || hash != e.sha256) {
            r.message = L"Checksum mismatch - package rejected";
            util::Log(L"SHA-256 mismatch for " + e.id + L": " + hash);
            Cleanup(base);
            return r;
        }

        report(Stage::Installing, 0.1f, 0, 0);
        std::wstring out;
        int xc = (e.type == L"cab") ? util::RunProcess(L"expand.exe \"" + pkg + L"\" -F:* \"" + extract + L"\"", &out, 600000, true)
                                    : util::RunProcess(L"tar.exe -xf \"" + pkg + L"\" -C \"" + extract + L"\"", &out, 600000, true);
        if (util::Cancelled()) { Cleanup(base); r.cancelled = true; r.message = L"Cancelled"; return r; }
        if (xc != 0) { r.message = L"Extraction failed"; util::Log(L"extract: " + out); Cleanup(base); return r; }
        report(Stage::Installing, 0.4f, 0, 0);

        std::vector<std::wstring> infs;
        FindInfs(extract, infs);
        if (infs.empty()) { r.message = L"No INF found in package"; Cleanup(base); return r; }

        // Independent signature verification of every INF before anything is installed.
        std::set<std::wstring> signers;
        for (const auto& inf : infs) {
            SignatureInfo si = VerifyInf(inf);
            if (!si.valid) {
                r.message = util::Format(L"Signature check failed (error %lu) - package rejected", si.error);
                util::Log(L"Unsigned/invalid INF: " + inf);
                Cleanup(base);
                return r;
            }
            signers.insert(si.signer);
        }

        report(Stage::Installing, 0.6f, 0, 0);
        int code = util::RunProcess(L"pnputil.exe /add-driver \"" + extract + L"\\*.inf\" /subdirs /install", &out, 1800000);
        util::Log(util::Format(L"pnputil add-driver exit=%d", code));
        Cleanup(base);
        r.ok = (code == 0 || code == 3010);
        r.reboot = (code == 3010);
        r.message = r.ok ? L"OK" : util::Format(L"pnputil exit %d", code);
        return r;
    }

private:
    static void Cleanup(const std::wstring& dir) {
        util::RunProcess(L"cmd.exe /c rd /s /q \"" + dir + L"\"", nullptr, 120000);
    }

    std::wstring url_;
    std::map<std::wstring, Entry> entries_;
};

}  // namespace

std::unique_ptr<IDriverSource> CreateCatalogSource(const std::wstring& catalogUrl) {
    return std::make_unique<CatalogSource>(catalogUrl);
}
