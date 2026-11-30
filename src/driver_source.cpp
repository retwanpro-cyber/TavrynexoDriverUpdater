#include "driver_source.h"
#include "util.h"

namespace {

class CompositeSource : public IDriverSource {
public:
    explicit CompositeSource(std::vector<std::unique_ptr<IDriverSource>> sources) : sources_(std::move(sources)) {
        for (size_t i = 0; i < sources_.size(); ++i) name_ += (i ? L" + " : L"") + std::wstring(sources_[i]->Name());
    }
    const wchar_t* Name() const override { return name_.c_str(); }

    bool Search(const std::vector<InstalledDriver>& installed, std::vector<AvailableUpdate>& out, std::wstring& error) override {
        out.clear();
        bool anyOk = false;
        std::wstring firstErr;
        for (auto& s : sources_) {
            std::vector<AvailableUpdate> part;
            std::wstring err;
            if (s->Search(installed, part, err)) {
                anyOk = true;
                for (auto& u : part) { u.source = s->Name(); out.push_back(std::move(u)); }
            } else {
                util::Log(std::wstring(L"Source failed: ") + s->Name() + L" - " + err);
                if (firstErr.empty()) firstErr = err;
            }
        }
        if (!anyOk) error = firstErr.empty() ? L"No driver source available" : firstErr;
        return anyOk;
    }

    InstallResult Install(const AvailableUpdate& u, const std::function<void(const Progress&)>& onProgress) override {
        for (auto& s : sources_)
            if (u.source == s->Name()) return s->Install(u, onProgress);
        InstallResult r;
        r.message = L"Unknown update source";
        return r;
    }

private:
    std::vector<std::unique_ptr<IDriverSource>> sources_;
    std::wstring name_;
};

}  // namespace

std::unique_ptr<IDriverSource> CreateCompositeSource(std::vector<std::unique_ptr<IDriverSource>> sources) {
    return std::make_unique<CompositeSource>(std::move(sources));
}
