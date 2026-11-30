#include "scheduler.h"
#include "util.h"
#include <objbase.h>
#include <oleauto.h>
#include <taskschd.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

namespace {

const wchar_t* kTaskName = L"Tavrynexo Driver Updater";

class BstrIn {
public:
    explicit BstrIn(const std::wstring& w) : s_(SysAllocString(w.c_str())) {}
    ~BstrIn() { SysFreeString(s_); }
    operator BSTR() const { return s_; }
private:
    BSTR s_;
};

VARIANT EmptyVar() {
    VARIANT v;
    VariantInit(&v);
    return v;
}

VARIANT StrVar(const std::wstring& s) {
    VARIANT v;
    VariantInit(&v);
    v.vt = VT_BSTR;
    v.bstrVal = SysAllocString(s.c_str());
    return v;
}

std::wstring Hex(HRESULT hr) { return util::Format(L"0x%08X", (unsigned)hr); }

std::wstring CurrentUser() {
    wchar_t dom[256] = {}, usr[256] = {};
    GetEnvironmentVariableW(L"USERDOMAIN", dom, 256);
    GetEnvironmentVariableW(L"USERNAME", usr, 256);
    return std::wstring(dom) + L"\\" + usr;
}

std::wstring DateText(DATE d) {
    if (d < 2.0) return L"";   // 1899-12-30 = "never"
    SYSTEMTIME st = {};
    if (!VariantTimeToSystemTime(d, &st)) return L"";
    return util::Format(L"%04d-%02d-%02d %02d:%02d", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute);
}

bool Connect(ComPtr<ITaskService>& svc, ComPtr<ITaskFolder>& root, std::wstring& error) {
    HRESULT hr = CoCreateInstance(__uuidof(TaskScheduler), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(svc.GetAddressOf()));
    if (FAILED(hr)) { error = Hex(hr); return false; }
    VARIANT a = EmptyVar(), b = EmptyVar(), c = EmptyVar(), d = EmptyVar();
    hr = svc->Connect(a, b, c, d);
    if (FAILED(hr)) { error = Hex(hr); return false; }
    hr = svc->GetFolder(BstrIn(L"\\"), root.GetAddressOf());
    if (FAILED(hr)) { error = Hex(hr); return false; }
    return true;
}

}  // namespace

