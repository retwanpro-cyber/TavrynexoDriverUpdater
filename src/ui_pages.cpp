#include "ui.h"
#include "ui_colors.h"
#include "i18n.h"
#include "util.h"
#include <cmath>

using Microsoft::WRL::ComPtr;
using D2D1::RectF;

namespace {
const float kSideW = 216.0f;

Ic ClassIcon(const std::wstring& cls) {
    std::wstring c = cls;
    for (auto& ch : c) ch = (wchar_t)towlower(ch);
    if (c == L"display" || c == L"monitor") return Ic::Display;
    if (c == L"media" || c == L"audioendpoint" || c == L"sound") return Ic::Audio;
    if (c == L"net" || c == L"bluetooth" || c == L"wlan") return Ic::Network;
    if (c == L"usb" || c == L"usbdevice") return Ic::Usb;
    if (c == L"diskdrive" || c == L"scsiadapter" || c == L"hdc" || c == L"volume" || c == L"storage") return Ic::Storage;
    if (c == L"hidclass" || c == L"mouse" || c == L"keyboard" || c == L"hid") return Ic::Input;
    return Ic::Chip;
}

std::wstring KindLabel(const std::wstring& k) {
    if (k == L"INSTALL") return i18n::Tr(S::KindInstall);
    if (k == L"BACKUP") return i18n::Tr(S::KindBackup);
    if (k == L"RESTORE") return i18n::Tr(S::KindRestore);
    if (k == L"VERIFY") return i18n::Tr(S::KindVerify);
    return k;
}

std::wstring ResultLabel(const std::wstring& r) {
    if (r == L"OK") return i18n::Tr(S::ResOk);
    if (r.compare(0, 6, L"FAILED") == 0) return std::wstring(i18n::Tr(S::ResFailed)) + r.substr(6);
    return r;
}

std::wstring LastSegment(const std::wstring& path) {
    size_t p = path.find_last_of(L"\\/");
    return p == std::wstring::npos ? path : path.substr(p + 1);
}
}  // namespace

void MainWindow::DrawAll(AppState& st) {
    DrawSidebar();
    switch (page_) {
        case Page::Overview: DrawOverview(st); break;
        case Page::Scan: DrawScan(st); break;
        case Page::Backup: DrawBackup(st); break;
        case Page::Restore: DrawRestore(st); break;
        case Page::Settings: DrawSettings(); break;
    }
    DrawBottomBar(st);
}

void MainWindow::DrawSidebar() {
    rt_->FillRectangle(M(RectF(0, 0, kSideW, H_)), Brush(ui::kSide));
    Icon(Ic::Logo, RectF(20, 22, 64, 66));
    Text(L"Tavrynexo", RectF(74, 20, kSideW - 8, 44), Font::H2, ui::kText);
    Text(L"Driver Updater", RectF(74, 42, kSideW - 8, 64), Font::Small, ui::kMuted);

    const S names[5] = {S::NavOverview, S::NavScan, S::NavBackup, S::NavRestore, S::NavSettings};
    const Ic icons[5] = {Ic::Overview, Ic::Scan, Ic::Backup, Ic::Restore, Ic::Settings};
    for (int i = 0; i < 5; ++i) {
        float y = 104.0f + i * 48.0f;
        D2D1_RECT_F r = RectF(12, y, kSideW - 12, y + 42);
        bool sel = (int)page_ == i;
        bool hov = hover_ == Key{Id::Nav, i};
        if (sel) {
            FillRR(r, 10, Brush(0x242B38));
            FillRR(RectF(12, y + 9, 15, y + 33), 2, Grad(RectF(12, y + 9, 15, y + 33), ui::kAccent, ui::kAccent2, true).Get());
        } else if (hov) {
            FillRR(r, 10, Brush(0x1D222A));
        }
        Icon(icons[i], RectF(r.left + 18, y + 10, r.left + 40, y + 32));
        Text(i18n::Tr(names[i]), RectF(r.left + 52, y, r.right - 8, y + 42), Font::Nav, sel ? ui::kText : ui::kMuted);
        AddHit(r, Id::Nav, i);
    }
    Text(std::wstring(i18n::Tr(S::Source)) + L": " + engine_.SourceName(), RectF(20, H_ - 62, kSideW - 12, H_ - 40), Font::Tiny, ui::kMuted);
    Text(L"v1.0.0", RectF(20, H_ - 40, kSideW - 12, H_ - 18), Font::Tiny, 0x5E6878);
}

