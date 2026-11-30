#include "ui.h"
#include "ui_colors.h"
#include "i18n.h"
#include "scheduler.h"
#include "util.h"
#include "../resources/resource.h"
#include <objbase.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>
#include <cmath>

using Microsoft::WRL::ComPtr;

static const wchar_t* kClassName = L"TavrynexoDriverUpdaterWnd";
static const float kMinW = 960.0f, kMinH = 640.0f;

MainWindow::MainWindow(HINSTANCE inst, Engine& engine, Settings& settings) : inst_(inst), engine_(engine), settings_(settings) {}

// ---------------------------------------------------------------- window ---
bool MainWindow::Create(int nCmdShow) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = WndProcStatic;
    wc.hInstance = inst_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = (HICON)LoadImageW(inst_, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
    wc.hIconSm = (HICON)LoadImageW(inst_, MAKEINTRESOURCEW(IDI_APPICON), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wc.lpszClassName = kClassName;
    if (!RegisterClassExW(&wc)) return false;

    i18n::SetLanguage(settings_.lang);
    rtl_ = i18n::IsRtl();
    if (!CreateDeviceIndependent()) return false;

    UINT dpi = GetDpiForSystem();
    RECT rc = {0, 0, (LONG)MulDiv(1080, dpi, 96), (LONG)MulDiv(700, dpi, 96)};
    AdjustWindowRectExForDpi(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    hwnd_ = CreateWindowExW(0, kClassName, i18n::Tr(S::AppName), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                            rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, inst_, this);
    if (!hwnd_) return false;

    BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark));
    engine_.SetNotifyWindow(hwnd_);
    ShowWindow(hwnd_, nCmdShow);
    UpdateWindow(hwnd_);
    return true;
}

LRESULT CALLBACK MainWindow::WndProcStatic(HWND h, UINT m, WPARAM w, LPARAM l) {
    MainWindow* self = nullptr;
    if (m == WM_NCCREATE) {
        auto cs = (CREATESTRUCTW*)l;
        self = (MainWindow*)cs->lpCreateParams;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)self);
        self->hwnd_ = h;
    } else {
        self = (MainWindow*)GetWindowLongPtrW(h, GWLP_USERDATA);
    }
    return self ? self->WndProc(h, m, w, l) : DefWindowProcW(h, m, w, l);
}