bool ApplySchedule(const Settings& s, std::wstring& error) {
    ComPtr<ITaskService> svc;
    ComPtr<ITaskFolder> root;
    if (!Connect(svc, root, error)) return false;

    // Remove the v1 task (created with schtasks.exe) if it exists.
    root->DeleteTask(BstrIn(L"\\Tavrynexo\\DriverUpdater"), 0);

    if (!s.schedEnabled) {
        HRESULT hr = root->DeleteTask(BstrIn(kTaskName), 0);
        if (FAILED(hr) && hr != HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)) { error = Hex(hr); return false; }
        return true;
    }

    ComPtr<ITaskDefinition> def;
    HRESULT hr = svc->NewTask(0, def.GetAddressOf());
    if (FAILED(hr)) { error = Hex(hr); return false; }

    ComPtr<IRegistrationInfo> reg;
    if (SUCCEEDED(def->get_RegistrationInfo(reg.GetAddressOf()))) {
        reg->put_Author(BstrIn(L"Tavrynexo"));
        reg->put_Description(BstrIn(L"Scans for driver updates (and installs them if configured). Created by Tavrynexo Driver Updater."));
    }

    ComPtr<IPrincipal> pr;
    if (SUCCEEDED(def->get_Principal(pr.GetAddressOf()))) {
        pr->put_RunLevel(TASK_RUNLEVEL_HIGHEST);
        pr->put_LogonType(TASK_LOGON_INTERACTIVE_TOKEN);
        pr->put_UserId(BstrIn(CurrentUser()));
    }

    ComPtr<ITaskSettings> ts;
    if (SUCCEEDED(def->get_Settings(ts.GetAddressOf()))) {
        ts->put_StartWhenAvailable(VARIANT_TRUE);              // run a missed schedule at the next opportunity
        ts->put_DisallowStartIfOnBatteries(VARIANT_FALSE);
        ts->put_StopIfGoingOnBatteries(VARIANT_FALSE);
        ts->put_RunOnlyIfNetworkAvailable(VARIANT_TRUE);
        ts->put_MultipleInstances(TASK_INSTANCES_IGNORE_NEW);
        ts->put_ExecutionTimeLimit(BstrIn(L"PT3H"));
        ts->put_Enabled(VARIANT_TRUE);
    }

    ComPtr<ITriggerCollection> triggers;
    hr = def->get_Triggers(triggers.GetAddressOf());
    if (FAILED(hr)) { error = Hex(hr); return false; }
    TASK_TRIGGER_TYPE2 type = s.schedFreq == 0 ? TASK_TRIGGER_DAILY : (s.schedFreq == 1 ? TASK_TRIGGER_WEEKLY : TASK_TRIGGER_MONTHLY);
    ComPtr<ITrigger> trig;
    hr = triggers->Create(type, trig.GetAddressOf());
    if (FAILED(hr)) { error = Hex(hr); return false; }
    SYSTEMTIME now = {};
    GetLocalTime(&now);
    trig->put_StartBoundary(BstrIn(util::Format(L"%04d-%02d-%02dT%02d:00:00", now.wYear, now.wMonth, now.wDay, s.schedHour)));
    trig->put_Enabled(VARIANT_TRUE);
    if (type == TASK_TRIGGER_DAILY) {
        ComPtr<IDailyTrigger> t;
        if (SUCCEEDED(trig.As(&t))) t->put_DaysInterval(1);
    } else if (type == TASK_TRIGGER_WEEKLY) {
        ComPtr<IWeeklyTrigger> t;
        if (SUCCEEDED(trig.As(&t))) { t->put_WeeksInterval(1); t->put_DaysOfWeek(1); }   // Sunday
    } else {
        ComPtr<IMonthlyTrigger> t;
        if (SUCCEEDED(trig.As(&t))) { t->put_DaysOfMonth(1); t->put_MonthsOfYear(0xFFF); }   // 1st of every month
    }

    ComPtr<IActionCollection> actions;
    hr = def->get_Actions(actions.GetAddressOf());
    if (FAILED(hr)) { error = Hex(hr); return false; }
    ComPtr<IAction> action;
    hr = actions->Create(TASK_ACTION_EXEC, action.GetAddressOf());
    if (FAILED(hr)) { error = Hex(hr); return false; }
    ComPtr<IExecAction> exec;
    hr = action.As(&exec);
    if (FAILED(hr)) { error = Hex(hr); return false; }
    std::wstring exe = util::LaunchPath();
    exec->put_Path(BstrIn(exe));
    exec->put_Arguments(BstrIn(L"--auto"));
    size_t slash = exe.find_last_of(L'\\');
    if (slash != std::wstring::npos) exec->put_WorkingDirectory(BstrIn(exe.substr(0, slash)));

    ComPtr<IRegisteredTask> registered;
    VARIANT user = StrVar(CurrentUser()), pwd = EmptyVar(), sddl = EmptyVar();
    hr = root->RegisterTaskDefinition(BstrIn(kTaskName), def.Get(), TASK_CREATE_OR_UPDATE, user, pwd, TASK_LOGON_INTERACTIVE_TOKEN, sddl, registered.GetAddressOf());
    VariantClear(&user);
    if (FAILED(hr)) { error = Hex(hr); util::Log(L"RegisterTaskDefinition failed " + error); return false; }
    return true;
}

SchedulerStatus QuerySchedule() {
    SchedulerStatus st;
    ComPtr<ITaskService> svc;
    ComPtr<ITaskFolder> root;
    std::wstring err;
    if (!Connect(svc, root, err)) return st;
    ComPtr<IRegisteredTask> task;
    if (FAILED(root->GetTask(BstrIn(kTaskName), task.GetAddressOf())) || !task) return st;
    st.exists = true;
    VARIANT_BOOL en = VARIANT_FALSE;
    if (SUCCEEDED(task->get_Enabled(&en))) st.enabled = (en != VARIANT_FALSE);
    DATE next = 0, last = 0;
    task->get_NextRunTime(&next);
    task->get_LastRunTime(&last);
    st.next = DateText(next);
    st.last = DateText(last);
    st.hasRun = !st.last.empty();
    LONG res = 0;
    if (SUCCEEDED(task->get_LastTaskResult(&res))) st.lastResult = res;
    return st;
}
