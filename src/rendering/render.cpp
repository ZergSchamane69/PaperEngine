#include "render.hpp"
#include <d3d11.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#ifdef PAPER_WITH_TK
#include <SpriteBatch.h>
#include <SpriteFont.h>
#endif

namespace paper {
using Microsoft::WRL::ComPtr;
struct Graphics::Impl {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> immediate;
    ComPtr<IDXGIFactory2> dxgi;
    ComPtr<ID2D1Device> d2d;
    ComPtr<IDWriteFontFace> face;
    std::array<UINT16, glyphCount> glyphs{};
#ifdef PAPER_WITH_TK
    std::unique_ptr<DirectX::SpriteBatch> batch;
    std::unique_ptr<DirectX::SpriteFont> font;
    ComPtr<ID3D11ShaderResourceView> atlas;
    std::array<DirectX::SpriteFont::Glyph, glyphCount> sprites{};
#endif
};
Graphics::Graphics(bool sprites, BuildTimes& times)
#ifdef PAPER_PORTABLE
try
#endif
    : impl(std::make_unique<Impl>()) {
    Time start = Clock::now();
    auto& g = *impl;
    hrCheck(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                              nullptr, 0, D3D11_SDK_VERSION, &g.device, nullptr, &g.immediate), "D3D11 hardware device");
    ComPtr<IDXGIDevice> device;
    ComPtr<IDXGIAdapter> adapter;
    hrCheck(g.device.As(&device), "DXGI device");
    hrCheck(device->GetAdapter(&adapter), "DXGI adapter");
    hrCheck(adapter->GetParent(IID_PPV_ARGS(&g.dxgi)), "DXGI factory");
    times.device += elapsedMs(start);
    start = Clock::now();
    if (sprites) {
#ifdef PAPER_WITH_TK
        g.batch = std::make_unique<DirectX::SpriteBatch>(g.immediate.Get());
        g.font = std::make_unique<DirectX::SpriteFont>(g.device.Get(), (executableDir() / "wave.spritefont").c_str());
        g.font->GetSpriteSheet(&g.atlas);
        g.font->SetDefaultCharacter(L'?');
        for (size_t i = 0; i < glyphCount; ++i) g.sprites[i] = *g.font->FindGlyph(static_cast<wchar_t>(i + ' '));
        times.resources += elapsedMs(start);
        return;
#else
        throw std::runtime_error("DirectXTK requires a comparison build");
#endif
    }
    ComPtr<ID2D1Factory1> factory;
    hrCheck(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.GetAddressOf()), "D2D factory");
    hrCheck(factory->CreateDevice(device.Get(), &g.d2d), "D2D device");
    ComPtr<IDWriteFactory> write;
    hrCheck(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                reinterpret_cast<IUnknown**>(write.GetAddressOf())), "DirectWrite");
    ComPtr<IDWriteFontCollection> collection;
    hrCheck(write->GetSystemFontCollection(&collection), "system fonts");
    UINT32 familyId{};
    BOOL found{};
    hrCheck(collection->FindFamilyName(L"Consolas", &familyId, &found), "font lookup");
    ComPtr<IDWriteFontFamily> family;
    ComPtr<IDWriteFont> font;
    hrCheck(collection->GetFontFamily(found ? familyId : 0, &family), "font family");
    hrCheck(family->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                         DWRITE_FONT_STYLE_NORMAL, &font), "font");
    hrCheck(font->CreateFontFace(&g.face), "font face");
    std::array<UINT32, glyphCount> chars{};
    std::iota(chars.begin(),chars.end(),UINT32(' '));
    hrCheck(g.face->GetGlyphIndices(chars.data(), static_cast<UINT32>(chars.size()), g.glyphs.data()), "glyph map");
    for (auto& glyph : g.glyphs) if (!glyph) glyph = g.glyphs[glyphId('?')];
    times.resources += elapsedMs(start);
}
#ifdef PAPER_PORTABLE
catch (const std::system_error& error) { throw GraphicsInitializationError(error.what()); }
#endif
Graphics::~Graphics() = default;
bool Graphics::lost() const { return FAILED(impl->device->GetDeviceRemovedReason()); }