void MainWindow::DrawRing(float cx, float cy, float r, float w, AppState& st, bool big) {
    float mx = MX(cx);
    float inner = r - w * 1.6f;
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(mx, cy), r, r), Brush(ui::kAccent, 0.06f), w * 2.8f);
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(mx, cy), r, r), Brush(ui::kAccent, 0.10f), w * 1.7f);

    ComPtr<ID2D1GradientStopCollection> sc;
    D2D1_GRADIENT_STOP gs[2] = {{0.0f, D2D1::ColorF(0x2C3648)}, {1.0f, D2D1::ColorF(0x12161C)}};
    rt_->CreateGradientStopCollection(gs, 2, sc.GetAddressOf());
    if (sc) {
        ComPtr<ID2D1RadialGradientBrush> rb;
        rt_->CreateRadialGradientBrush(D2D1::RadialGradientBrushProperties(D2D1::Point2F(mx, cy - inner * 0.3f), D2D1::Point2F(0, 0), inner * 1.3f, inner * 1.3f),
                                       sc.Get(), rb.GetAddressOf());
        if (rb) rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(mx, cy), inner, inner), rb.Get());
    }
    rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(mx, cy), r, r), Brush(ui::kTrack), w);

    bool busy = st.phase != Phase::Idle;
    D2D1_RECT_F numR = big ? RectF(cx - 80, cy - 44, cx + 80, cy + 10) : RectF(cx - 36, cy - 20, cx + 36, cy + 8);
    D2D1_RECT_F lblR = big ? RectF(cx - 80, cy + 10, cx + 80, cy + 34) : RectF(cx - 36, cy + 6, cx + 36, cy + 24);
    Font numFont = big ? Font::Big : Font::H2;

    if (busy) {
        float spin = (float)std::fmod((double)GetTickCount64() * 0.28, 360.0);
        Arc(mx, cy, r, 0, st.progress * 360.0f, w, Brush(ui::kAccent, 0.30f));
        Arc(mx, cy, r, spin, 110, w, Brush(ui::kAccent));
        Arc(mx, cy, r, spin + 180, 60, w, Brush(ui::kAccent2, 0.85f));
        Text(util::Format(L"%d%%", (int)(st.progress * 100.0f)), numR, numFont, ui::kText, Align::Center);
        if (big) Text(i18n::Tr(S::Working), lblR, Font::Small, ui::kMuted, Align::Center);
    } else if (st.scanned) {
        int total = std::max(1, st.totalDevices);
        int out = std::min(total, st.outdatedDevices);
        int prob = std::min(total - out, (int)st.problems.size());
        std::vector<std::pair<float, unsigned>> extra;   // non-green segments: sweep, color
        if (out > 0) extra.push_back({std::max(10.0f, 360.0f * (float)out / (float)total), ui::kRed});
        if (prob > 0) extra.push_back({std::max(10.0f, 360.0f * (float)prob / (float)total), ui::kOrange});
        if (extra.empty()) {
            Arc(mx, cy, r, 0, 360, w, Brush(ui::kGreen));
        } else {
            const float gap = 12.0f;
            float other = 0;
            for (auto& e : extra) other += e.first;
            float green = 360.0f - other - gap * (float)(extra.size() + 1);
            float pos = gap / 2;
            if (green > 1.0f) {
                Arc(mx, cy, r, pos, green, w, Brush(ui::kGreen));
                pos += green + gap;
            }
            for (auto& e : extra) {
                Arc(mx, cy, r, pos, e.first, w, Brush(e.second));
                pos += e.first + gap;
            }
        }
        Text(util::Format(L"%d", st.totalDevices), numR, numFont, ui::kText, Align::Center);
        if (big) Text(i18n::Tr(S::DevicesScanned), lblR, Font::Small, ui::kMuted, Align::Center);
    } else {
        Arc(mx, cy, r, -30, 120, w, Brush(ui::kAccent, 0.9f));
        Arc(mx, cy, r, 110, 80, w, Brush(ui::kAccent2, 0.9f));
        float s = big ? 56.0f : 30.0f;
        Icon(Ic::Shield, RectF(cx - s / 2, cy - s / 2, cx + s / 2, cy + s / 2));
    }
}

