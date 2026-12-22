#pragma once
// Include before the other C++/WinRT headers so that classic COM is enabled.
#include <windows.h>
#include <unknwn.h>
#include <d2d1_1.h>
#include <windows.foundation.h>
#include <windows.graphics.effects.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Effects.h>
#include <winrt/Windows.UI.Composition.h>
#include <array>
#include <string_view>
#pragma comment(lib, "dxguid.lib")

namespace glass {
namespace frost {
namespace fx = winrt::Windows::Graphics::Effects;
namespace abi = ABI::Windows::Graphics::Effects;
namespace foundation = winrt::Windows::Foundation;
namespace ui = winrt::Windows::UI::Composition;

// Both stages use one source and three properties, in Direct2D index order.
// Box the values once when creating the graph. DWM evaluates the graph itself.
struct Stage : winrt::implements<Stage, fx::IGraphicsEffect, fx::IGraphicsEffectSource,
                                 abi::IGraphicsEffectD2D1Interop> {
    using Keys = std::array<std::wstring_view, 3>;
    using Values = std::array<foundation::IInspectable, 3>;
    GUID id;
    winrt::hstring label;
    fx::IGraphicsEffectSource input;
    Keys names;
    Values values;

    Stage(GUID type, const wchar_t* title, const fx::IGraphicsEffectSource& src,
          Keys keys, Values props) :
        id(type), label(title), input(src), names(keys), values(std::move(props)) {}
    winrt::hstring Name() const { return label; }
    void Name(const winrt::hstring& s) { label = s; }
    HRESULT STDMETHODCALLTYPE GetEffectId(GUID* out) noexcept override {
        if (!out) return E_POINTER;
        *out = id;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetNamedPropertyMapping(LPCWSTR key, UINT* index,
            abi::GRAPHICS_EFFECT_PROPERTY_MAPPING* mapping) noexcept override {
        if (!key || !index || !mapping) return E_POINTER;
        for (UINT i = 0; i < names.size(); ++i) {
            if (names[i] != key) continue;
            *index = i;
            *mapping = abi::GRAPHICS_EFFECT_PROPERTY_MAPPING_DIRECT;
            return S_OK;
        }
        return E_INVALIDARG;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyCount(UINT* out) noexcept override {
        if (!out) return E_POINTER;
        *out = static_cast<UINT>(values.size());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetProperty(UINT i,
            ABI::Windows::Foundation::IPropertyValue** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (i >= values.size()) return E_BOUNDS;
        return winrt::get_unknown(values[i])->QueryInterface(IID_PPV_ARGS(out));
    }
    HRESULT STDMETHODCALLTYPE GetSourceCount(UINT* out) noexcept override {
        if (!out) return E_POINTER;
        *out = 1;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSource(UINT i, abi::IGraphicsEffectSource** out) noexcept override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (i) return E_BOUNDS;
        winrt::copy_to_abi(input, *reinterpret_cast<void**>(out));
        return S_OK;
    }
};
} // namespace frost

inline frost::ui::CompositionBrush MakeFrostedBrush(const frost::ui::Compositor& c,
        const frost::ui::CompositionBrush& raw, float blur, float saturation) {
    using Value = frost::foundation::PropertyValue;
    using Stage = frost::Stage;
    const auto source = frost::ui::CompositionEffectSourceParameter(L"Scene");
    auto gaussian = winrt::make_self<Stage>(CLSID_D2D1GaussianBlur, L"Frost", source,
        Stage::Keys{L"BlurAmount", L"Optimization", L"BorderMode"},
        Stage::Values{Value::CreateSingle(blur),
                      Value::CreateUInt32(D2D1_GAUSSIANBLUR_OPTIMIZATION_BALANCED),
                      Value::CreateUInt32(D2D1_BORDER_MODE_SOFT)});

    // Rec. 709 saturation matrix, preserving alpha and allowing strengths above 1.
    constexpr float luma[]{0.2126f, 0.7152f, 0.0722f};
    float matrix[20]{};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) {
            matrix[row * 4 + col] = (1.f - saturation) * luma[row] +
                                    (row == col ? saturation : 0.f);
        }
    }
    matrix[15] = 1.f;
    auto chroma = winrt::make_self<Stage>(CLSID_D2D1ColorMatrix, L"Chroma", *gaussian,
        Stage::Keys{L"ColorMatrix", L"AlphaMode", L"ClampOutput"},
        Stage::Values{Value::CreateSingleArray(matrix),
                      Value::CreateUInt32(D2D1_COLORMATRIX_ALPHA_MODE_PREMULTIPLIED),
                      Value::CreateBoolean(false)});
    auto brush = c.CreateEffectFactory(*chroma).CreateBrush();
    brush.SetSourceParameter(L"Scene", raw);
    return brush;
}
} // namespace glass
