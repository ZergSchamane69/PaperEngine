#include "engine/core.hpp"
#include "engine/animation.hpp"
#include <array>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <string>
#include <stdexcept>
#include <cstdlib>
#include <new>

static std::size_t testAllocations;
static std::size_t testAllocatedBytes;
void* operator new(std::size_t size) {
    if (auto* p = std::malloc(size ? size : 1)) {
        ++testAllocations;
        testAllocatedBytes += size;
        return p;
    }
    throw std::bad_alloc();
}
void operator delete(void* pointer) noexcept { std::free(pointer); }
void operator delete(void* pointer, std::size_t) noexcept { std::free(pointer); }
using namespace paper;
using namespace std::chrono_literals;
static void check(bool value, const char* what) { if (!value) throw std::runtime_error(what); }
static uint8_t sample(const Frame& f, int wx, int wy) {
    const Grid& g = f.grid;
    return f.cells.at(size_t(wy-g.firstY)*g.cols + wx-g.firstX);
}
static void offsetSpanning() {
    const Rect left{-1440,137,0,2697}, middle{0,0,1920,1080}, right{1920,-1080,5760,1080};
    const std::array displays{right,left,middle}; // Windows enumeration order is immaterial.
    const Rect world = bounds(displays);
    check(world==Rect{-1440,-1080,5760,2697},"desktop union includes the lower portrait edge");
    const Grid portrait(left);
    check(cellBounds(portrait)==CellRect{-120,6,0,135} && portrait.offsetY==-17,
          "portrait begins 17 pixels into world row 6");
    check(cellBounds(Grid(middle))==CellRect{0,0,160,54} &&
          cellBounds(Grid(right))==CellRect{160,-54,480,54},"middle and 4K bounds");

    // Compare all three production source tiles with a single world evaluation.
    Source wave;
    Scratch referenceStorage, localStorage;
    for (MediaTime time : {0ms,720ms,2519ms}) {
        prepare(wave,time);
        const Tile reference = readTile(wave,Grid(world),referenceStorage);
        for (const Rect view : displays) {
            const Tile tile = readTile(wave,Grid(view),localStorage);
            for (int y=tile.world.top; y<tile.world.bottom; ++y) {
                const auto offset = size_t(y-reference.world.top)*reference.stride+
                                    size_t(tile.world.left-reference.world.left);
                check(std::ranges::equal(tile.storage.subspan(size_t(y-tile.world.top)*tile.stride,tile.world.width()),
                                         reference.storage.subspan(offset,tile.world.width())),
                      "viewport wave equals the same world rows and columns");
            }
        }
    }
    // A finite clip crosses x=0. Its first row is just above the left screen;
    // its last row is below the middle screen. Every cell has a coordinate signature.
    auto asset = std::make_shared<ClipData>();
    asset->width=8; asset->height=51; asset->ends={100ms,200ms};
    for (int frame=0; frame<2; ++frame)
        for (int row=0; row<asset->height; ++row)
            for (int col=0; col<asset->width; ++col)
                asset->cells.push_back(GlyphId(1+(row*11+col+frame*37)%94));
    Source clip=Clip{asset,placement(-4,5,8,51),true};
    for (int frame=0; frame<2; ++frame) {
        prepare(clip,frame*100ms);
        const auto lt=readTile(clip,portrait,localStorage);
        const Grid center(middle);
        const auto ct=readTile(clip,center,localStorage);
        check(lt.world==CellRect{-4,6,0,56} && ct.world==CellRect{0,5,4,54} &&
              lt.stride==8 && ct.stride==8,"offset clip intersections retain source stride");
        check(readTile(clip,Grid(right),localStorage).storage.empty(),"4K misses the finite clip");
        // Last left / first middle pixel, including both ends of the shared edge.
        for (int worldY=137; worldY<1080; ++worldY) {
            const auto glyphAt = [](const Tile& t,const Grid& g,int localX,int localY) {
                const int x=g.firstX+(localX-g.offsetX)/cellWidth;
                const int y=g.firstY+(localY-g.offsetY)/cellHeight;
                check(x>=t.world.left && x<t.world.right && y>=t.world.top && y<t.world.bottom,
                      "seam pixel falls inside the borrowed tile");
                return t.storage[size_t(y-t.world.top)*t.stride+size_t(x-t.world.left)];
            };
            const int row=worldY/20-5;
            check(glyphAt(lt,portrait,1439,worldY-137)==1+(row*11+3+frame*37)%94 &&
                  glyphAt(ct,center,0,worldY)==1+(row*11+4+frame*37)%94,
                  "adjacent seam pixels use adjacent clip columns in the same world row");
        }
    }
}
static void panelDensity() {
    const double refX=1920./598, refY=1080./336;
    const Projection center{{0,0,1920,1080},{}};
    const Projection portrait{{-1440,-1236,0,1324},{1.3528455284552845,343.4698996655518,658.0735785953177}};
    const Projection lg{{1920,-1080,5760,1080},{(3840./600)/refX,20*refX,1080-53*refY,(2160./340)/refY}};
    const auto close=[](double a,double b) { return std::abs(a-b)<1e-8; };
    WorldBox map=lg.sceneBounds();
    map.include(center.sceneBounds());
    map.include(portrait.sceneBounds());
    const Point origin=map.mapPoint(portrait.sceneBounds().first);
    check(close(origin.x,0) && close(origin.y,0),"outer corner defines physical map origin");
    const Point ref=map.mapPoint(center.sceneBounds().first);
    const Point corner=map.mapPoint(lg.sceneBounds().first);
    check(close((corner.x-ref.x)/refX,618) && close((corner.y-ref.y)/refY,-53),"4K placement from map origin");
    check(close((center.sceneBounds().first.x-portrait.sceneBounds().last.x)/refX,10),"left seam is preserved");
    for (double y : {0.,37.25,100.,200.,286.75}) {
        const Point scene{(618+100)*refX,y*refY};
        const Point local=lg.toNative(scene);
        check(close(local.x,640) && close(local.y,(y+53)*2160/340),"reference positions in physical mm");
        const Point returned=lg.toWorld(local);
        check(close(scene.x,returned.x) && close(scene.y,returned.y),"independent axes round trip");
        const auto mapLocal=map.mapPoint(scene);
        check(close(mapLocal.y-corner.y,local.y/lg.calibration.verticalScale()),"rebasing retains the global phase");
    }
    const auto area=cellBounds(Grid(lg.enclosingPixels()));
    check(area==Rect{165,-9,326,47},"fractional 4K edges include final partial row and column");
    const auto end=lg.toNative({lg.sceneBounds().last.x,lg.sceneBounds().last.y});
    check(close(end.x,3840) && close(end.y,2160),"native ends do not apply the Windows 150 percent scale");
}
static void calibratedGeometry() {
    const Projection portrait{{-1440,137,0,2697},{4.0/3.0,360.25,0.375}};
    const Projection middle{{0,0,1920,1080},{1,0.25,0}};
    const Projection right{{1920,-1080,5760,1080},{2,0.25,540.5}};
    const std::array projections{portrait,middle,right};
    check(portrait.enclosingPixels()==Rect{-1080,137,1,2058},"fractional left edge and lower partial pixel");
    check(right.enclosingPixels()==Rect{1920,-540,3841,541},"negative fractional origin with 2x scale");
    for (auto p : projections) {
        for (auto native : {Point{0,0},Point{12.375,173.625},Point{double(p.desktop.width()),double(p.desktop.height())}}) {
            const auto result=p.toNative(p.toWorld(native));
            check(std::abs(result.x-native.x)<1e-9 && std::abs(result.y-native.y)<1e-9,"inverse calibration");
        }
    }
    for (const auto pair : {std::pair{portrait,middle},std::pair{middle,right}}) {
        const auto [left,rhs] = pair;
        const double seam=rhs.toWorld({0,0}).x;
        for (double y=139.125; y<540; y+=0.25) {
            const auto l=left.toNative({seam,y}), r=rhs.toNative({seam,y});
            check(std::abs(l.x-left.desktop.width())<1e-9 && r.x==0,"exact shared edge");
            check(std::abs(left.toWorld(l).y-rhs.toWorld(r).y)<1e-9,"continuous world height");
        }
    }
    std::vector<CellRect> cells;
    for (const auto p : projections) cells.push_back(cellBounds(Grid(p.enclosingPixels())));
    Geometry debug;
    debug.setLayout({{0,0,90,50},{0,50,90,130}});
    debug.sample(3s);
    check(debug.markerX==45 && debug.markerY==57,"marker visits vertically stacked monitors");
    debug.setLayout(cells);
    const auto complete=debug.canvas;
    debug.sample(4s);
    debug.setLayout({cells[0],cells[1]});
    check(debug.canvas.right==cells[1].right && debug.time==4s,"detaching 4K recomputes layout at same time");
    debug.setLayout(cells);
    check(debug.canvas==complete && debug.time==4s,"reattachment restores calibrated bounds");
    Source sources[] = {Wave{},std::move(debug)};
    const Grid entire({complete.left*12,complete.top*20,complete.right*12,complete.bottom*20});
    Scratch reference,local;
    for (auto& source : sources) for (auto time : {0ms,2300ms,6100ms,11000ms}) {
        prepare(source,time);
        const auto full=readTile(source,entire,reference);
        for (const auto p : projections) {
            const auto tile=readTile(source,Grid(p.enclosingPixels()),local);
            for (int y=tile.world.top; y<tile.world.bottom; ++y) {
                const auto offset=size_t(y-complete.top)*full.stride+tile.world.left-complete.left;
                check(std::ranges::equal(full.storage.subspan(offset,tile.world.width()),
                      tile.storage.subspan(size_t(y-tile.world.top)*tile.stride,tile.world.width())),
                      "every calibrated cell matches the shared wave or diagnostic raster");
            }
        }
        if (const auto* geometry=std::get_if<Geometry>(&source)) {
            const auto i=size_t(geometry->markerY-complete.top)*full.stride+geometry->markerX-complete.left;
            check(full.storage[i]==glyphId('@'),"moving marker at its world position");
        }
    }
}
static void diagnosticMap() {
    auto verifyLayout = [](const auto& projections) {
        ValidatedSpec spec;
        spec.type = SourceType::diagnosticMap;
        auto source = makeSource(spec,{});
        auto& map = std::get<Geometry>(source);
        std::vector<CellRect> areas;
        for (const auto& projection : projections)
            areas.push_back(cellBounds(Grid(projection.enclosingPixels())));
        map.setLayout(areas);
        const auto area = bounds(areas);
        const Grid whole({area.left*cellWidth,area.top*cellHeight,area.right*cellWidth,area.bottom*cellHeight});
        Scratch fullScratch, localScratch;
        const auto initial = prepare(source,0s);
        const auto later = prepare(source,4s);
        check(initial.visualId==later.visualId && std::holds_alternative<Hold>(later.next),"map stays still");
        const auto all = readTile(source,whole,fullScratch);
        auto cell = [&](int x,int y) { return all.storage[size_t(y-area.top)*all.stride+x-area.left]; };
        for (const auto& projection : projections) {
            const auto tile = readTile(source,Grid(projection.enclosingPixels()),localScratch);
            for (int y=tile.world.top; y<tile.world.bottom; ++y)
                for (int x=tile.world.left; x<tile.world.right; ++x)
                    check(tile.storage[size_t(y-tile.world.top)*tile.stride+x-tile.world.left]==cell(x,y),
                          "viewport reads its portion of the global map");
        }
        if (map.diagonalBottom-map.diagonalTop <= area.width()-1) {
            int lastUpper = map.diagonalTop, lastLower = map.diagonalBottom;
            for (int x=area.left; x<area.right; ++x) {
                int upper = area.bottom, lower = area.top-1;
                for (int y=area.top;y<area.bottom;++y) if (cell(x,y)==glyphId('#')) {
                    upper = std::min(upper,y);
                    lower = y;
                }
                check(std::abs(upper-lastUpper)<=1 && std::abs(lower-lastLower)<=1,"diagonals connect across world columns");
                lastUpper = upper;
                lastLower = lower;
            }
            for (const auto& viewport : areas) {
                for (int x : {viewport.left,viewport.right-1}) {
                    int marks = 0;
                    for (int y=viewport.top;y<viewport.bottom;++y) marks += cell(x,y)==glyphId('#');
                    check(marks==2,"both diagonals are visible at the outer columns of each display");
                }
            }
        } else {
            for (int y=map.diagonalTop; y<=map.diagonalBottom; ++y) {
                bool any = false;
                for (int x=area.left;x<area.right;++x) any |= cell(x,y)==glyphId('#');
                check(any,"tall desktop has no skipped rows along the diagonals");
            }
        }
    };
    verifyLayout(std::array{
        Projection{{-1440,-1236,0,1324},{1.3528455284552845,343.4698996655518,658.0735785953177}},
        Projection{{0,0,1920,1080},{}},
        Projection{{1920,-1080,5760,1080},{1.9933333333333334,64.21404682274238,909.6428571428571,1.976470588235294,true}}
    });
    verifyLayout(std::array{
        Projection{{-1440,137,0,2697},{}}, Projection{{0,0,1920,1080},{}},
        Projection{{1920,-1080,5760,1080},{}}
    });
    verifyLayout(std::array{Projection{{0,0,120,1200},{}}, Projection{{0,1200,120,2400},{}}});
}
int main(int argc, char** argv) try {
    if (argc != 2) return 2;
    std::string suite = argv[1];
    const std::array layout{Rect{-1080,-713,0,1207}, Rect{0,0,1920,1080}, Rect{1920,-971,5760,1189}};
    if (suite == "calibrated_geometry") {
        calibratedGeometry();
        panelDensity();
    } else if (suite == "diagnostic_map") {
        diagnosticMap();
    } else if (suite == "topology") {
        check(bounds(layout) == Rect{-1080,-971,5760,1207}, "mixed portrait, 4K and negative offsets");
        check(bounds(std::span(layout).first(1)) == layout[0], "single negative screen");
        bool rejected = false;
        try { bounds({}); } catch (const std::invalid_argument&) { rejected = true; }
        check(rejected, "empty topology");
    } else if (suite == "offset_spanning") {
        offsetSpanning();
    } else if (suite == "transform") {
        for (int px = -31; px <= 31; ++px) for (int py = -41; py <= 41; ++py) {
            Grid g({px,py,px+37,py+43});
            check(g.firstX*cellWidth == px+g.offsetX && g.firstY*cellHeight == py+g.offsetY, "local origin");
            check(g.offsetX <= 0 && g.offsetX > -cellWidth && g.offsetY <= 0 && g.offsetY > -cellHeight, "partial edge");
            check(g.offsetX + g.cols*cellWidth >= 37 && g.offsetX+(g.cols-1)*cellWidth < 37, "horizontal extent");
        }
        Frame left({-243,-79,17,241}), right({17,-53,301,192}), all({-243,-79,301,241});
        for (double t : {0.0, 1.25, 50.0}) {
            all.wave(t);
            for (auto* part : {&left,&right}) {
                part->wave(t);
                for (int y=0; y<part->grid.rows; ++y) for (int x=0; x<part->grid.cols; ++x) {
                    int wx = x+part->grid.firstX, wy = y+part->grid.firstY;
                    check(sample(*part,wx,wy) == sample(all,wx,wy), "subviewport equals full world");
                }
            }
        }
    } else if (suite == "time") {
        Time t{};
        Scheduler clock(30,t);
        check(clock.seconds(t+2s) == 2, "global snapshot");
        clock.pause(true,t+2s); clock.pause(true,t+8s);
        check(clock.seconds(t+30s) == 2, "paused time stable");
        clock.pause(false,t+30s);
        check(clock.seconds(t+31s) == 3, "resumed time");
        Frame f(layout[1]);
        f.wave(1);
        auto before = f.cells;
        f.wave(2);
        check(f.cells != before, "wave moves");
    } else if (suite == "scheduler") {
        for (int fps : {15,30,60}) {
            Time start{};
            Scheduler s(fps,start);
            check(s.consume(start) && !s.consume(start), "once per tick");
            auto step = s.deadline()-start;
            check(std::abs(std::chrono::duration<double>(step).count() - 1.0/fps) < 1e-6, "configured rate");
            check(!s.consume(start+step/2), "early wake");
            check(s.consume(start+9*step+1ms) && s.deadline() == start+Clock::duration(10s)/fps, "skip missed deadlines");
            s.pause(true,start+1s);
            check(!s.consume(start+5s), "paused");
            s.pause(false,start+6s);
            check(s.consume(start+6s), "resume immediate");
        }
        bool rejected = false;
        try { Scheduler invalid(0,Time{}); } catch (const std::invalid_argument&) { rejected = true; }
        check(rejected, "invalid fps");
    } else if (suite == "boundaries") {
        for (int pos : {std::numeric_limits<int>::min()+1, -1, 1, std::numeric_limits<int>::max()-81}) {
            Frame single({pos,pos,pos+1,pos+1}), larger({pos-1,pos-1,pos+80,pos+80});
            single.wave(86400.25);
            larger.wave(86400.25);
            check(single.cells.size()==1 && single.cells[0]==sample(larger,single.grid.firstX,single.grid.firstY),
                  "extreme signed desktop coordinates");
        }
        Scheduler s(60,Time{});
        check(s.consume(Time{}+std::chrono::hours(24)), "long stall produces one frame");
        check(!s.consume(Time{}+std::chrono::hours(24)), "no catch-up burst after long stall");
        for (int i=1; i<30; ++i) {
            auto now = Time{} + std::chrono::hours(24) + i*2s;
            s.pause(true,now);
            check(!s.consume(now+1s), "no tick while suspended");
            double before = s.seconds(now);
            s.pause(false,now+1s);
            check(s.seconds(now+1s)==before && s.consume(now+1s), "resume retains epoch");
        }
    } else if (suite == "reconfigure") {
        Frame before(layout[0]), after({-1080,-713,1280,1920});
        before.wave(12.5); after.wave(12.5);
        for (int x=0; x<before.grid.cols; ++x) for (int y=0; y<before.grid.rows; ++y) {
            int wx=x+before.grid.firstX, wy=y+before.grid.firstY;
            check(sample(before,wx,wy) == sample(after,wx,wy), "retained world after resize");
        }
    } else if (suite == "wave_parity") {
        Source source;
        Scratch scratch;
        for (auto rect : layout) {
            Frame legacy(rect);
            scratch.cells.resize(cellCount(legacy.grid.cols,legacy.grid.rows));
            const auto* storage = scratch.cells.data();
            for (auto us : {0LL,1LL,1250000LL,86400250000LL}) {
                MediaTime t{us};
                check(std::holds_alternative<Continuous>(prepare(source,t).next),"wave continuous");
                legacy.wave(std::chrono::duration<double>(t).count());
                auto view = readTile(source,legacy.grid,scratch);
                check(view.world==cellBounds(legacy.grid) && view.storage.data()==storage,"stable wave scratch");
                for (size_t i=0;i<legacy.cells.size();++i)
                    check(view.storage[i]==glyphId(palette[legacy.cells[i]]),"legacy wave glyph");
                Grid corner({rect.left,rect.top,rect.left+1,rect.top+1});
                auto part = crop(view,corner);
                check(part.storage.size()==1 && part.storage.front()==view.storage.front(),"signed corner tile");
            }
        }
    } else if (suite == "media_time") {
        PlaybackTime clock;
        clock.setSpeed(1250,0us);
        check(clock.mediaAt(64ms)==80ms && clock.activeAtOrAfter(80ms)==64ms,"125% exact edge");
        check(clock.activeAtOrAfter(1us)==1us,"inverse rounds up");
        clock.setSpeed(500,64ms);
        check(clock.mediaAt(64ms)==80ms && clock.mediaAt(104ms)==100ms,"speed changes preserve anchor");
        clock.restart(104ms);
        check(clock.mediaAt(104ms)==0us && clock.mediaAt(106ms)==1ms,"restart sets epoch");
        clock.setSpeed(PlaybackTime::maxSpeed,106ms);
        check(clock.mediaAt(MediaTime::max())==MediaTime::max(),"huge scale saturates");
        Scheduler render(30,Time{});
        check(render.consume(Time{}),"initial slot");
        auto at = render.clipDeadline(Time{}+80ms);
        check(at>=Time{}+80ms && at<Time{}+114ms,"align a future clip boundary");
        render.pause(true,Time{}+81ms);
        check(render.activeTime(Time{}+3h)==81ms,"pause keeps clock anchor");
        render.setRate(60,Time{}+3h);
        render.pause(false,Time{}+4h);
        check(render.activeTime(Time{}+4h)==81ms,"rate and resume preserve time");
    } else if (suite == "clip_playback") {
        auto asset = std::make_shared<ClipData>();
        asset->width = 4;
        asset->height = 2;
        asset->cells = {1,2,3,4,5,6,7,8, 9,10,11,12,13,14,15,16, 17,18,19,20,21,22,23,24};
        asset->ends = {80ms,200ms,400ms};
        Source source = Clip{asset,placement(-2,-1,4,2),true};
        Scratch scratch;
        check(prepare(source,79ms).visualId==0,"current clip frame before boundary");
        auto info = prepare(source,80ms);
        check(info.visualId==1 && std::get<At>(info.next).time==200ms,"exact clip boundary");
        Grid clipped({-12,-20,0,20});
        auto tile = readTile(source,clipped,scratch);
        check(tile.stride==4 && tile.storage.size()==5 && tile.storage[0]==10 &&
              tile.storage[4]==14 && tile.storage.data()==asset->cells.data()+9,"borrowed clip with stride");
        Grid outside({900,900,910,910});
        check(readTile(source,outside,scratch).storage.empty(),"empty clip intersection");
        info = prepare(source,400ms);
        check(info.visualId==0 && std::get<At>(info.next).time==480ms,"absolute loop boundary");
        std::get<Clip>(source).loop = false;
        check(std::holds_alternative<Hold>(prepare(source,200ms).next),"last non-looping frame holds");
        check(prepare(source,24h).visualId==2,"large one-shot seek");
        auto single = std::make_shared<ClipData>(*asset);
        single->ends.resize(1);
        single->cells.resize(8);
        source = Clip{single,placement(-2,-1,4,2),true};
        check(std::holds_alternative<Hold>(prepare(source,80ms).next),"single frame holds");
    } else if (suite == "torus") {
        Source source = Torus{placement(-80,-10,160,90)};
        Scratch scratch;
        Grid full({-960,-200,960,1600}), left({-383,-100,17,870}), right({17,-81,311,800});
        const auto first = prepare(source,1250ms);
        check(std::holds_alternative<Continuous>(first.next),"torus continuous");
        const auto whole = readTile(source,full,scratch);
        std::vector<GlyphId> reference(whole.storage.begin(),whole.storage.end());
        const auto lit = std::count_if(reference.begin(),reference.end(),[](auto g){return g!=0;});
        check(lit>100 && size_t(lit)<reference.size()/2,"torus draws shaded finite shape");
        // The closest of five projected points at column 91, row 39 shades to H.
        check(reference[39*160+91]==glyphId('H'),"torus depth keeps the front point");
        for (const auto* grid : {&left,&right}) {
            const auto tile = readTile(source,*grid,scratch);
            check(tile.stride==whole.stride && tile.storage.data()>=whole.storage.data() &&
                  tile.storage.data()<whole.storage.data()+whole.storage.size(),"torus borrows one projection");
            for (int y=tile.world.top;y<tile.world.bottom;++y) for (int x=tile.world.left;x<tile.world.right;++x)
                check(tile.storage[size_t(y-tile.world.top)*tile.stride+x-tile.world.left] ==
                      reference[size_t(y-whole.world.top)*whole.stride+x-whole.world.left],"same scene at seam");
        }
        prepare(source,2500ms);
        check(!std::ranges::equal(reference,readTile(source,full,scratch).storage),"torus rotates");
        prepare(source,1250ms);
        check(std::ranges::equal(reference,readTile(source,full,scratch).storage),"torus deterministic");
    } else if (suite == "procedural") {
        const Grid whole({-1100,-580,4210,1320});
        const WorldBox desk{{-1096.53,-577.926},{4204.59,1314.381}};
        const std::array views{Grid({-1097,-578,-32,1315}),Grid({0,0,1920,1080}),Grid({1984,-171,4205,1080})};
        Scratch full, output;
        full.cells.reserve(cellCount(whole.cols,whole.rows));
        output.cells.reserve(cellCount(whole.cols,whole.rows));
        for (auto type : {SourceType::starfield,SourceType::particleFlow,SourceType::vortex}) {
            const auto& desc = *generator(type);
            ValidatedSpec spec;
            spec.type = type;
            spec.params = desc.defaults;
            validateParameters(desc,spec.params);
            auto source = makeSource(spec,{});
            setSourceWorld(source,desk);
            prepare(source,1793ms);
            const auto reference = readTile(source,whole,full);
            std::vector<GlyphId> initial(reference.storage.begin(),reference.storage.end());
            check(std::ranges::count_if(initial,[](auto glyph) { return glyph!=0; })>50,"generator is visibly populated");
            if (type==SourceType::vortex) {
                // The center of the shadow remains black even with strong lensing and high brightness.
                const double centerX = desk.first.x+(desk.last.x-desk.first.x)*.465;
                const double centerY = desk.first.y+(desk.last.y-desk.first.y)*.59;
                const auto center = size_t(int(std::floor(centerY/cellHeight))-whole.firstY)*whole.cols+
                    size_t(int(std::floor(centerX/cellWidth))-whole.firstX);
                auto altered = spec;
                altered.params.lensingStrength = 2;
                altered.params.brightness = 3;
                auto bright = makeSource(altered,{});
                setSourceWorld(bright,desk);
                prepare(bright,1793ms);
                check(initial[center]==0 && readTile(bright,whole,output).storage[center]==0,"vortex shadow must occlude all light");
                auto next = spec;
                next.params.rotation = -1.4;
                updateSource(source,spec,next,1793ms);
                prepare(source,1793ms);
                check(std::ranges::equal(initial,readTile(source,whole,output).storage),"rotation edit jumped at the commit time");
                next.params.rotation = desc.defaults.rotation;
                next.params.lensingStrength = 0;
                auto unlensed = makeSource(next,{});
                setSourceWorld(unlensed,desk);
                prepare(unlensed,1793ms);
                check(!std::ranges::equal(initial,readTile(unlensed,whole,output).storage),"lensing must change the drawing");
            }
            const auto startCount = testAllocations;
            for (const auto& view : views) {
                const auto tile = readTile(source,view,output);
                const auto expected = crop(reference,view);
                check(tile.world==expected.world,"world projection produced inconsistent tile extents");
                for (int y=0;y<tile.world.height();++y)
                    check(std::ranges::equal(tile.storage.subspan(y*tile.stride,tile.world.width()),
                                             expected.storage.subspan(y*expected.stride,tile.world.width())),
                        "tile differs at a calibrated viewport");
            }
            prepare(source,MediaTime::max());
            check(!std::ranges::equal(initial,readTile(source,whole,output).storage),"different time should animate");
            prepare(source,1793ms);
            check(std::ranges::equal(initial,readTile(source,whole,output).storage),"time seeking changed generator output");
            check(testAllocations==startCount,"generator allocated in warmed prepare or tile");
        }
    } else if (suite == "planet") {
        const WorldBox desk{{-1096.53010033445,-577.926421404682},{4204.593,1314.381}};
        const Grid whole({-1097,-578,4205,1315});
        const std::array views{Grid({-1097,-578,-32,1315}),Grid({0,0,1920,1080}),
                               Grid({1984,-171,4205,1080}),Grid({-1080,137,0,2057})};
        ValidatedSpec spec;
        spec.type = SourceType::planet;
        spec.params = generator(spec.type)->defaults;
        spec.params.ramp = L" .+:-%@*";
        spec.params.count = 2048;
        auto source = makeSource(spec,{});
        setSourceWorld(source,desk);
        Scratch full, output;
        full.cells.reserve(cellCount(whole.cols,whole.rows));
        output.cells.reserve(cellCount(whole.cols,whole.rows));
        prepare(source,1793ms);
        readTile(source,whole,full);
        const auto original = full.cells;
        check(std::ranges::count_if(original,[](auto glyph) { return glyph!=0; })>500,"planet must render");
        const auto allocations = testAllocations;
        for (const auto rate : {15,30,60}) {
            for (int i=0;i<rate/10;++i) prepare(source,MediaTime{int64_t(i)*1000000/rate});
            prepare(source,MediaTime::max());
            prepare(source,1793ms);
            const auto reference = readTile(source,whole,full);
            check(std::ranges::equal(original,reference.storage),"planet depends on tick history");
            for (auto it=views.rbegin();it!=views.rend();++it) {
                const auto expected = crop(reference,*it);
                const auto sample = crop(readTile(source,*it,output),whole);
                check(sample.world==expected.world,"planet crop");
                for (int y=0;y<expected.world.height();++y)
                    check(std::ranges::equal(sample.storage.subspan(y*sample.stride,sample.world.width()),
                          expected.storage.subspan(y*expected.stride,expected.world.width())),"planet seam");
            }
        }
        check(testAllocations==allocations,"planet frame allocated");
        auto next = spec;
        next.params.rotation = -.17;
        next.params.orbitSpeed = -.05;
        updateSource(source,spec,next,1793ms);
        prepare(source,1793ms);
        check(std::ranges::equal(original,readTile(source,whole,full).storage),"planet jumped at speed edit");
        next.params.brightness = 3;
        next.params.ambient = next.params.atmosphere = 0;
        next.params.lightAzimuth = 180;
        updateSource(source,spec,next,1793ms);
        prepare(source,1793ms);
        const auto night = readTile(source,whole,full);
        // Confirm that the tested patch actually contains a projected bright background star.
        const auto camera = universe::orbit(desk,.49,48,3.8,1793*.001*.012);
        bool caughtStar = false;
        for (uint32_t i=0;i<2048;++i) {
            const auto y = 2*seededUnit(42,i,41)-1;
            const auto angle = 6.283185307179586*seededUnit(42,i,42);
            const auto radius = std::lerp(24.,64.,seededUnit(42,i,43));
            const auto horizontal = radius*std::sqrt(1-y*y);
            const auto star = universe::project(camera,{float(horizontal*std::cos(angle)),float(radius*y),
                                                        float(horizontal*std::sin(angle))});
            if (star && std::hypot(star->x-camera.principal.x,star->y-camera.principal.y)<230 &&
                seededUnit(42,i,44)>.55) caughtStar = true;
        }
        check(caughtStar,"occlusion fixture needs a bright star behind the planet");
        for (int y=night.world.top;y<night.world.bottom;++y) {
            for (int x=night.world.left;x<night.world.right;++x) {
                const auto dx = (x+.5)*cellWidth-camera.principal.x;
                const auto dy = (y+.5)*cellHeight-camera.principal.y;
                if (dx*dx+dy*dy<250*250)
                    check(night.storage[size_t(y-night.world.top)*night.stride+size_t(x-night.world.left)]==0,
                          "night surface must cover the background");
            }
        }
        auto earth = generator(SourceType::planet)->defaults;
        earth.earthSurface = true;
        earth.earthLongitude = 13;
        earth.lightAzimuth = 0;
        earth.surfaceDetail = 0;
        earth.count = 0;
        Planet globe(earth);
        globe.world = desk;
        globe.sample({});
        const auto colored = globe.tile(whole,full);
        const auto earthCamera = universe::orbit(desk,earth.framingX,earth.cameraFov,earth.cameraDistance,0);
        const auto tintAt = [&](double lon,double lat) {
            const double a = (lon-earth.earthLongitude)*.017453292519943295;
            const double b = lat*.017453292519943295;
            const auto point = universe::project(earthCamera,{float(std::sin(a)*std::cos(b)),float(std::sin(b)),
                                                              float(-std::cos(a)*std::cos(b))});
            check(point.has_value(),"Earth fixture point not visible");
            const int x = int(std::floor(point->x/cellWidth)), y = int(std::floor(point->y/cellHeight));
            const auto index = size_t(y-colored.world.top)*colored.stride+size_t(x-colored.world.left);
            check(colored.storage[index]!=0,"Earth fixture point has no glyph");
            return colored.ink[index];
        };
        const auto atlantic = tintAt(-21,0);
        check((atlantic&255)>(atlantic>>8&255),"Atlantic should be blue");
        const auto congo = tintAt(23,-3);
        check((congo>>8&255)>(congo>>16) && (congo>>8&255)>(congo&255),"Congo should be green");
        const auto sahara = tintAt(18,23);
        check((sahara>>16)>(sahara>>8&255) && (sahara>>8&255)>(sahara&255),"Sahara should be sandy");
        for (const auto& view : std::span(views).first(3)) {
            const auto expected = crop(colored,view);
            const auto actual = globe.tile(view,output);
            check(actual.world==expected.world,"Earth color tile geometry");
            for (int y=0;y<actual.world.height();++y)
                check(std::ranges::equal(actual.ink.subspan(y*actual.stride,actual.world.width()),
                          expected.ink.subspan(y*expected.stride,expected.world.width())),"Earth ink seam");
        }
        const auto initialColors = full.ink;
        globe.sample(3s);
        globe.tile(whole,full);
        check(full.ink!=initialColors,"Earth must rotate");
        globe.sample({});
        globe.tile(whole,full);
        check(full.ink==initialColors,"Earth color frame must reproduce at the same time");
    } else if (suite == "warm_allocations") {
        auto data = std::make_shared<ClipData>();
        data->width = 160;
        data->height = 90;
        data->ends = {80ms,200ms};
        data->cells.resize(160*90*2,glyphId('@'));
        Geometry debug;
        debug.setLayout({cellBounds(Grid(layout[0])),cellBounds(Grid(layout[1])),cellBounds(Grid(layout[2]))});
        std::array<Source,4> sources {
            Wave{}, Torus{placement(-60,-10,160,90)}, Clip{data,placement(-60,-10,160,90),true}, std::move(debug)
        };
        std::array<Scratch,3> buffers;
        for (size_t i=0;i<buffers.size();++i) {
            Grid grid(layout[i]);
            buffers[i].cells.reserve(cellCount(grid.cols,grid.rows));
        }
        const auto startCount = testAllocations;
        const auto startBytes = testAllocatedBytes;
        for (auto& source : sources) {
            for (int i=0;i<90;++i) {
                prepare(source,MediaTime{i*16666});
                for (size_t m=0;m<layout.size();++m) {
                    auto tile = readTile(source,Grid(layout[m]),buffers[m]);
                    if (!tile.storage.empty()) check(tile.stride>0,"prepared tile");
                }
            }
        }
        check(testAllocations==startCount && testAllocatedBytes==startBytes,"warm project allocation");
    } else return 2;
    return 0;
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