void MainWindow::DrawOverview(AppState& st) {
    float x0 = kSideW + 32, x1 = W_ - 32;
    bool busy = st.phase != Phase::Idle;
    Text(i18n::Tr(S::TitleOverview), RectF(x0, 20, x1 - 190, 68), Font::Title, ui::kText);
    Button(RectF(x1 - 170, 24, x1, 64), i18n::Tr(S::ScanNow), Id::Scan, -1, BtnStyle::Primary, !busy);

    D2D1_RECT_F hero = RectF(x0, 84, x1, 404);
    Card(hero);
    float cx = (x0 + x1) / 2, cy = 244;
    DrawRing(cx, cy, 100, 16, st, true);

    int total = st.totalDevices;
    int out = std::min(total, st.outdatedDevices);
    int prob = (int)st.problems.size();
    int ok = std::max(0, total - out - prob);
    std::wstring okNum = st.scanned ? util::Format(L"%d", ok) : L"–";
    std::wstring outNum = st.scanned ? util::Format(L"%d", out) : L"–";
    Text(okNum, RectF(x0 + 24, cy - 40, cx - 140, cy + 2), Font::Title, ui::kGreen, Align::End);
    Text(i18n::Tr(S::UpToDate), RectF(x0 + 24, cy + 2, cx - 140, cy + 28), Font::Small, ui::kMuted, Align::End);
    Text(outNum, RectF(cx + 140, cy - 40, x1 - 24, cy + 2), Font::Title, out > 0 ? ui::kRed : ui::kText, Align::Start);
    Text(i18n::Tr(S::Outdated), RectF(cx + 140, cy + 2, x1 - 24, cy + 28), Font::Small, ui::kMuted, Align::Start);
    if (st.scanned && prob > 0)
        Text(util::Format(L"%d ", prob) + i18n::Tr(S::NeedsAttention), RectF(cx + 140, cy + 32, x1 - 24, cy + 58), Font::Small, ui::kOrange, Align::Start);

    std::wstring last = st.scanned ? std::wstring(i18n::Tr(S::LastScan)) + L": " + st.lastScan : std::wstring(i18n::Tr(S::NeverScanned));
    Text(last, RectF(x0 + 20, 362, x1 - 20, 392), Font::Body, ui::kMuted, Align::Center);

    D2D1_RECT_F sys = RectF(x0, 420, x1, 574);
    Card(sys);
    Text(i18n::Tr(S::SystemInfo), RectF(x0 + 20, 428, x1 - 20, 456), Font::H2, ui::kText);
    float colW = (x1 - x0 - 40) / 2;
    auto kv = [&](const wchar_t* label, const std::wstring& value, float colX, float y) {
        Text(label, RectF(colX, y, colX + 110, y + 30), Font::Small, ui::kMuted);
        Text(value, RectF(colX + 112, y, colX + colW - 12, y + 30), Font::Body, ui::kText);
    };
    float ya = 462;
    kv(i18n::Tr(S::LblOS), st.sys.os, x0 + 20, ya);
    kv(i18n::Tr(S::LblComputer), st.sys.computer, x0 + 20 + colW, ya);
    kv(i18n::Tr(S::LblCpu), st.sys.cpu, x0 + 20, ya + 34);
    kv(i18n::Tr(S::LblBoard), st.sys.board, x0 + 20 + colW, ya + 34);
    kv(i18n::Tr(S::LblRam), st.sys.ram, x0 + 20, ya + 68);
}