struct Output::Placement {
    float sx{}, sy{}, originX{}, originY{};
    ComPtr<ID2D1Bitmap1> reference;
    std::vector<UINT16> indices;
    std::vector<float> advances;
};
struct Output::Impl {
    Graphics::Impl& gpu;
    int w, h;
    ComPtr<IDXGISwapChain1> chain;
    ComPtr<ID2D1DeviceContext> dc;
    ComPtr<ID2D1Bitmap1> backBuffer;
    ComPtr<ID2D1SolidColorBrush> ink;
    ComPtr<ID3D11RenderTargetView> target;
    std::shared_ptr<Placement> placement;
    Impl(Graphics::Impl& g, int width, int height) : gpu(g), w(width), h(height) {}
};
Output::Output(Graphics& graphics, HWND hwnd, int width, int height, bool layered, BuildTimes& times)
#ifdef PAPER_PORTABLE
try
#endif
    : impl_(std::make_unique<Impl>(*graphics.impl, width, height)) {
    auto& s = *impl_;
    auto& g = s.gpu;
    Time start = Clock::now();
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = width;
    desc.Height = height;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = layered ? 1 : 2;
    desc.SwapEffect = layered ? DXGI_SWAP_EFFECT_DISCARD : DXGI_SWAP_EFFECT_FLIP_DISCARD;
    hrCheck(g.dxgi->CreateSwapChainForHwnd(g.device.Get(), hwnd, &desc, nullptr, nullptr, &s.chain), "swapchain");
    hrCheck(g.dxgi->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER), "window association");
    times.swapchain += elapsedMs(start);
    start = Clock::now();
    if (g.d2d) {
        hrCheck(g.d2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &s.dc), "D2D context");
        ComPtr<IDXGISurface> surface;
        hrCheck(s.chain->GetBuffer(0, IID_PPV_ARGS(&surface)), "backbuffer");
        auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                              D2D1::PixelFormat(desc.Format, D2D1_ALPHA_MODE_IGNORE), 96, 96);
        hrCheck(s.dc->CreateBitmapFromDxgiSurface(surface.Get(), &props, &s.backBuffer), "D2D bitmap");
        s.dc->SetTarget(s.backBuffer.Get());
        s.dc->SetUnitMode(D2D1_UNIT_MODE_PIXELS);
        s.dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        hrCheck(s.dc->CreateSolidColorBrush(D2D1::ColorF(0x6ce8bd), &s.ink), "glyph ink");
    } else {
        ComPtr<ID3D11Texture2D> texture;
        hrCheck(s.chain->GetBuffer(0, IID_PPV_ARGS(&texture)), "sprite buffer");
        hrCheck(g.device->CreateRenderTargetView(texture.Get(), nullptr, &s.target), "sprite target");
    }
    times.targets += elapsedMs(start);
}
#ifdef PAPER_PORTABLE
catch (const std::system_error& error) { throw GraphicsInitializationError(error.what()); }
#endif
Output::~Output() = default;
void Output::reserve(const Grid& grid, const Projection& projection) {
    applyPlacement(preparePlacement(grid,projection));
}
std::shared_ptr<Output::Placement> Output::preparePlacement(const Grid& grid,const Projection& projection) const {
    const auto& output = *impl_;
    auto next = std::make_shared<Placement>();
    auto& s = *next;
    const auto origin = projection.toWorld({0,0});
    s.originX = float(double(grid.firstX)*cellWidth - origin.x);
    s.originY = float(double(grid.firstY)*cellHeight - origin.y);
    s.sx = float(output.w * projection.calibration.scale / projection.desktop.width());
    s.sy = float(output.h * projection.calibration.verticalScale() / projection.desktop.height());
    if (!output.dc) return next;
    s.indices.resize(grid.cols);
    s.advances.resize(grid.cols, float(cellWidth));
    // Use the same 16-pixel em and integer baseline as the reference monitor.
    // Only allocate a viewport bitmap for profiles requesting physical magnification.
    if (!projection.calibration.referenceRaster || projection.calibration.scale < 1 ||
        projection.calibration.verticalScale() < 1) {
        return next;
    }
    const auto size = D2D1::SizeU(grid.cols * cellWidth, grid.rows * cellHeight);
    if (output.placement && output.placement->reference) {
        const auto previous = output.placement->reference->GetPixelSize();
        if (previous.width == size.width && previous.height == size.height) {
            s.reference = output.placement->reference;
            return next;
        }
    }
    const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96, 96);
    hrCheck(output.dc->CreateBitmap(size, nullptr, 0, &props, s.reference.GetAddressOf()), "reference glyph raster");
    return next;
}
void Output::applyPlacement(std::shared_ptr<Placement> placement) noexcept {
    impl_->placement = std::move(placement);
}
namespace {
// Keep the original baselines and font raster. A small block bounds the extent of each sparse run.
template<int width,int height>
void drawColorBlocks(ID2D1DeviceContext& dc, IDWriteFontFace* face, ID2D1SolidColorBrush* brush,
                     const std::array<UINT16,glyphCount>& font, Tile tile, uint32_t foreground,
                     float ox, float oy) {
    constexpr int capacity=width*height;
    struct Glyph { uint32_t color; UINT16 cell, index; };
    std::array<Glyph,capacity> glyphs;
    std::array<UINT16,capacity> indices;
    std::array<DWRITE_GLYPH_OFFSET,capacity> offsets;
    static constexpr std::array<float,capacity> advances{};
    for (int y=0;y<tile.world.height();y+=height) {
        const int h=std::min(height,tile.world.height()-y);
        for (int x=0;x<tile.world.width();x+=width) {
            const int w=std::min(width,tile.world.width()-x);
            int used=0;
            for (int j=0;j<h;++j) {
                const auto base=size_t(y+j)*tile.stride+x;
                for (int i=0;i<w;++i) {
                    const auto ch=tile.storage[base+i];
                    if (!ch) continue;
                    const auto ink=tile.ink[base+i];
                    glyphs[used++]={ink ? ink : foreground,UINT16(j*width+i),font[ch]};
                }
            }
            std::sort(glyphs.begin(),glyphs.begin()+used,[](const Glyph& a,const Glyph& b) {
                return a.color<b.color || (a.color==b.color && a.cell<b.cell);
            });
            const D2D1_POINT_2F baseline{ox+x*cellWidth,oy+y*cellHeight+15};
            for (int first=0;first<used;) {
                int end=first;
                const auto color=glyphs[first].color;
                do {
                    const auto g=glyphs[end];
                    indices[end]=g.index;
                    offsets[end]={float((g.cell%width)*cellWidth),-float((g.cell/width)*cellHeight)};
                    ++end;
                } while (end<used && glyphs[end].color==color);
                DWRITE_GLYPH_RUN run{face,16.f,UINT32(end-first),indices.data()+first,advances.data(),
                                     offsets.data()+first,FALSE,0};
                brush->SetColor(D2D1::ColorF(color));
                dc.DrawGlyphRun(baseline,&run,brush);
                first=end;
            }
        }
    }
}
}
bool Output::draw(const Grid& grid, Tile tile, const Theme& theme,std::span<const GlyphCaption> captions) {
    auto& s = *impl_;
    auto& placement = *s.placement;
    const int cols = tile.world.width(), rows = tile.world.height();
    const float ox = (placement.reference ? 0 : placement.originX) + (cols ? tile.world.left-grid.firstX : 0)*cellWidth;
    const float oy = (placement.reference ? 0 : placement.originY) + (rows ? tile.world.top-grid.firstY : 0)*cellHeight;
    const float sx = placement.sx, sy = placement.sy;
    if (s.dc) {
        s.ink->SetColor(D2D1::ColorF(theme.foreground));
        s.dc->BeginDraw();
        if (placement.reference) s.dc->SetTarget(placement.reference.Get());
        s.dc->SetTransform(placement.reference ? D2D1::Matrix3x2F::Identity() : D2D1::Matrix3x2F::Scale(sx, sy));
        s.dc->Clear(D2D1::ColorF(theme.background));
        uint32_t currentInk = theme.foreground;
        if (tile.groupColors && !tile.ink.empty()) {
            // At fractional placement, keep the established baseline groups for text rasterization.
            if ((placement.reference || (sx==1.f && sy==1.f)) && std::floor(ox)==ox && std::floor(oy)==oy)
                drawColorBlocks<128,16>(*s.dc.Get(),s.gpu.face.Get(),s.ink.Get(),s.gpu.glyphs,tile,theme.foreground,ox,oy);
            else
                drawColorBlocks<64,8>(*s.dc.Get(),s.gpu.face.Get(),s.ink.Get(),s.gpu.glyphs,tile,theme.foreground,ox,oy);
        } else for (int y = 0; y < rows; ++y) {
            const GlyphId* row = tile.storage.data() + size_t(y)*tile.stride;
            const auto* ink = tile.ink.empty() ? nullptr : tile.ink.data()+size_t(y)*tile.stride;
            int x = 0;
            while (x < cols) {
                while (x < cols && row[x] == 0) ++x;
                if (x == cols) break;
                int start = x;
                const auto runInk = ink ? ink[x] : 0;
                while (x < cols && row[x] != 0 && (!ink || ink[x]==runInk)) {
                    placement.indices[x] = s.gpu.glyphs[row[x]];
                    ++x;
                }
                const auto color = runInk ? runInk : theme.foreground;
                if (color != currentInk) {
                    s.ink->SetColor(D2D1::ColorF(color));
                    currentInk = color;
                }
                DWRITE_GLYPH_RUN run{s.gpu.face.Get(), 16.f, UINT32(x - start), placement.indices.data() + start,
                                     placement.advances.data(), nullptr, FALSE, 0};
                s.dc->DrawGlyphRun({float(ox + start * cellWidth), float(oy + y * cellHeight + 15)},
                                   &run, s.ink.Get());
            }
        }
        if (placement.reference) {
            const auto size = placement.reference->GetPixelSize();
            const auto dest = D2D1::RectF(placement.originX*sx, placement.originY*sy,
                (placement.originX+size.width)*sx, (placement.originY+size.height)*sy);
            s.dc->SetTarget(s.backBuffer.Get());
            s.dc->DrawBitmap(placement.reference.Get(), dest, 1.f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        }
        if (!captions.empty()) {
            s.dc->SetTransform(D2D1::Matrix3x2F::Identity());
            std::array<UINT16,64> indices;
            std::array<float,64> advances;
            for (const auto& label : captions) {
                const auto length=std::min(indices.size(),label.ascii.size());
                for (size_t i=0;i<length;++i) {
                    indices[i]=s.gpu.glyphs[glyphId(label.ascii[i])];
                    advances[i]=cellWidth*label.scale;
                }
                DWRITE_GLYPH_RUN run{s.gpu.face.Get(),16.f*label.scale,UINT32(length),indices.data(),
                                     advances.data(),nullptr,FALSE,0};
                s.ink->SetColor(D2D1::ColorF(label.ink));
                s.dc->DrawGlyphRun({float(label.baseline.x),float(label.baseline.y)},&run,s.ink.Get());
            }
        }
        hrCheck(s.dc->EndDraw(), "draw glyph runs");
    }
#ifdef PAPER_WITH_TK
    else {
        auto& g = s.gpu;
        const D2D1::ColorF bg(theme.background);
        const float clear[]{bg.r,bg.g,bg.b,1};
        g.immediate->OMSetRenderTargets(1, s.target.GetAddressOf(), nullptr);
        g.immediate->ClearRenderTargetView(s.target.Get(), clear);
        D3D11_VIEWPORT viewport{0,0,float(s.w),float(s.h),0,1};
        g.immediate->RSSetViewports(1, &viewport);
        g.batch->Begin();
        for (int y = 0; y < rows; ++y) for (int x = 0; x < cols; ++x) {
            auto index = tile.storage[size_t(y)*tile.stride + x];
            if (!index) continue;
            const auto ink = tile.ink.empty() ? 0 : tile.ink[size_t(y)*tile.stride+x];
            const D2D1::ColorF fg(ink ? ink : theme.foreground);
            const auto& glyph = g.sprites[index];
            DirectX::XMFLOAT2 at{(ox + x * cellWidth + glyph.XOffset) * sx,
                                 (oy + y * cellHeight + glyph.YOffset) * sy};
            g.batch->Draw(g.atlas.Get(), at, &glyph.Subrect, DirectX::XMVectorSet(fg.r,fg.g,fg.b,1),
                          0, DirectX::XMFLOAT2{}, DirectX::XMFLOAT2{sx, sy});
        }
        g.batch->End();
    }
#endif
    HRESULT hr = s.chain->Present(0, 0);
    hrCheck(hr, "Present");
    return hr == S_OK;
}
}
