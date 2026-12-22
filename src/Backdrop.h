#pragma once
#include "Effects.h"
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <windows.ui.composition.interop.h>
#include <DispatcherQueue.h>
#include <memory>
#pragma comment(lib, "windowsapp.lib")
#pragma comment(lib, "CoreMessaging.lib")

// Qt's own blur extends to the four corners of a layered window even with
// SetWindowRgn. Clip the glass of each capsule and popup independently.
namespace glass {
namespace comp = winrt::Windows::UI::Composition;
using Interop = ABI::Windows::UI::Composition::Desktop::ICompositorDesktopInterop;
using Target = ABI::Windows::UI::Composition::Desktop::IDesktopWindowTarget;

struct Context {
    winrt::Windows::System::DispatcherQueueController queue{nullptr};
    comp::Compositor compositor{nullptr};
    Context() {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
        DispatcherQueueOptions opts{sizeof(opts), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE};
        winrt::check_hresult(CreateDispatcherQueueController(opts,
            reinterpret_cast<PDISPATCHERQUEUECONTROLLER*>(winrt::put_abi(queue))));
        compositor = comp::Compositor();
    }
};

// A single antialiased, closed path. Qt's QSS gradient borders paint the four
// sides separately and introduce seams where the arcs meet the straight runs.
struct Rim {
    comp::ShapeVisual layer{nullptr};
    comp::CompositionRoundedRectangleGeometry path{nullptr};
    comp::CompositionSpriteShape stroke{nullptr};
    comp::CompositionLinearGradientBrush gradient{nullptr};
    comp::ShapeVisual underlay{nullptr};
    comp::CompositionRoundedRectangleGeometry edgePath{nullptr};
    comp::CompositionSpriteShape edgeBlur{nullptr};
    void init(const comp::Compositor& c) {
        layer = c.CreateShapeVisual();
        path = c.CreateRoundedRectangleGeometry();
        stroke = c.CreateSpriteShape(path);
        gradient = c.CreateLinearGradientBrush();
        gradient.MappingMode(comp::CompositionMappingMode::Absolute);
        auto add = [&](float pos, unsigned char a, unsigned char v) {
            gradient.ColorStops().Append(c.CreateColorGradientStop(pos, {a, v, v, v}));
        };
        // The calendar's seven stops and one-DIP contour are shared by every surface.
        add(0,0x69,0xe0); add(.1f,0x70,0x70); add(.25f,0x70,0x50);
        add(.5f,0x70,0x29); add(.75f,0x70,0x50); add(.9f,0x70,0x70); add(1,0x65,0xd0);
        // Every surface has a separate, untinted frosted edge beneath its fill.
        try {
            edgePath = c.CreateRoundedRectangleGeometry();
            edgeBlur = c.CreateSpriteShape(edgePath);
            edgeBlur.StrokeBrush(MakeFrostedBrush(c, c.CreateBackdropBrush(), 25.f, 1.f));
            underlay = c.CreateShapeVisual();
            underlay.Shapes().Append(edgeBlur);
        } catch (const winrt::hresult_error&) {
            underlay = nullptr;
        }
        stroke.StrokeBrush(gradient);
        layer.Shapes().Append(stroke);
    }
    void resize(float width, float height, float radius, float dpi) {
        float half = dpi * .5f;
        layer.Size({width, height});
        // Inset the centreline by half a stroke for smooth arcs.
        path.Offset({half, half});
        path.Size({width - dpi, height - dpi});
        path.CornerRadius({radius - half, radius - half});
        stroke.StrokeThickness(dpi);
        gradient.StartPoint({0, half});
        gradient.EndPoint({0, height - half});
        if (underlay) {
            const float edge = std::min(3.f * dpi, radius * .5f);
            underlay.Size(layer.Size());
            edgePath.Offset({edge, edge});
            edgePath.Size({width - 2 * edge, height - 2 * edge});
            edgePath.CornerRadius({radius - edge, radius - edge});
            edgeBlur.StrokeThickness(2 * edge);
        }
    }
};

struct Surface {
    HWND hwnd = nullptr;
    comp::Desktop::DesktopWindowTarget target{nullptr};
    comp::SpriteVisual visual{nullptr};
    comp::SpriteVisual tint{nullptr};
    comp::ContainerVisual root{nullptr};
    comp::CompositionRoundedRectangleGeometry shape{nullptr};
    Rim rim;
    RECT last{};
    Surface() = default;
    Surface(const Surface&) = delete;
    ~Surface() {
        target = nullptr;
        if (hwnd) DestroyWindow(hwnd);
    }
    void init() {
        static Context ctx;
        auto& c = ctx.compositor;
        hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_TOPMOST |
            WS_EX_NOREDIRECTIONBITMAP, L"Static", L"", WS_POPUP, 0, 0, 0, 0, nullptr,
            nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!hwnd) winrt::throw_last_error();
        winrt::check_hresult(c.as<Interop>()->CreateDesktopWindowTarget(
            hwnd, FALSE, reinterpret_cast<Target**>(winrt::put_abi(target))));
        visual = c.CreateSpriteVisual();
        // Windhawk LiquidGlass2: sample the backdrop before any system acrylic,
        // then apply Gaussian blur and a Rec.709 saturation matrix.
        try {
            visual.Brush(MakeFrostedBrush(c, c.CreateBackdropBrush(),
                3.f, 1.2f));
        } catch (const winrt::hresult_error&) {
            BOOL yes = TRUE;
            DwmSetWindowAttribute(hwnd, DWMWA_USE_HOSTBACKDROPBRUSH, &yes, sizeof(yes));
            visual.Brush(c.CreateHostBackdropBrush());
        }
        shape = c.CreateRoundedRectangleGeometry();
        visual.Clip(c.CreateGeometricClip(shape));
        root = c.CreateContainerVisual();
        tint = c.CreateSpriteVisual();
        // Qt retains 3/255 alpha for hit testing in gaps between glyphs.
        using Color = winrt::Windows::UI::Color;
        constexpr Color dye{17,9,9,9};
        tint.Brush(c.CreateColorBrush(dye));
        visual.Children().InsertAtTop(tint);
        root.Children().InsertAtBottom(visual);
        // The stroke sits beside the clipped fill so its edge is antialiased once.
        rim.init(c);
        if (rim.underlay) root.Children().InsertAtBottom(rim.underlay);
        root.Children().InsertAtTop(rim.layer);
        target.Root(root);
    }
    void place(HWND bar, const RECT& rect, bool raise, float cornerDip = 0) {
        int width = rect.right - rect.left, height = rect.bottom - rect.top;
        if (width < 2 || height < 2) return;
        if (!hwnd) init();
        bool floating = (GetWindowLongPtrW(bar, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
        bool mismatch = floating != ((GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0);
        // Focus changes can put another app between the labels and the glass
        // even when both windows are still in the same band at the same size.
        bool detached = GetWindow(bar, GW_HWNDNEXT) != hwnd;
        if (!EqualRect(&last, &rect)) {
            float dpi = GetDpiForWindow(bar) / 96.f;
            float radius = .5f * std::min(width, height);
            if (cornerDip) radius = std::min(radius, cornerDip * dpi);
            shape.Size({float(width), float(height)});
            shape.CornerRadius({radius, radius});
            visual.Size({float(width), float(height)});
            tint.Size(visual.Size());
            root.Size(visual.Size());
            rim.resize(float(width), float(height), radius, dpi);
            last = rect;
        } else if (!raise && !mismatch && !detached && IsWindowVisible(hwnd)) return;
        // Inserting *after* the last topmost window can place the brush in the
        // ordinary band, where Show Desktop pushes it under the wallpaper.
        // Promote the pair back to front and keep that order on size changes.
        constexpr UINT flags = SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER;
        if (floating) {
            const bool pair = raise || mismatch || detached || !IsWindowVisible(hwnd);
            SetWindowPos(hwnd, nullptr, rect.left, rect.top, width, height,
                         SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
            if (pair) {
                // Explorer can accept SWP_SHOWWINDOW yet leave this surface below
                // Progman on Win+D. Change the z-order separately, after showing.
                SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, flags);
                if (!(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST)) {
                    SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, flags);
                    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, flags);
                }
                SetWindowPos(bar, HWND_TOPMOST, 0, 0, 0, 0, flags);
            }
            return;
        }
        if (mismatch) SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, flags);
        SetWindowPos(hwnd, bar, rect.left, rect.top, width, height,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
    }
    void hide() { if (hwnd && IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_HIDE); }
};
} // namespace glass
