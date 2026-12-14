#pragma once
#include "runtime/platform.hpp"
#include <memory>

namespace paper {
inline double elapsedMs(Time start) {
    return std::chrono::duration<double,std::milli>(Clock::now()-start).count();
}
struct BuildTimes {
    double release{}, query{}, topology{}, windows{}, device{}, resources{}, shell{}, swapchain{}, targets{};
};
#ifdef PAPER_PORTABLE
class GraphicsInitializationError : public std::runtime_error {
    using std::runtime_error::runtime_error;
};
inline constexpr auto graphicsHelp =
    L"PaperEngine konnte die Grafikausgabe nicht starten. Erforderlich sind Direct3D 11 und ein kompatibler Grafiktreiber. "
    L"Aktualisiere den Treiber und versuche es in einer lokalen Windows-Desktopsitzung erneut.";
#endif
class Graphics {
public:
    struct Impl;
    std::unique_ptr<Impl> impl;
    Graphics(bool sprites, BuildTimes& times);
    ~Graphics();
    bool lost() const;
};
class Output {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    struct Placement;
    Output(Graphics& gpu, HWND hwnd, int width, int height, bool layered, BuildTimes& times);
    ~Output();
    void reserve(const Grid&, const Projection&);
    std::shared_ptr<Placement> preparePlacement(const Grid&,const Projection&) const;
    void applyPlacement(std::shared_ptr<Placement>) noexcept;
    bool draw(const Grid&, Tile, const Theme&,std::span<const GlyphCaption> captions = {});
};
}
