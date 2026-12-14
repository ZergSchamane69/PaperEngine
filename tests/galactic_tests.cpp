#include "explorer/solar_explorer.hpp"
#include <iostream>
#include <filesystem>
void measureGalacticFrames(const std::filesystem::path&);
#include <stdexcept>

using namespace paper;
void require(bool ok,const char* why) { if(!ok) throw std::runtime_error(why); }
void stellarPreview() {
    using namespace galactic;
    auto params=generator(SourceType::solarExplorer)->defaults;
    params.focusBody=solar::sun;
    params.galacticTarget=sirius;
    params.daysPerSecond=0.;
    params.bodyLabels=true;
    const auto& star=object(sirius);
    params.logDistance=star.zoom;
    params.yaw=star.yaw;
    params.pitch=star.pitch;
    SolarExplorer scene(params);
    scene.world={{0,0},{5302,1893}};
    scene.previewCoverage({{0,-1004},{5302,2897}});
    scene.sample(MediaTime{});
    const auto frame=scene.picking();
    const auto& model=frame.sky[ice];
    const auto& host=frame.sky[sirius];
    require(scene.galaxyField()->at(302,96).level>0,"galactic sampling extends through the former preview edge");
    require(scene.galaxyField()->stats().cells<=GalaxyField::maxCells,"preview field budget");
    require(std::abs(scene.kmPerWorldUnit()*frame.camera.focalLength/std::pow(10.,star.zoom)-1.)<1e-8,
        "ruler scale from focus plane");
    require(model.id && host.id && std::abs(model.center.x-host.center.x)>10*cellWidth && host.label.width(),
        "Sirius default view separates the targets and prioritizes the host label");
    solar::Navigation turn{pickId(sirius),params.logDistance,params.yaw,params.pitch,1.};
    turn.drag({43,-21});
    scene.steer(turn,MediaTime{});
    scene.sample(MediaTime{});
    const auto moved=scene.picking().sky[ice];
    require(moved.id && std::abs(moved.center.x-model.center.x)>cellWidth,
        "model world moves against the star as the camera orbits");
    turn.wheel(4);
    scene.steer(turn,std::chrono::seconds(1));
    scene.sample(std::chrono::seconds(2));
    require(scene.kmPerWorldUnit()<.4*std::pow(10.,star.zoom)/frame.camera.focalLength,
        "wheel zoom changes the ruler after orbit");
}
void galacticReturn() {
    using namespace galactic;
    using namespace std::chrono_literals;
    auto earth=generator(SourceType::solarExplorer)->defaults;
    earth.daysPerSecond=0.;
    auto distant=earth;
    distant.galacticTarget=andromeda;
    distant.focusBody=solar::sun;
    distant.logDistance=object(andromeda).zoom;
    SolarExplorer scene(distant);
    scene.sample(0s);
    scene.update(earth,1s);
    scene.sample(4600ms);
    const double approach=scene.viewLogKm();
    require(approach<18. && approach>earth.logDistance,"long approach starts before the last third of the flight");
    scene.sample(5300ms);
    require(scene.viewLogKm()<approach,"return zoom continues toward Earth");
    scene.sample(8s);
    require(std::abs(scene.viewLogKm()-earth.logDistance)<1e-8 &&
        scene.pick({480,270})==solar::earth,"settled Earth return");
}
void modelWorlds() {
    using namespace galactic;
    using namespace std::chrono_literals;
    auto params=generator(SourceType::solarExplorer)->defaults;
    params.focusBody=solar::sun;
    params.daysPerSecond=0.;
    params.bodyLabels=false;
    params.galacticTarget=m31System;
    params.logDistance=13.0;
    SolarExplorer scene(params);
    auto center=Point{480,270};
    scene.sample(0s);
    auto radius=[&](int id){return scene.picking().sky[id].axisA.x;};
    require(radius(m31System)<=cellWidth && !scene.picking().sky[giant].id,"system marker at distance");
    params.logDistance=8.34;
    scene.update(params,1s);
    scene.sample(3s);
    require(scene.picking().sky[giant].id,"planet revealed near host");
    params.logDistance=object(m31System).zoom;
    scene.update(params,4s);
    scene.sample(6s);
    require(radius(m31System)>cellWidth,"stellar disc resolved during approach");
    require(scene.galaxyField()->stats().reused,"local zoom should not rebuild the distant galaxy");
    require(scene.pick(center)==pickId(m31System),"stellar focus after approach");
    Scratch tile,again;
    const Grid grid({0,0,960,540});
    for(int id:{desert,ice,giant}) {
        const auto& obj=object(id);
        require(modelTarget(id) && obj.parent && !(obj.centerPc-object(obj.parent).centerPc).length(),"local model location");
        params.galacticTarget=id;
        params.logDistance=obj.zoom;
        params.yaw=obj.yaw;
        params.pitch=obj.pitch;
        const auto fields=generator(SourceType::solarExplorer)->fields;
        const auto field=std::ranges::find(fields,std::wstring_view{L"galacticTarget"},&ParamField::id);
        require(field!=fields.end() && field->maximum>=id,"editable model parameter");
        SolarExplorer body(params);
        body.sample(0s);
        body.tile(grid,tile);
        require(body.pick(center)==pickId(id) && body.picking().sky[id].axisA.x>10*cellWidth,"resolved model globe");
        body.sample(3s);
        body.tile(grid,again);
        require(tile.cells==again.cells && tile.ink==again.ink && !body.animated(3s),"fixed model and reusable pause");
        const int col=int(center.x/cellWidth), row=int(center.y/cellHeight);
        const auto width=cellBounds(grid).width();
        require(tile.ink[row*width+col]!=tile.ink[row*width+col+10],"modeled surface has contrast");
    }
}
void scenes(bool print) {
    using namespace galactic;
    using namespace std::chrono_literals;
    const auto earth=generator(SourceType::solarExplorer)->defaults;
    auto p=earth; p.daysPerSecond=0.;
    SolarExplorer scene(p);
    const Rect bounds{-720,-360,1440,720};
    scene.world={{-720,-360},{1440,720}};
    const Grid grid(bounds);
    Scratch before,after,cropScratch;
    scene.sample(0s);
    require(!scene.galaxyField(),"no galactic cache in Earth view");
    int seconds=1;
    for(int id:{neighborhood,inside,milkyWay,localGroup,andromeda,triangulum,milkyWay,none}) {
        scene.tile(grid,before);
        const auto instant=std::chrono::seconds(seconds);
        const auto& obj=object(id);
        p.focusBody=id ? solar::sun : solar::earth;
        p.galacticTarget=id;p.logDistance=id ? obj.zoom : earth.logDistance;
        p.yaw=id ? obj.yaw : earth.yaw;p.pitch=id ? obj.pitch : earth.pitch;
        scene.update(p,instant);
        scene.sample(instant); scene.tile(grid,after);
        require(before.cells==after.cells && before.ink==after.ink,"flight jumped at departure");
        scene.sample(instant+80ms);
        require(scene.animated(instant+80ms),"flight must keep paused scene awake");
        scene.sample(instant+8s);
        auto full=scene.tile(grid,after);
        if(id) {
            require(scene.galaxyField() && scene.galaxyField()->stats().cells<=GalaxyField::maxCells,"grid budget");
            require(scene.galaxyField()->stats().raySamples<=3*GalaxyField::maxCells*GalaxyField::maxSteps,"sample budget");
            if(id==milkyWay || id==andromeda || id==triangulum) {
                if(id==milkyWay) {
                    auto side=p;side.yaw+=85;side.pitch=-10;
                    SolarExplorer oblique(side);oblique.world=scene.world;oblique.sample(0s);oblique.tile(grid,before);
                    require(before.cells!=after.cells,"external disc must depend on viewpoint");
                }
                require(scene.pick({360,180})==pickId(id),"galaxy core picking");
                require(std::ranges::count_if(after.cells,[](auto x){return x!=0;})>100,"resolved galaxy");
            }
            if(id==localGroup) {
                const auto hit=scene.picking().sky[andromeda];
                require(hit.id && scene.pick(hit.center)==pickId(andromeda),"select unresolved Andromeda from group");
            }
            const Grid right({20,-250,1337,618});
            const auto part=scene.tile(right,cropScratch), expected=crop(full,right);
            for(int y=0;y<part.world.height();++y) for(int x=0;x<part.world.width();++x) {
                require(part.storage[y*part.stride+x]==expected.storage[y*expected.stride+x] &&
                    part.ink[y*part.stride+x]==expected.ink[y*expected.stride+x],"offset tile seam");
            }
            scene.sample(instant+9s);scene.tile(grid,before);
            require(scene.galaxyField()->stats().reused && before.cells==after.cells && before.ink==after.ink,"static frame reuse");
            if(print && id==milkyWay) for(int y=0;y<full.world.height();++y) {
                for(int x=0;x<full.world.width();++x) std::cout<<char(32+full.storage[y*full.stride+x]);
                std::cout<<'\n';
            }
        } else require(!scene.galaxyField() && scene.pick({360,180})==solar::earth,"local return");
        seconds+=10;
    }
}
int main(int argc,char** argv) try {
    if(argc==3 && std::string_view(argv[1])=="--profile") {measureGalacticFrames(argv[2]);return 0;}
    using namespace galactic;
    std::array<uint32_t,225*2> sampledColors{};
    for(unsigned tone=0;tone<=224;++tone) {
        sampledColors[2*tone]=populationColor(tone,0.);
        sampledColors[2*tone+1]=populationColor(tone,1.);
    }
    std::ranges::sort(sampledColors);
    require(std::unique(sampledColors.begin(),sampledColors.end())-sampledColors.begin()==15,
        "bounded colors for batched galactic glyph draws");
    require(std::abs(parsecKm/lightYearKm-3.26156378)<1e-8,"parsec/light year");
    const auto neighbor=object(andromeda).centerPc;
    const Location a{neighbor,{3,5,7}}, b{neighbor,{3,5,7.000001}};
    require(std::abs(a.relativeKm(b).z+1e-6)<1e-12,"local offset at M31");
    require((a.relativeKm(b)+b.relativeKm(a)).length()==0,"round trip");
    require(std::abs(equatorial(0,0).x-1)<1e-12 && equatorial(90,0).y<0,"ICRS/ecliptic axes");
    require(std::abs(object(milkyWay).centerPc.length()-8200)<1e-7,"solar radius");
    require(navigationId(solar::earth,1,25544,0)==25554 && !isPick(25554),"stable satellite pick");
    solar::Navigation nav{solar::earth,4.4,0,18,1};
    for(int i=0;i<130;++i) nav.wheel(-1);
    require(nav.zoom==maxZoom,"zoom through all scales");
    nav.target(pickId(andromeda),false,0);
    require(nav.zoom==object(andromeda).zoom,"galaxy focus");
    nav.target(solar::earth,false,0);
    require(nav.zoom==solar::closeZoom(solar::earth),"earth return");
    require(starAlias(L"Sirius")==sirius && starAlias(L" hip-32349 ")==sirius &&
        starAlias(L"HIP 3234")==none,"one entry for name and HIP alias");
    require(starAlias(L"α Centauri")==alphaCen && starAlias(L"Alpha Centauri A")==alphaCenA &&
        starAlias(L"HIP 71681")==alphaCenB && starAlias(L"Alpha Centauri C")==proxima,"Alpha Centauri aliases");
    require(pickId(sirius)==firstPick+10 && pickId(giant)==firstPick+14,"preserve saved IDs");
    require(std::abs(object(proxima).centerPc.length()-1000./768.0835)<1e-10 &&
        std::abs(object(sirius).centerPc.length()-1000./379.21)<1e-10,"catalog parallax");
    require((object(barnard).centerPc-equatorial(269.448167362649,4.743738142058)*(1000./546.9887)).length()>1e-4,
        "common-epoch proper motion");
    const auto alphaA=object(alphaCenA).systemKm,alphaB=object(alphaCenB).systemKm;
    require(std::abs((alphaB-alphaA).length()/auKm-6.913)<.005 &&
        (alphaA*.54266+alphaB*.45734).length()<1e-6,"ALMA separation about barycenter");
    for(int id:{proxima,barnard,sirius,alphaCenA,alphaCenB}) {
        auto p=generator(SourceType::solarExplorer)->defaults;
        p.focusBody=solar::sun;p.galacticTarget=id;p.logDistance=object(id).zoom;p.daysPerSecond=0.;
        SolarExplorer star(p);star.sample(MediaTime{});
        require(star.pick({480,270})==pickId(id),"named star picking");
    }
    {
        auto p=generator(SourceType::solarExplorer)->defaults;
        p.focusBody=solar::sun;p.galacticTarget=alphaCen;p.logDistance=object(alphaCen).zoom;
        p.yaw=object(alphaCen).yaw;p.pitch=object(alphaCen).pitch;p.daysPerSecond=0.;
        SolarExplorer system(p);system.sample(MediaTime{});
        auto sky=system.picking().sky;
        require(sky[alphaCenA].id && sky[alphaCenB].id && !sky[alphaCen].id,"resolved binary has only two stars");
        p.logDistance=13.2;
        SolarExplorer distant(p);distant.sample(MediaTime{});
        sky=distant.picking().sky;
        require(sky[alphaCen].id && !sky[alphaCenA].id && !sky[alphaCenB].id,"one unresolved group marker");
    }
    scenes(argc>1);
    modelWorlds();
    stellarPreview();
    galacticReturn();
    std::cout<<"Scale, origins, targets and camera passed.\n";
} catch(const std::exception& e){ std::cerr<<e.what(); return 1; }