void MainWindow::DrawScan(AppState& st) {
    float x0 = kSideW + 32, x1 = W_ - 32;
    bool busy = st.phase != Phase::Idle;
    Text(i18n::Tr(S::TitleScan), RectF(x0, 20, x1 - 190, 68), Font::Title, ui::kText);
    Button(RectF(x1 - 170, 24, x1, 64), i18n::Tr(S::ScanNow), Id::Scan, -1, BtnStyle::Primary, !busy);

    int out = (int)st.updates.size();
    int probN = (int)st.problems.size();
    int selected = 0;
    for (auto& u : st.updates) if (u.selected) ++selected;

    Card(RectF(x0, 84, x1, 224));
    DrawRing(x0 + 90, 154, 48, 9, st, false);
    std::wstring headline, sub;
    unsigned col = ui::kText;
    std::wstring last = std::wstring(i18n::Tr(S::LastScan)) + L": " + st.lastScan;
    if (busy) { headline = i18n::Tr(S::Scanning); sub = st.status; }
    else if (!st.scanned) { headline = i18n::Tr(S::NeverScanned); sub = i18n::Tr(S::ScanFirst); }
    else if (st.outdatedDevices > 0) {
        headline = util::Format(L"%d ", st.outdatedDevices) + i18n::Tr(S::OutdatedFound);
        col = ui::kRed;
        sub = last + (probN > 0 ? util::Format(L"  •  %d ", probN) + i18n::Tr(S::NeedsAttention) : L"");
    } else if (probN > 0) {
        headline = util::Format(L"%d ", probN) + i18n::Tr(S::NeedsAttention);
        col = ui::kOrange;
        sub = last;
    } else { headline = i18n::Tr(S::NothingFound); col = ui::kGreen; sub = last; }
    float textRight = x1 - 270;
    Text(headline, RectF(x0 + 170, 104, textRight, 150), Font::H2, col);
    Text(sub, RectF(x0 + 170, 150, textRight, 180), Font::Small, ui::kMuted);

    Button(RectF(x1 - 252, 98, x1 - 20, 142), i18n::Tr(S::UpdateSelected), Id::Update, -1, BtnStyle::Primary, !busy && selected > 0);
    Button(RectF(x1 - 252, 156, x1 - 136, 194), i18n::Tr(S::SelectAll), Id::SelAll, -1, BtnStyle::Secondary, out > 0 && !busy);
    Button(RectF(x1 - 128, 156, x1 - 20, 194), i18n::Tr(S::SelectNone), Id::SelNone, -1, BtnStyle::Secondary, out > 0 && !busy);

    D2D1_RECT_F list = RectF(x0, 240, x1, H_ - 80);
    Card(list);
    if (out == 0 && probN == 0) {
        float cy = (list.top + list.bottom) / 2;
        Icon(st.scanned ? Ic::Ok : Ic::Scan, RectF((x0 + x1) / 2 - 28, cy - 50, (x0 + x1) / 2 + 28, cy + 6));
        Text(st.scanned ? i18n::Tr(S::NothingFound) : i18n::Tr(S::ScanFirst), RectF(x0 + 20, cy + 12, x1 - 20, cy + 44), Font::Body, ui::kMuted, Align::Center);
        return;
    }
    D2D1_RECT_F view = RectF(x0 + 1, 241, x1 - 1, H_ - 81);
    const float rowH = 64.0f, probH = 60.0f, headH = 52.0f;
    float contentH = rowH * out + (probN ? headH + probH * probN : 0) + 8;
    Scrollable(view, &scrollScan_, contentH);
    PushClip(view);
    for (int i = 0; i < out; ++i) {
        const AvailableUpdate& u = st.updates[i];
        float top = 246 + i * rowH - scrollScan_;
        if (top + rowH < view.top || top > view.bottom) continue;
        D2D1_RECT_F row = RectF(x0 + 8, top, x1 - 14, top + 58);
        if (hover_ == Key{Id::Row, i}) FillRR(row, 10, Brush(0x2B313C));
        Check(RectF(x0 + 22, top + 19, x0 + 42, top + 39), u.selected);
        Icon(ClassIcon(u.devClass), RectF(x0 + 56, top + 11, x0 + 92, top + 47));
        Text(u.title, RectF(x0 + 106, top + 6, x1 - 170, top + 30), Font::BodyB, ui::kText);
        std::wstring s2 = (u.matchedDevice.empty() ? u.manufacturer : u.matchedDevice);
        if (u.matchedInstanceIds.size() > 1) s2 += util::Format(L" (+%d)", (int)u.matchedInstanceIds.size() - 1);
        if (!u.driverDate.empty()) s2 += L"  •  " + std::wstring(i18n::Tr(S::DriverDate)) + L" " + u.driverDate;
        if (!u.installedVersion.empty()) s2 += L"  •  " + std::wstring(i18n::Tr(S::Installed)) + L": " + u.installedVersion;
        if (u.fixesProblem) s2 += L"  •  " + std::wstring(i18n::Tr(S::RepairsDevice));
        else if (u.notNewer) s2 += L"  •  " + std::wstring(i18n::Tr(S::NotNewer));
        Text(s2, RectF(x0 + 106, top + 30, x1 - 170, top + 52), Font::Small, u.fixesProblem ? ui::kOrange : ui::kMuted);
        if (u.sizeMB > 0) Text(util::Format(L"%.1f MB", u.sizeMB), RectF(x1 - 160, top + 6, x1 - 28, top + 30), Font::Small, ui::kMuted, Align::End);
        Text(u.source, RectF(x1 - 160, top + 30, x1 - 28, top + 52), Font::Tiny, ui::kAccent, Align::End);
        AddHit(row, Id::Row, i);
    }
    if (probN > 0) {
        float hy = 246 + out * rowH - scrollScan_;
        Text(i18n::Tr(S::ProblemDevices), RectF(x0 + 24, hy + 8, x1 - 270, hy + 44), Font::H2, ui::kOrange);
        Button(RectF(x1 - 262, hy + 8, x1 - 28, hy + 44), i18n::Tr(S::OpenDevMgr), Id::DevMgr, -1, BtnStyle::Secondary);
        for (int i = 0; i < probN; ++i) {
            const InstalledDriver& d = st.problems[i];
            float top = hy + headH + i * probH;
            if (top + probH < view.top || top > view.bottom) continue;
            Icon(Ic::Warn, RectF(x0 + 30, top + 12, x0 + 62, top + 44));
            Text(d.name, RectF(x0 + 76, top + 4, x1 - 150, top + 30), Font::BodyB, ui::kText);
            std::wstring why = (d.version.empty() || d.problemCode == 28) ? std::wstring(i18n::Tr(S::NoDriverInstalled))
                                                                          : util::Format(i18n::Tr(S::ProblemCodeFmt), (int)d.problemCode);
            Text(d.devClass + L"  •  " + why, RectF(x0 + 76, top + 30, x1 - 150, top + 54), Font::Small, ui::kMuted);
        }
    }
    PopClip();
}