LRESULT MainWindow::WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(h, &ps);
            Render();
            EndPaint(h, &ps);
            return 0;
        }
        case WM_SIZE:
            if (rt_ && w != SIZE_MINIMIZED) rt_->Resize(D2D1::SizeU(LOWORD(l), HIWORD(l)));
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_DPICHANGED: {
            RECT* r = (RECT*)l;
            SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_GETMINMAXINFO: {
            UINT dpi = GetDpiForWindow(h);
            RECT rc = {0, 0, (LONG)MulDiv((int)kMinW, dpi, 96), (LONG)MulDiv((int)kMinH, dpi, 96)};
            AdjustWindowRectExForDpi(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
            ((MINMAXINFO*)l)->ptMinTrackSize = {rc.right - rc.left, rc.bottom - rc.top};
            return 0;
        }
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
            float s = 96.0f / (float)dpi_;
            Key k = HitTest(GET_X_LPARAM(l) * s, GET_Y_LPARAM(l) * s);
            if (k != hover_) { hover_ = k; InvalidateRect(h, nullptr, FALSE); }
            return 0;
        }
        case WM_MOUSELEAVE:
            hover_ = Key();
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(l) == HTCLIENT && hover_.id != Id::None) { SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE; }
            break;
        case WM_LBUTTONDOWN: {
            float s = 96.0f / (float)dpi_;
            pressed_ = HitTest(GET_X_LPARAM(l) * s, GET_Y_LPARAM(l) * s);
            SetCapture(h);
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        case WM_LBUTTONUP: {
            ReleaseCapture();
            float s = 96.0f / (float)dpi_;
            Key k = HitTest(GET_X_LPARAM(l) * s, GET_Y_LPARAM(l) * s);
            Key p = pressed_;
            pressed_ = Key();
            if (k.id != Id::None && k == p) OnClick(k);
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            POINT pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            ScreenToClient(h, &pt);
            float s = 96.0f / (float)dpi_;
            float x = pt.x * s, y = pt.y * s;
            float delta = -(float)GET_WHEEL_DELTA_WPARAM(w) / (float)WHEEL_DELTA * 54.0f;
            for (auto& r : regions_) {
                if (x >= r.view.left && x <= r.view.right && y >= r.view.top && y <= r.view.bottom) {
                    float maxOff = std::max(0.0f, r.content - (r.view.bottom - r.view.top));
                    *r.offset = std::max(0.0f, std::min(maxOff, *r.offset + delta));
                    break;
                }
            }
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        }
        case WM_KEYDOWN:
            if (w == VK_F5) OnClick(Key{Id::Scan, -1});
            return 0;
        case WM_TIMER:
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case Engine::kRefreshMsg:
            UpdateTimer();
            InvalidateRect(h, nullptr, FALSE);
            return 0;
        case WM_CLOSE: {
            bool busy;
            {
                std::lock_guard<std::mutex> lk(engine_.State().m);
                busy = engine_.State().phase != Phase::Idle;
            }
            if (busy) {
                MessageBoxW(h, i18n::Tr(S::OpBusy), i18n::Tr(S::AppName), MB_OK | MB_ICONINFORMATION | (rtl_ ? MB_RTLREADING | MB_RIGHT : 0));
                return 0;
            }
            DestroyWindow(h);
            return 0;
        }
        case WM_DESTROY:
            if (timerOn_) KillTimer(h, 1);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

void MainWindow::UpdateTimer() {
    bool busy;
    {
        std::lock_guard<std::mutex> lk(engine_.State().m);
        busy = engine_.State().phase != Phase::Idle;
    }
    if (busy && !timerOn_) { SetTimer(hwnd_, 1, 16, nullptr); timerOn_ = true; }
    else if (!busy && timerOn_) { KillTimer(hwnd_, 1); timerOn_ = false; }
}

// ------------------------------------------------------------- resources ---
bool MainWindow::CreateDeviceIndependent() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.GetAddressOf()))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw_.GetAddressOf()))) return false;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic_.GetAddressOf())))) return false;

    D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
    d2d_->CreateStrokeStyle(sp, nullptr, 0, roundCap_.GetAddressOf());

    // Decode every PNG resource once (device independent).
    for (int i = 0; i < (int)Ic::Count_; ++i) {
        HRSRC res = FindResourceW(inst_, MAKEINTRESOURCEW(201 + i), RT_RCDATA);
        if (!res) continue;
        HGLOBAL g = LoadResource(inst_, res);
        void* p = g ? LockResource(g) : nullptr;
        DWORD sz = SizeofResource(inst_, res);
        if (!p || !sz) continue;
        ComPtr<IWICStream> stream;
        if (FAILED(wic_->CreateStream(stream.GetAddressOf()))) continue;
        if (FAILED(stream->InitializeFromMemory((BYTE*)p, sz))) continue;
        ComPtr<IWICBitmapDecoder> dec;
        if (FAILED(wic_->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, dec.GetAddressOf()))) continue;
        ComPtr<IWICBitmapFrameDecode> frame;
        if (FAILED(dec->GetFrame(0, frame.GetAddressOf()))) continue;
        ComPtr<IWICFormatConverter> conv;
        if (FAILED(wic_->CreateFormatConverter(conv.GetAddressOf()))) continue;
        if (FAILED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeMedianCut))) continue;
        iconSrc_[i] = conv;
    }
    CreateFonts();
    return true;
}

