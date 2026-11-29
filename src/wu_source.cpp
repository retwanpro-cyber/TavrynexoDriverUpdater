#include "driver_source.h"
#include "util.h"
#include <objbase.h>
#include <oleauto.h>
#include <wuapi.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace {

// Owns a BSTR returned by a COM getter.
struct Bstr {
    BSTR s = nullptr;
    ~Bstr() { if (s) SysFreeString(s); }
    BSTR* put() { if (s) { SysFreeString(s); s = nullptr; } return &s; }
    std::wstring str() const { return s ? std::wstring(s, SysStringLen(s)) : std::wstring(); }
};

// Allocates a BSTR from a wide string for passing as an input argument.
class BstrIn {
public:
    explicit BstrIn(const wchar_t* w) : s_(SysAllocString(w)) {}
    ~BstrIn() { SysFreeString(s_); }
    operator BSTR() const { return s_; }
private:
    BSTR s_;
};

std::wstring HrText(HRESULT hr) { return util::Format(L"0x%08X", (unsigned)hr); }

class WindowsUpdateSource : public IDriverSource {
public:
    const wchar_t* Name() const override { return L"Windows Update"; }

    bool Search(const std::vector<InstalledDriver>&, std::vector<AvailableUpdate>& out, std::wstring& error) override {
        out.clear();
        cache_.clear();
        if (!EnsureSession(error)) return false;

        ComPtr<IUpdateSearcher> searcher;
        HRESULT hr = session_->CreateUpdateSearcher(searcher.GetAddressOf());
        if (FAILED(hr) || !searcher) { error = L"CreateUpdateSearcher " + HrText(hr); return false; }
        searcher->put_Online(VARIANT_TRUE);
        searcher->put_ServerSelection(ssWindowsUpdate);
        ComPtr<IUpdateSearcher2> searcher2;
        if (SUCCEEDED(searcher.As(&searcher2)) && searcher2) searcher2->put_IncludePotentiallySupersededUpdates(VARIANT_TRUE);

        ComPtr<ISearchResult> sr;
        hr = searcher->Search(BstrIn(L"IsInstalled=0 and Type='Driver' and IsHidden=0"), sr.GetAddressOf());
        if (FAILED(hr) || !sr) { error = L"Search " + HrText(hr); util::Log(error); return false; }

        ComPtr<IUpdateCollection> coll;
        sr->get_Updates(coll.GetAddressOf());
        LONG count = 0;
        if (coll) coll->get_Count(&count);

        for (LONG i = 0; i < count; ++i) {
            ComPtr<IUpdate> up;
            if (FAILED(coll->get_Item(i, up.GetAddressOf())) || !up) continue;

            UpdateType type = utSoftware;
            up->get_Type(&type);
            if (type != utDriver) continue;

            ComPtr<IWindowsDriverUpdate> drv;
            if (FAILED(up.As(&drv)) || !drv) continue;

            AvailableUpdate u;
            Bstr b;
            if (SUCCEEDED(up->get_Title(b.put()))) u.title = b.str();

            ComPtr<IUpdateIdentity> ident;
            if (SUCCEEDED(up->get_Identity(ident.GetAddressOf())) && ident && SUCCEEDED(ident->get_UpdateID(b.put()))) u.id = b.str();
            if (u.id.empty()) continue;

            DECIMAL dec = {};
            double bytes = 0;
            if (SUCCEEDED(up->get_MaxDownloadSize(&dec)) && SUCCEEDED(VarR8FromDec(&dec, &bytes))) u.sizeMB = bytes / 1048576.0;

            if (SUCCEEDED(drv->get_DriverClass(b.put()))) u.devClass = b.str();
            if (SUCCEEDED(drv->get_DriverManufacturer(b.put()))) u.manufacturer = b.str();
            if (SUCCEEDED(drv->get_DriverModel(b.put()))) u.model = b.str();
            if (SUCCEEDED(drv->get_DriverProvider(b.put()))) u.provider = b.str();
            if (SUCCEEDED(drv->get_DriverHardwareID(b.put()))) u.hardwareId = b.str();
            DATE dt = 0;
            SYSTEMTIME st = {};
            if (SUCCEEDED(drv->get_DriverVerDate(&dt)) && VariantTimeToSystemTime(dt, &st))
                u.driverDate = util::Format(L"%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);

            cache_[u.id] = up;
            out.push_back(std::move(u));
        }
        util::Log(util::Format(L"Windows Update returned %zu driver updates", out.size()));
        return true;
    }

    InstallResult Install(const AvailableUpdate& u, const std::function<void(Stage)>& onStage) override {
        InstallResult r;
        std::wstring err;
        auto it = cache_.find(u.id);
        if (it == cache_.end() || !EnsureSession(err)) { r.message = L"Update is no longer available. Scan again."; return r; }
        IUpdate* up = it->second.Get();

        // Policy: only genuine driver updates delivered through Windows Update (Microsoft-signed / WHQL).
        UpdateType type = utSoftware;
        up->get_Type(&type);
        ComPtr<IWindowsDriverUpdate> drv;
        if (type != utDriver || FAILED(it->second.As(&drv)) || !drv) { r.message = L"Rejected: not a signed driver update."; return r; }

        VARIANT_BOOL eula = VARIANT_FALSE;
        up->get_EulaAccepted(&eula);
        if (!eula) up->AcceptEula();

        ComPtr<IUpdateCollection> coll;
        HRESULT hr = CoCreateInstance(__uuidof(UpdateCollection), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(coll.GetAddressOf()));
        if (FAILED(hr) || !coll) { r.message = L"UpdateCollection " + HrText(hr); return r; }
        LONG idx = 0;
        coll->Add(up, &idx);

        if (onStage) onStage(Stage::Downloading);
        ComPtr<IUpdateDownloader> dl;
        hr = session_->CreateUpdateDownloader(dl.GetAddressOf());
        if (FAILED(hr) || !dl) { r.message = L"CreateUpdateDownloader " + HrText(hr); return r; }
        dl->put_Updates(coll.Get());
        ComPtr<IDownloadResult> dres;
        hr = dl->Download(dres.GetAddressOf());
        OperationResultCode rc = orcNotStarted;
        if (SUCCEEDED(hr) && dres) dres->get_ResultCode(&rc);
        if (FAILED(hr) || (rc != orcSucceeded && rc != orcSucceededWithErrors)) {
            r.message = L"Download failed " + HrText(hr);
            util::Log(L"Download failed for " + u.title + L" " + HrText(hr));
            return r;
        }

        if (onStage) onStage(Stage::Installing);
        ComPtr<IUpdateInstaller> inst;
        hr = session_->CreateUpdateInstaller(inst.GetAddressOf());
        if (FAILED(hr) || !inst) { r.message = L"CreateUpdateInstaller " + HrText(hr); return r; }
        inst->put_Updates(coll.Get());
        inst->put_AllowSourcePrompts(VARIANT_FALSE);
        ComPtr<IInstallationResult> ires;
        hr = inst->Install(ires.GetAddressOf());
        if (FAILED(hr) || !ires) { r.message = L"Install " + HrText(hr); util::Log(L"Install failed for " + u.title + L" " + HrText(hr)); return r; }

        rc = orcNotStarted;
        ires->get_ResultCode(&rc);
        VARIANT_BOOL reboot = VARIANT_FALSE;
        ires->get_RebootRequired(&reboot);
        LONG ihr = 0;
        ires->get_HResult(&ihr);
        r.reboot = (reboot != VARIANT_FALSE);
        r.ok = (rc == orcSucceeded || rc == orcSucceededWithErrors);
        r.message = r.ok ? L"OK" : (L"Install result " + HrText((HRESULT)ihr));
        util::Log(util::Format(L"Installed '%s': ok=%d reboot=%d result=%d", u.title.c_str(), r.ok ? 1 : 0, r.reboot ? 1 : 0, (int)rc));
        return r;
    }

private:
    bool EnsureSession(std::wstring& err) {
        if (session_) return true;
        HRESULT hr = CoCreateInstance(__uuidof(UpdateSession), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(session_.GetAddressOf()));
        if (FAILED(hr) || !session_) { err = L"UpdateSession " + HrText(hr); util::Log(err); session_.Reset(); return false; }
        session_->put_ClientApplicationID(BstrIn(L"Tavrynexo Driver Updater"));
        return true;
    }

    ComPtr<IUpdateSession> session_;
    std::map<std::wstring, ComPtr<IUpdate>> cache_;
};

}  // namespace

std::unique_ptr<IDriverSource> CreateWindowsUpdateSource() { return std::make_unique<WindowsUpdateSource>(); }