void MainWindow::DrawBackupRows(AppState& st, D2D1_RECT_F area, bool selectable) {
    float* scroll = selectable ? &scrollBackupB_ : &scrollBackupA_;
    int n = (int)st.backups.size();
    if (n == 0) {
        Text(i18n::Tr(S::NoBackups), area, Font::Body, ui::kMuted, Align::Center);
        return;
    }
    const float rowH = 46.0f;
    Scrollable(area, scroll, rowH * n + 4);
    PushClip(area);
    for (int i = 0; i < n; ++i) {
        const BackupInfo& b = st.backups[i];
        float top = area.top + 2 + i * rowH - *scroll;
        if (top + rowH < area.top || top > area.bottom) continue;
        D2D1_RECT_F row = RectF(area.left + 10, top, area.right - 14, top + 42);
        bool sel = selectable && i == selectedBackup_;
        if (sel) {
            FillRR(row, 9, Brush(0x2A3850));
            rt_->DrawRoundedRectangle(D2D1::RoundedRect(M(row), 9, 9), Brush(ui::kAccent, 0.8f), 1.2f);
        } else if (hover_ == Key{Id::BackupRow, i} && selectable) {
            FillRR(row, 9, Brush(0x2B313C));
        }
        float tx = row.left + 14;
        if (selectable) {
            D2D1_POINT_2F c = D2D1::Point2F(MX(row.left + 24), top + 21);
            rt_->DrawEllipse(D2D1::Ellipse(c, 8, 8), Brush(sel ? ui::kAccent : 0x6A7484), 1.6f);
            if (sel) rt_->FillEllipse(D2D1::Ellipse(c, 4, 4), Brush(ui::kAccent));
            tx = row.left + 44;
        }
        Icon(Ic::Backup, RectF(tx, top + 9, tx + 24, top + 33));
        Text(b.when, RectF(tx + 36, top, row.right - 150, top + 42), Font::BodyB, ui::kText);
        Text(util::Format(L"%d ", b.drivers) + i18n::Tr(S::DriversWord), RectF(row.right - 146, top, row.right - 12, top + 42), Font::Small, ui::kMuted, Align::End);
        if (selectable) AddHit(row, Id::BackupRow, i);
    }
    PopClip();
}

