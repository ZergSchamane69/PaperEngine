#include "explorer/solar_explorer.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace paper;
// CPU path through the same complete world and three offset tile queries as the desk.
void measureGalacticFrames(const std::filesystem::path& out) {
    namespace g=galactic;
    using Clock=std::chrono::steady_clock;
    const auto ms=[](Clock::time_point t){return std::chrono::duration<double,std::milli>(Clock::now()-t).count();};
    const Grid views[]{Grid({0,0,1065,1893}),Grid({1096,577,3017,1658}),Grid({3080,407,5302,1658})};
    std::filesystem::create_directories(out);
    std::ofstream report(out/"generator.csv");
    report<<"scene,frame,total_ms,state_ms,galactic_ms,prepare_ms,tiles_ms,cache_reused,cache_cells,ray_samples,atlas_bytes,regions,visible_stars\n";
    constexpr std::string_view names[]{"earth","solar","neighborhood","inside","milky-way","local-group","andromeda","rapid-zoom","system-approach"};
    const int targets[]{0,0,g::neighborhood,g::inside,g::milkyWay,g::localGroup,g::andromeda,0,g::m31System};
    for(size_t stage=0;stage<std::size(names);++stage) {
        auto p=generator(SourceType::solarExplorer)->defaults;
        p.epochDay=9833.087033210728; p.daysPerSecond=1./86400.;
        p.galacticTarget=targets[stage];p.focusBody=stage==0 || stage==7 ? solar::earth : solar::sun;
        if(stage==1) {p.logDistance=solar::systemZoom;p.pitch=54;}
        if(p.galacticTarget) {
            const auto& obj=g::object(p.galacticTarget);
            p.logDistance=obj.zoom;p.pitch=obj.pitch;p.yaw=obj.yaw;
        }
        if(stage==8) p.logDistance=13.1;
        SolarExplorer scene(p);scene.world={{0,0},{5301.12,1892.31}};scene.profilePhases=true;
        Scratch scratch[3];
        size_t zoomCells=0; double lastZoom=0.;
        for(int i=0;i<94;++i) {
            const auto time=std::chrono::microseconds(33333*i);
            const auto start=Clock::now();
            if(stage==7 && i>1) {
                solar::Navigation movement{solar::earth,4.4+15.2*(i-2)/91.,12.,18.,1.};
                scene.steer(movement,time);
            }
            if(stage==8 && i>1)
                scene.steer({g::pickId(g::m31System),13.1-6.1*(i-2)/91.,p.yaw,p.pitch,1.},time);
            scene.sample(time);const double prepare=ms(start);const auto tiles=Clock::now();
            for(size_t j=0;j<3;++j) scene.tile(views[j],scratch[j]);
            const auto tilesMs=ms(tiles),total=ms(start);
            g::GalaxyField::Stats stats{};
            if(const auto* field=scene.galaxyField()) stats=field->stats();
            if(stage==7 && stats.cells) {++zoomCells;lastZoom=scene.viewLogKm();}
            report<<names[stage]<<','<<i<<','<<total<<','<<scene.stateMs<<','<<scene.galacticMs<<','<<prepare<<','<<tilesMs
                <<','<<stats.reused<<','<<stats.cells<<','<<(stats.reused ? 0 : stats.raySamples)<<','<<stats.atlasBytes
                <<','<<scene.cachedRegions()<<','<<scene.visibleFieldStars()<<'\n';
        }
        if(stage==7 && (zoomCells<20 || lastZoom<18.)) throw std::runtime_error("Rapid wheel failed to reach galactic scales");
    }
}