void MainWindow::CreateFonts() {
    struct Def { float size; DWRITE_FONT_WEIGHT weight; };
    const Def defs[(int)Font::Count_] = {
        {26, DWRITE_FONT_WEIGHT_SEMI_BOLD},  // Title
        {16, DWRITE_FONT_WEIGHT_SEMI_BOLD},  // H2
        {13.5f, DWRITE_FONT_WEIGHT_NORMAL},  // Body
        {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD},  // BodyB
        {12, DWRITE_FONT_WEIGHT_NORMAL},     // Small
        {11, DWRITE_FONT_WEIGHT_NORMAL},     // Tiny
        {40, DWRITE_FONT_WEIGHT_SEMI_BOLD},  // Big
        {13.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD},  // Btn
        {13, DWRITE_FONT_WEIGHT_SEMI_BOLD},  // Nav
    };
    bool rtl = i18n::IsRtl();
    for (int i = 0; i < (int)Font::Count_; ++i) {
        fonts_[i].Reset();
        dw_->CreateTextFormat(L"Segoe UI", nullptr, defs[i].weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, defs[i].size,
                              rtl ? L"ar-sa" : L"en-us", fonts_[i].GetAddressOf());
        if (!fonts_[i]) continue;
        fonts_[i]->SetReadingDirection(rtl ? DWRITE_READING_DIRECTION_RIGHT_TO_LEFT : DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
        fonts_[i]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        ComPtr<IDWriteInlineObject> sign;
        if (SUCCEEDED(dw_->CreateEllipsisTrimmingSign(fonts_[i].Get(), sign.GetAddressOf()))) {
            DWRITE_TRIMMING t = {DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            fonts_[i]->SetTrimming(&t, sign.Get());
        }
    }
}

bool MainWindow::EnsureTarget() {
    if (rt_) return true;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    D2D1_SIZE_U size = D2D1::SizeU(std::max<LONG>(1, rc.right - rc.left), std::max<LONG>(1, rc.bottom - rc.top));
    HRESULT hr = d2d_->CreateHwndRenderTarget(D2D1::RenderTargetProperties(), D2D1::HwndRenderTargetProperties(hwnd_, size), rt_.GetAddressOf());
    if (FAILED(hr)) return false;
    rt_->CreateSolidColorBrush(D2D1::ColorF(0xFFFFFF), solid_.GetAddressOf());
    iconCache_.clear();
    return true;
}

void MainWindow::DiscardTarget() {
    iconCache_.clear();
    solid_.Reset();
    rt_.Reset();
}

ID2D1Bitmap* MainWindow::IconBitmap(Ic ic, int px) {
    if (px < 8) px = 8;
    unsigned long long key = ((unsigned long long)ic << 32) | (unsigned)px;
    auto it = iconCache_.find(key);
    if (it != iconCache_.end()) return it->second.Get();
    IWICFormatConverter* src = iconSrc_[(int)ic].Get();
    if (!src) return nullptr;
    ComPtr<IWICBitmapScaler> scaler;
    if (FAILED(wic_->CreateBitmapScaler(scaler.GetAddressOf()))) return nullptr;
    if (FAILED(scaler->Initialize(src, (UINT)px, (UINT)px, WICBitmapInterpolationModeFant))) return nullptr;
    ComPtr<ID2D1Bitmap> bmp;
    if (FAILED(rt_->CreateBitmapFromWicBitmap(scaler.Get(), nullptr, bmp.GetAddressOf()))) return nullptr;
    iconCache_[key] = bmp;
    return bmp.Get();
}

// ------------------------------------------------------------ primitives ---
D2D1_RECT_F MainWindow::M(const D2D1_RECT_F& r) const {
    if (!rtl_) return r;
    return D2D1::RectF(W_ - r.right, r.top, W_ - r.left, r.bottom);
}

ID2D1SolidColorBrush* MainWindow::Brush(unsigned rgb, float a) {
    solid_->SetColor(D2D1::ColorF(rgb, a));
    return solid_.Get();
}

Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> MainWindow::Grad(const D2D1_RECT_F& ltr, unsigned c1, unsigned c2, bool vertical) {
    D2D1_RECT_F m = M(ltr);
    D2D1_GRADIENT_STOP stops[2] = {{0.0f, D2D1::ColorF(c1)}, {1.0f, D2D1::ColorF(c2)}};
    ComPtr<ID2D1GradientStopCollection> coll;
    rt_->CreateGradientStopCollection(stops, 2, coll.GetAddressOf());
    ComPtr<ID2D1LinearGradientBrush> b;
    D2D1_POINT_2F a = vertical ? D2D1::Point2F(m.left, m.top) : D2D1::Point2F(m.left, m.top);
    D2D1_POINT_2F e = vertical ? D2D1::Point2F(m.left, m.bottom) : D2D1::Point2F(m.right, m.bottom);
    if (coll) rt_->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(a, e), coll.Get(), b.GetAddressOf());
    return b;
}

void MainWindow::FillRR(const D2D1_RECT_F& r, float rad, ID2D1Brush* b) {
    if (!b) return;
    rt_->FillRoundedRectangle(D2D1::RoundedRect(M(r), rad, rad), b);
}

void MainWindow::Card(const D2D1_RECT_F& r) {
    FillRR(r, 12, Brush(ui::kCard));
    rt_->DrawRoundedRectangle(D2D1::RoundedRect(M(r), 12, 12), Brush(ui::kCardBorder), 1.0f);
}

void MainWindow::Text(const std::wstring& s, const D2D1_RECT_F& r, Font f, unsigned rgb, Align a, bool wrap) {
    IDWriteTextFormat* fmt = fonts_[(int)f].Get();
    if (!fmt || s.empty()) return;
    fmt->SetTextAlignment(a == Align::Start ? DWRITE_TEXT_ALIGNMENT_LEADING : (a == Align::End ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_CENTER));
    fmt->SetParagraphAlignment(wrap ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    fmt->SetWordWrapping(wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
    rt_->DrawText(s.c_str(), (UINT32)s.size(), fmt, M(r), Brush(rgb), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void MainWindow::Icon(Ic ic, const D2D1_RECT_F& r) {
    float scale = (float)dpi_ / 96.0f;
    int px = (int)std::lround(std::max(r.right - r.left, r.bottom - r.top) * scale);
    ID2D1Bitmap* bmp = IconBitmap(ic, px);
    if (bmp) rt_->DrawBitmap(bmp, M(r), 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
}

void MainWindow::PushClip(const D2D1_RECT_F& r) {
    rt_->PushAxisAlignedClip(M(r), D2D1_ANTIALIAS_MODE_ALIASED);
    hasClip_ = true;
    clipR_ = r;
}

void MainWindow::PopClip() {
    rt_->PopAxisAlignedClip();
    hasClip_ = false;
}

void MainWindow::AddHit(const D2D1_RECT_F& r, Id id, int idx) {
    D2D1_RECT_F c = r;
    if (hasClip_) {
        c.left = std::max(c.left, clipR_.left);
        c.top = std::max(c.top, clipR_.top);
        c.right = std::min(c.right, clipR_.right);
        c.bottom = std::min(c.bottom, clipR_.bottom);
        if (c.right <= c.left || c.bottom <= c.top) return;
    }
    hits_.push_back({M(c), Key{id, idx}});
}

MainWindow::Key MainWindow::HitTest(float x, float y) const {
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it)
        if (x >= it->r.left && x <= it->r.right && y >= it->r.top && y <= it->r.bottom) return it->key;
    return Key();
}

void MainWindow::Scrollable(const D2D1_RECT_F& view, float* offset, float contentH) {
    float maxOff = std::max(0.0f, contentH - (view.bottom - view.top));
    *offset = std::max(0.0f, std::min(maxOff, *offset));
    regions_.push_back({M(view), offset, contentH});
    // scrollbar
    if (maxOff > 0) {
        float vh = view.bottom - view.top;
        float th = std::max(30.0f, vh * vh / contentH);
        float ty = view.top + (vh - th) * (*offset / maxOff);
        FillRR(D2D1::RectF(view.right - 6, ty, view.right - 2, ty + th), 2, Brush(0x56606F, 0.8f));
    }
}

void MainWindow::Button(const D2D1_RECT_F& r, const std::wstring& text, Id id, int idx, BtnStyle style, bool enabled) {
    Key k{id, idx};
    bool hov = enabled && hover_ == k, prs = enabled && pressed_ == k;
    if (!enabled) {
        FillRR(r, 9, Brush(0x2A2F38));
        Text(text, r, Font::Btn, ui::kMuted, Align::Center);
        return;
    }
    if (style == BtnStyle::Primary) {
        auto g = Grad(r, ui::kAccent, ui::kAccent2);
        FillRR(r, 9, g.Get());
        if (hov) FillRR(r, 9, Brush(0xFFFFFF, 0.12f));
        if (prs) FillRR(r, 9, Brush(0x000000, 0.18f));
    } else {
        FillRR(r, 9, Brush(prs ? 0x262B34 : (hov ? 0x3A4250 : 0x2E343F)));
        rt_->DrawRoundedRectangle(D2D1::RoundedRect(M(r), 9, 9), Brush(0x434B59), 1.0f);
    }
    Text(text, r, Font::Btn, 0xFFFFFF, Align::Center);
    AddHit(r, id, idx);
}

void MainWindow::Pill(const D2D1_RECT_F& r, const std::wstring& text, bool selected, Id id, int idx) {
    Key k{id, idx};
    bool hov = hover_ == k;
    if (selected) {
        auto g = Grad(r, ui::kAccent, ui::kAccent2);
        FillRR(r, (r.bottom - r.top) / 2, g.Get());
    } else {
        FillRR(r, (r.bottom - r.top) / 2, Brush(hov ? 0x3A4250 : 0x2E343F));
    }
    Text(text, r, Font::BodyB, selected ? 0xFFFFFF : ui::kText, Align::Center);
    AddHit(r, id, idx);
}

void MainWindow::Toggle(const D2D1_RECT_F& r, bool on, Id id) {
    float h = r.bottom - r.top;
    if (on) FillRR(r, h / 2, Grad(r, ui::kAccent, ui::kAccent2).Get());
    else FillRR(r, h / 2, Brush(0x3A4250));
    float cx = on ? r.right - h / 2 : r.left + h / 2;
    D2D1_RECT_F knob = D2D1::RectF(cx - h / 2 + 3, r.top + 3, cx + h / 2 - 3, r.bottom - 3);
    FillRR(knob, (h - 6) / 2, Brush(0xFFFFFF));
    AddHit(r, id, -1);
}

void MainWindow::Check(const D2D1_RECT_F& r, bool on) {
    if (on) {
        FillRR(r, 5, Grad(r, ui::kAccent, ui::kAccent2).Get());
        float x = r.left, y = r.top, w = r.right - r.left;
        D2D1_POINT_2F p1 = D2D1::Point2F(MX(x + w * 0.24f), y + w * 0.54f);
        D2D1_POINT_2F p2 = D2D1::Point2F(MX(x + w * 0.43f), y + w * 0.72f);
        D2D1_POINT_2F p3 = D2D1::Point2F(MX(x + w * 0.77f), y + w * 0.30f);
        rt_->DrawLine(p1, p2, Brush(0xFFFFFF), 2.2f, roundCap_.Get());
        rt_->DrawLine(p2, p3, Brush(0xFFFFFF), 2.2f, roundCap_.Get());
    } else {
        rt_->DrawRoundedRectangle(D2D1::RoundedRect(M(r), 5, 5), Brush(0x6A7484), 1.6f);
    }
}

void MainWindow::Arc(float cx, float cy, float rad, float startDeg, float sweepDeg, float w, ID2D1Brush* b) {
    if (!b || sweepDeg <= 0.01f) return;
    if (sweepDeg >= 359.9f) {
        rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rad, rad), b, w);
        return;
    }
    const float kPi = 3.14159265f;
    auto pt = [&](float deg) {
        float a = deg * kPi / 180.0f;
        return D2D1::Point2F(cx + rad * std::sin(a), cy - rad * std::cos(a));
    };
    ComPtr<ID2D1PathGeometry> geo;
    if (FAILED(d2d_->CreatePathGeometry(geo.GetAddressOf()))) return;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(geo->Open(sink.GetAddressOf()))) return;
    sink->BeginFigure(pt(startDeg), D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddArc(D2D1::ArcSegment(pt(startDeg + sweepDeg), D2D1::SizeF(rad, rad), 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE,
                                  sweepDeg > 180.0f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    sink->Close();
    rt_->DrawGeometry(geo.Get(), b, w, roundCap_.Get());
}

// ----------------------------------------------------------------- input ---
void MainWindow::SetUiMessage(const std::wstring& m, bool err) {
    std::lock_guard<std::mutex> lk(engine_.State().m);
    engine_.State().message = m;
    engine_.State().messageIsError = err;
}

void MainWindow::ApplyLanguage() {
    i18n::SetLanguage(settings_.lang);
    rtl_ = i18n::IsRtl();
    CreateFonts();
    SetWindowTextW(hwnd_, i18n::Tr(S::AppName));
}

void MainWindow::OnClick(const Key& k) {
    switch (k.id) {
        case Id::Nav:
            page_ = (Page)k.idx;
            scrollScan_ = scrollBackupA_ = scrollBackupB_ = scrollHist_ = 0;
            if (page_ == Page::Restore || page_ == Page::Backup) engine_.ReloadLists();
            break;
        case Id::Scan:
            if (!engine_.StartScan()) SetUiMessage(i18n::Tr(S::OpBusy), true);
            else page_ = (page_ == Page::Overview) ? Page::Scan : page_;
            UpdateTimer();
            break;
        case Id::Update:
            if (!engine_.StartUpdate()) SetUiMessage(i18n::Tr(S::OpBusy), true);
            UpdateTimer();
            break;
        case Id::SelAll:
        case Id::SelNone: {
            std::lock_guard<std::mutex> lk(engine_.State().m);
            for (auto& u : engine_.State().updates) u.selected = (k.id == Id::SelAll);
            break;
        }
        case Id::Row: {
            std::lock_guard<std::mutex> lk(engine_.State().m);
            auto& ups = engine_.State().updates;
            if (k.idx >= 0 && k.idx < (int)ups.size()) ups[k.idx].selected = !ups[k.idx].selected;
            break;
        }
        case Id::CreateBackup:
            if (!engine_.StartBackup()) SetUiMessage(i18n::Tr(S::OpBusy), true);
            UpdateTimer();
            break;
        case Id::OpenBackups:
            ShellExecuteW(hwnd_, L"open", util::BackupsDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case Id::BackupRow:
            selectedBackup_ = k.idx;
            break;
        case Id::Restore: {
            std::wstring path;
            {
                std::lock_guard<std::mutex> lk(engine_.State().m);
                auto& b = engine_.State().backups;
                if (selectedBackup_ >= 0 && selectedBackup_ < (int)b.size()) path = b[selectedBackup_].path;
            }
            if (path.empty()) { SetUiMessage(i18n::Tr(S::NoSelection), true); break; }
            UINT flags = MB_YESNO | MB_ICONQUESTION | (rtl_ ? (MB_RTLREADING | MB_RIGHT) : 0);
            if (MessageBoxW(hwnd_, i18n::Tr(S::ConfirmRestore), i18n::Tr(S::AppName), flags) == IDYES) {
                if (!engine_.StartRestore(path)) SetUiMessage(i18n::Tr(S::OpBusy), true);
                UpdateTimer();
            }
            break;
        }
        case Id::Lang:
            settings_.lang = (Lang)k.idx;
            settings_.Save();
            ApplyLanguage();
            break;
        case Id::SchedToggle:
        case Id::Freq:
        case Id::HourDec:
        case Id::HourInc: {
            if (k.id == Id::SchedToggle) settings_.schedEnabled = !settings_.schedEnabled;
            if (k.id == Id::Freq) settings_.schedFreq = k.idx;
            if (k.id == Id::HourDec) settings_.schedHour = (settings_.schedHour + 23) % 24;
            if (k.id == Id::HourInc) settings_.schedHour = (settings_.schedHour + 1) % 24;
            settings_.Save();
            Settings copy = settings_;
            std::thread([copy]() {
                // ApplySchedule() uses the Task Scheduler COM API and needs COM on the calling thread.
                bool comOk = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
                std::wstring err;
                if (!ApplySchedule(copy, err)) util::Log(L"ApplySchedule failed: " + err);
                if (comOk) CoUninitialize();
            }).detach();
            break;
        }
        case Id::OpenWU:
            ShellExecuteW(hwnd_, L"open", L"ms-settings:windowsupdate", nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case Id::OpenData:
            ShellExecuteW(hwnd_, L"open", util::DataDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case Id::DevMgr:
            ShellExecuteW(hwnd_, L"open", L"devmgmt.msc", nullptr, nullptr, SW_SHOWNORMAL);
            break;
        default: break;
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// ---------------------------------------------------------------- render ---
void MainWindow::Render() {
    if (!EnsureTarget()) return;
    UINT dpi = GetDpiForWindow(hwnd_);
    if (dpi != dpi_) { dpi_ = dpi; iconCache_.clear(); }
    rt_->SetDpi((FLOAT)dpi_, (FLOAT)dpi_);
    D2D1_SIZE_F sz = rt_->GetSize();
    W_ = sz.width;
    H_ = sz.height;
    rtl_ = i18n::IsRtl();
    hits_.clear();
    regions_.clear();
    hasClip_ = false;

    rt_->BeginDraw();
    rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    rt_->Clear(D2D1::ColorF(ui::kBg));
    {
        std::lock_guard<std::mutex> lk(engine_.State().m);
        DrawAll(engine_.State());
    }
    HRESULT hr = rt_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) DiscardTarget();
}