void MainWindow::DrawBackup(AppState& st) {
    float x0 = kSideW + 32, x1 = W_ - 32;
    bool busy = st.phase != Phase::Idle;
    Text(i18n::Tr(S::TitleBackup), RectF(x0, 20, x1, 68), Font::Title, ui::kText);

    Card(RectF(x0, 84, x1, 262));
    Icon(Ic::Shield, RectF(x0 + 26, 110, x0 + 122, 206));
    Text(i18n::Tr(S::BackupDesc), RectF(x0 + 146, 104, x1 - 24, 190), Font::Body, ui::kText, Align::Start, true);
    Button(RectF(x0 + 146, 204, x0 + 380, 248), i18n::Tr(S::CreateBackup), Id::CreateBackup, -1, BtnStyle::Primary, !busy);
    Button(RectF(x0 + 392, 204, x0 + 592, 248), i18n::Tr(S::OpenFolder), Id::OpenBackups, -1, BtnStyle::Secondary);

    D2D1_RECT_F list = RectF(x0, 278, x1, H_ - 80);
    Card(list);
    Text(i18n::Tr(S::Backups), RectF(x0 + 20, 286, x1 - 20, 316), Font::H2, ui::kText);
    DrawBackupRows(st, RectF(x0 + 1, 322, x1 - 1, H_ - 82), false);
}

void MainWindow::DrawRestore(AppState& st) {
    float x0 = kSideW + 32, x1 = W_ - 32;
    bool busy = st.phase != Phase::Idle;
    Text(i18n::Tr(S::TitleRestore), RectF(x0, 20, x1, 68), Font::Title, ui::kText);

    Card(RectF(x0, 84, x1, 330));
    Text(i18n::Tr(S::Backups), RectF(x0 + 20, 92, x1 - 300, 126), Font::H2, ui::kText);
    Button(RectF(x1 - 282, 90, x1 - 20, 130), i18n::Tr(S::RestoreSelected), Id::Restore, -1, BtnStyle::Primary, !busy && !st.backups.empty());
    DrawBackupRows(st, RectF(x0 + 1, 138, x1 - 1, 326), true);

    D2D1_RECT_F hist = RectF(x0, 346, x1, H_ - 80);
    Card(hist);
    Text(i18n::Tr(S::History), RectF(x0 + 20, 352, x1 - 20, 384), Font::H2, ui::kText);
    D2D1_RECT_F view = RectF(x0 + 1, 388, x1 - 1, H_ - 82);
    int n = (int)st.history.size();
    if (n == 0) {
        Text(i18n::Tr(S::NoHistory), view, Font::Body, ui::kMuted, Align::Center);
        return;
    }
    const float rowH = 36.0f;
    Scrollable(view, &scrollHist_, rowH * n + 4);
    PushClip(view);
    for (int i = 0; i < n; ++i) {
        const HistoryEntry& h = st.history[i];
        float top = view.top + 2 + i * rowH - scrollHist_;
        if (top + rowH < view.top || top > view.bottom) continue;
        if (i % 2 == 0) FillRR(RectF(x0 + 8, top, x1 - 14, top + 34), 8, Brush(0x282D37));
        bool good = h.result == L"OK";
        unsigned kindCol = h.kind == L"INSTALL" ? ui::kAccent : (h.kind == L"BACKUP" ? ui::kGreen : (h.kind == L"VERIFY" ? ui::kAccent2 : ui::kOrange));
        std::wstring title = (h.kind == L"INSTALL" || h.kind == L"VERIFY") ? h.title : LastSegment(h.title);
        Text(h.when, RectF(x0 + 20, top, x0 + 176, top + 34), Font::Small, ui::kMuted);
        Text(KindLabel(h.kind), RectF(x0 + 184, top, x0 + 262, top + 34), Font::Tiny, kindCol);
        Text(title, RectF(x0 + 270, top, x1 - 190, top + 34), Font::Small, ui::kText);
        Text(ResultLabel(h.result), RectF(x1 - 186, top, x1 - 28, top + 34), Font::Small, good ? ui::kGreen : ui::kRed, Align::End);
    }
    PopClip();
}

