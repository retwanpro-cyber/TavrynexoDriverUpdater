#pragma once
#include "engine.h"
#include "settings.h"
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>

enum class Page { Overview = 0, Scan, Backup, Restore, Settings };

// Order must match the IDR_ICON_* resource ids (201 + value).
enum class Ic { Overview, Scan, Backup, Restore, Settings, Display, Audio, Network, Usb, Storage, Input, Chip, Ok, Warn, Shield, Logo, Count_ };

class MainWindow {
public:
    MainWindow(HINSTANCE inst, Engine& engine, Settings& settings);
    bool Create(int nCmdShow);

private:
    using DWFont = Microsoft::WRL::ComPtr<IDWriteTextFormat>;
    template <class T> using CP = Microsoft::WRL::ComPtr<T>;

    enum class Id { None, Nav, Scan, Update, SelAll, SelNone, Row, CreateBackup, OpenBackups, BackupRow, Restore, Lang, SchedToggle, Freq, HourDec, HourInc, OpenWU, OpenData, DevMgr };
    struct Key {
        Id id = Id::None;
        int idx = -1;
        bool operator==(const Key& o) const { return id == o.id && idx == o.idx; }
        bool operator!=(const Key& o) const { return !(*this == o); }
    };
    struct Hit { D2D1_RECT_F r; Key key; };
    struct ScrollRegion { D2D1_RECT_F view; float* offset; float content; };
    enum class Font { Title, H2, Body, BodyB, Small, Tiny, Big, Btn, Nav, Count_ };
    enum class Align { Start, Center, End };
    enum class BtnStyle { Primary, Secondary };

    static LRESULT CALLBACK WndProcStatic(HWND, UINT, WPARAM, LPARAM);
    LRESULT WndProc(HWND, UINT, WPARAM, LPARAM);

    // resources
    bool CreateDeviceIndependent();
    bool EnsureTarget();
    void DiscardTarget();
    void CreateFonts();
    ID2D1Bitmap* IconBitmap(Ic ic, int px);

    // frame
    void Render();
    void DrawAll(AppState& st);
    void DrawSidebar();
    void DrawOverview(AppState& st);
    void DrawScan(AppState& st);
    void DrawBackup(AppState& st);
    void DrawRestore(AppState& st);
    void DrawSettings();
    void DrawBottomBar(AppState& st);
    void DrawRing(float cx, float cy, float r, float w, AppState& st, bool big);
    void DrawBackupRows(AppState& st, D2D1_RECT_F area, bool selectable);

    // primitives (all take LTR layout rects; mirrored for RTL internally)
    D2D1_RECT_F M(const D2D1_RECT_F& r) const;
    float MX(float x) const { return rtl_ ? W_ - x : x; }
    ID2D1SolidColorBrush* Brush(unsigned rgb, float a = 1.0f);
    CP<ID2D1LinearGradientBrush> Grad(const D2D1_RECT_F& ltr, unsigned c1, unsigned c2, bool vertical = false);
    void FillRR(const D2D1_RECT_F& r, float rad, ID2D1Brush* b);
    void Card(const D2D1_RECT_F& r);
    void Text(const std::wstring& s, const D2D1_RECT_F& r, Font f, unsigned rgb, Align a = Align::Start, bool wrap = false);
    void Icon(Ic ic, const D2D1_RECT_F& r);
    void Button(const D2D1_RECT_F& r, const std::wstring& text, Id id, int idx, BtnStyle style, bool enabled = true);
    void Pill(const D2D1_RECT_F& r, const std::wstring& text, bool selected, Id id, int idx);
    void Toggle(const D2D1_RECT_F& r, bool on, Id id);
    void Check(const D2D1_RECT_F& r, bool on);
    void Arc(float cx, float cy, float rad, float startDeg, float sweepDeg, float w, ID2D1Brush* b);
    void PushClip(const D2D1_RECT_F& r);
    void PopClip();
    void AddHit(const D2D1_RECT_F& r, Id id, int idx);
    void Scrollable(const D2D1_RECT_F& view, float* offset, float contentH);

    // input
    Key HitTest(float x, float y) const;
    void OnClick(const Key& k);
    void SetUiMessage(const std::wstring& m, bool err);
    void UpdateTimer();
    void ApplyLanguage();

    HINSTANCE inst_;
    Engine& engine_;
    Settings& settings_;
    HWND hwnd_ = nullptr;

    CP<ID2D1Factory> d2d_;
    CP<IDWriteFactory> dw_;
    CP<IWICImagingFactory> wic_;
    CP<ID2D1HwndRenderTarget> rt_;
    CP<ID2D1SolidColorBrush> solid_;
    CP<ID2D1StrokeStyle> roundCap_;
    CP<IDWriteInlineObject> ellipsis_;
    DWFont fonts_[(int)Font::Count_];
    CP<IWICFormatConverter> iconSrc_[(int)Ic::Count_];
    std::map<unsigned long long, CP<ID2D1Bitmap>> iconCache_;

    float W_ = 1000, H_ = 640;
    UINT dpi_ = 96;
    bool rtl_ = false;
    bool timerOn_ = false;

    Page page_ = Page::Overview;
    std::vector<Hit> hits_;
    std::vector<ScrollRegion> regions_;
    Key hover_, pressed_;
    bool hasClip_ = false;
    D2D1_RECT_F clipR_ = {};
    float scrollScan_ = 0, scrollBackupA_ = 0, scrollBackupB_ = 0, scrollHist_ = 0;
    int selectedBackup_ = -1;
};