void MainWindow::DrawSettings() {
    float x0 = kSideW + 32, x1 = W_ - 32;
    Text(i18n::Tr(S::TitleSettings), RectF(x0, 20, x1, 68), Font::Title, ui::kText);

    // language
    Card(RectF(x0, 84, x1, 190));
    Text(i18n::Tr(S::Language), RectF(x0 + 20, 92, x1 - 20, 122), Font::H2, ui::kText);
    for (int i = 0; i < 4; ++i) {
        float px = x0 + 20 + i * 130.0f;
        Pill(RectF(px, 134, px + 120, 168), i18n::LanguageName((Lang)i), (int)settings_.lang == i, Id::Lang, i);
    }

    // scheduler
    Card(RectF(x0, 206, x1, 402));
    Text(i18n::Tr(S::Scheduler), RectF(x0 + 20, 214, x1 - 20, 244), Font::H2, ui::kText);
    Text(i18n::Tr(S::SchedEnable), RectF(x0 + 20, 254, x1 - 200, 290), Font::Body, ui::kText);
    Toggle(RectF(x1 - 84, 260, x1 - 20, 284), settings_.schedEnabled, Id::SchedToggle);
    Text(i18n::Tr(S::Frequency), RectF(x0 + 20, 304, x0 + 220, 340), Font::Body, ui::kText);
    const S fnames[3] = {S::Daily, S::Weekly, S::Monthly};
    for (int i = 0; i < 3; ++i) {
        float px = x1 - 20 - 3 * 112.0f + i * 112.0f;
        Pill(RectF(px, 306, px + 104, 338), i18n::Tr(fnames[i]), settings_.schedFreq == i, Id::Freq, i);
    }
    Text(i18n::Tr(S::TimeOfDay), RectF(x0 + 20, 354, x0 + 220, 390), Font::Body, ui::kText);
    Button(RectF(x1 - 190, 356, x1 - 150, 390), L"−", Id::HourDec, -1, BtnStyle::Secondary);
    Text(util::Format(L"%02d:00", settings_.schedHour), RectF(x1 - 148, 356, x1 - 66, 390), Font::BodyB, ui::kText, Align::Center);
    Button(RectF(x1 - 62, 356, x1 - 22, 390), L"+", Id::HourInc, -1, BtnStyle::Secondary);

    // links + info
    Card(RectF(x0, 418, x1, 560));
    Button(RectF(x0 + 20, 434, x0 + 260, 474), i18n::Tr(S::OpenWU), Id::OpenWU, -1, BtnStyle::Secondary);
    Button(RectF(x0 + 272, 434, x0 + 512, 474), i18n::Tr(S::OpenData), Id::OpenData, -1, BtnStyle::Secondary);
    Text(std::wstring(i18n::Tr(S::Source)) + L": " + engine_.SourceName(), RectF(x0 + 20, 480, x1 - 20, 500), Font::Small, ui::kMuted);
    Text(std::wstring(i18n::Tr(S::CatalogLabel)) + L": " + (settings_.catalogUrl.empty() ? std::wstring(i18n::Tr(S::NotConfigured)) : settings_.catalogUrl),
         RectF(x0 + 20, 500, x1 - 20, 522), Font::Small, ui::kMuted);
    Text(i18n::Tr(S::SafetyNote), RectF(x0 + 20, 524, x1 - 20, 556), Font::Small, ui::kOrange, Align::Start, true);
}

void MainWindow::DrawBottomBar(AppState& st) {
    float x0 = kSideW + 32, x1 = W_ - 32;
    bool busy = st.phase != Phase::Idle;
    if (!busy && st.message.empty() && !st.rebootRequired) return;
    D2D1_RECT_F bar = RectF(x0, H_ - 70, x1, H_ - 14);
    Card(bar);
    if (busy) {
        Text(st.status, RectF(x0 + 20, H_ - 66, x1 - 20, H_ - 40), Font::Small, ui::kText);
        D2D1_RECT_F track = RectF(x0 + 20, H_ - 32, x1 - 20, H_ - 24);
        FillRR(track, 4, Brush(ui::kTrack));
        float w = (track.right - track.left) * std::max(0.02f, std::min(1.0f, st.progress));
        D2D1_RECT_F fill = RectF(track.left, track.top, track.left + w, track.bottom);
        FillRR(fill, 4, Grad(track, ui::kAccent, ui::kAccent2).Get());
        return;
    }
    bool err = st.messageIsError;
    Icon(err ? Ic::Warn : Ic::Ok, RectF(x0 + 18, H_ - 54, x0 + 42, H_ - 30));
    std::wstring msg = st.message;
    if (st.rebootRequired) msg += (msg.empty() ? L"" : L"  •  ") + std::wstring(i18n::Tr(S::Reboot));
    Text(msg, RectF(x0 + 54, H_ - 70, x1 - 20, H_ - 14), Font::Body, err ? ui::kRed : ui::kText);
}
