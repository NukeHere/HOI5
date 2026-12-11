#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../visual/prototype_core.hpp"
#include "../visual/raster.hpp"
#include "../visual/facilities.hpp"
#include "../visual/surface.hpp"
#include "../visual/surface_world.hpp"
#include "../visual/resample.hpp"
#include "../visual/settlements.hpp"
#include "../visual/rotate.hpp"
#include "../visual/hex_layout.hpp"
#include "../visual/world_surface.hpp"
#include "../visual/distance_field.hpp"
#include "../visual/air_history.hpp"
#include "../visual/noise_field.hpp"
#include "../visual/shared_yards.hpp"
#include "../visual/terrain_network.hpp"
#include "../visual/bridge_crossings.hpp"
#include "../world_generation.hpp"
#include <cassert>
#include <fstream>
#include <filesystem>
#include <set>
int main(int argc,char** argv){
    using namespace hoi5::visual;
    // Fixed composition: coverage changes scale linearly without moving another
    // facility onto its footprint. Keep the 100% maximum unchanged.
    for(double area:{.01,.5,1.}){
        const auto placement=packFacilities({3,3},{{"industry",area}},false);
        assert(placement.size()==1);
        assert(std::abs(placement[0].scale-.42*(.5+.5*area))<1e-12);
    }

    if(argc==2){
        std::filesystem::create_directories(argv[1]);
        const auto noise=bicubicNoiseField(32,24,{0,0},1,{4,3},[](int x,int y){return visualHash(x,y,17);});
        std::ofstream out(std::filesystem::path(argv[1])/"noise.f32",std::ios::binary);out.write(reinterpret_cast<const char*>(noise.data()),noise.size()*sizeof(float));
    }
    std::vector<std::uint8_t> dot(25);dot[12]=1;const auto distances=squaredDistance(dot,5,5,true);assert(distances[0]==8&&distances[12]==0&&distances[11]==1);
    TerrainNetwork network;
    network.ridges={{{10,10},{60,55},45,16},{{50,5},{20,55},36,6},{{400,400},{500,480},80,10}};network.index();
    const auto referenceRidges=ridgeField(64,64,{},network.ridges);
    for(int y=0;y<64;++y)for(int x=0;x<64;++x)assert(std::abs(referenceRidges[y*64+x]-network.ridgeAt({double(x),double(y)}))<1e-5);
    TerrainNetwork riverNetwork;riverNetwork.streams={{{130,0},{130,230},0,230,230,15,0}};riverNetwork.index();
    const auto riverCenter=riverNetwork.streamAt({130,80}),riverRight=riverNetwork.streamAt({137,80}),riverDown=riverNetwork.streamAt({130,100});
    assert(riverCenter.distance<0&&riverCenter.across==0&&riverRight.across==7&&riverDown.along-riverCenter.along==20);
    Raster raster(12,10);
    raster.rectangle({2,3,7,8},{120,80,40,255},5);
    int opaque=0;for(auto c:raster.color)opaque+=c[3]!=0;
    assert(opaque==36);
    const auto resized=raster.resized(24,20);
    assert(resized.elevation[10*24+10]==5);
    const std::array samples{SurfaceSample{{0,0},20,.7f},SurfaceSample{{65,0},80,.2f}};
    const auto whole=interpolateSurface(120,40,{0,0},samples);
    const auto chunk=interpolateSurface(60,40,{60,0},samples);
    for(int y=0;y<40;++y)for(int x=0;x<60;++x)
        assert(std::abs(whole.elevation[y*120+x+60]-chunk.elevation[y*60+x])<1e-5);
    assert(crownPixel(0,0,6,.7).relief>8);
    assert(crownPixel(6,6,6,.7).relief==0);
    Raster hillside(128,96);
    for(int y=0;y<96;++y)for(int x=0;x<128;++x){hillside.color[y*128+x]={120,130,80,0};hillside.elevation[y*128+x]=float(x)*.25f;}
    SurfaceWorld world(std::move(hillside));
    const int factory=world.stampFacility("industry",{64,48},facilityBase("industry"));
    assert(factory==0);
    for(std::size_t i=0;i<world.ids.size();++i)if(world.ids[i]==factory)
        assert(world.surface.elevation[i]>world.objects[factory].terrainMax);
    const auto unburned=world.groundColor;
    ScorchLayer scorch(128,96,unburned);
    scorch.hit({64,48},21,world.groundColor);
    const auto once=world.groundColor;
    for(int i=0;i<100;++i)scorch.hit({64,48},21,world.groundColor);
    assert(world.groundColor==once&&world.groundColor.front()==unburned.front());
    scorch.reset(world.groundColor);assert(world.groundColor==unburned);
    std::mt19937 rng(12);
    const auto uniform=[&](double a,double b){return std::uniform_real_distribution<double>(a,b)(rng);};
    const auto integer=[&](int a,int b){return std::uniform_int_distribution<int>(a,b-1)(rng);};
    const Town town{{64,48},40,10000000,true,12};
    const auto streets=townStreets(town,uniform);assert(streets.size()==9&&streets[0].size()==70);
    std::array clusters{FacilityPlacement{"industry",{2,2}},FacilityPlacement{"industry",{3,2}},FacilityPlacement{"industry",{4,2}},FacilityPlacement{"warehouse",{2,3}}};
    groupFacilities(clusters);assert(clusters[0].mergeSize==3&&clusters[2].group==clusters[0].group&&clusters[3].mergeSize==1);
    std::vector<float> coast(512*512);
    for(int y=0;y<512;++y)for(int x=0;x<512;++x)coast[y*512+x]=float(std::clamp((260.-x)/12,0.,1.));
    const auto port=portPose(coast,512,512,{250,250});
    assert(port&&port->pierWater>.7&&port->quayLand>.7);
    std::vector<TileVisualInput> landscape;
    for(int r=-3;r<10;++r)for(int q=-3;q<10;++q){TileVisualInput tile{};tile.cell={q,r};tile.elevation=.5;tile.ridge=.2;tile.trees=.8;tile.rock=.2;landscape.push_back(tile);}
    const auto left=prepareWorldSurface(256,256,{0,0},landscape);
    const auto right=prepareWorldSurface(256,256,{64,0},landscape);
    for(int y=100;y<150;++y)for(int x=100;x<160;++x){
        const auto a=y*256+x,b=y*256+x-64;
        assert(left.world.surface.color[a]==right.world.surface.color[b]);
        assert(std::abs(left.world.surface.elevation[a]-right.world.surface.elevation[b])<1e-5);
    }
    const auto streamLeft=prepareNetworkSurface(256,256,{0,0},landscape,1,riverNetwork),streamRight=prepareNetworkSurface(256,256,{64,0},landscape,1,riverNetwork);
    for(int y=80;y<140;++y)for(int x=110;x<150;++x){const int a=y*256+x,b=y*256+x-64;
        assert(streamLeft.world.surface.color[a]==streamRight.world.surface.color[b]);
        assert(std::abs(streamLeft.world.surface.elevation[a]-streamRight.world.surface.elevation[b])<1e-5);
        assert(streamLeft.flow[a].x==streamRight.flow[b].x&&streamLeft.flow[a].y==streamRight.flow[b].y);
    }
    TerrainNetwork bridgeNetwork=riverNetwork;bridgeNetwork.roads={{{20,115},{230,115}}};bridgeNetwork.index();
    const auto bridgeSurface=prepareNetworkSurface(256,256,{0,0},landscape,1,bridgeNetwork);
    const auto crossing=115*256+130;assert(bridgeSurface.waterInfo[crossing][3]>200);
    assert(bridgeSurface.world.surface.color[crossing][3]<5);
    assert(bridgeSurface.world.groundHeight[crossing]>riverNetwork.streamAt({130,115}).level+4);
    // A later industrial lane must retain coverage over the river, even though
    // its dry pavement is painted after the original global road pass.
    Raster laneBase(256,256);std::fill(laneBase.color.begin(),laneBase.color.end(),Rgba{110,130,80,0});std::fill(laneBase.elevation.begin(),laneBase.elevation.end(),15.f);
    for(int y=0;y<256;++y)for(int x=97;x<=109;++x){laneBase.color[y*256+x]={45,105,110,255};laneBase.elevation[y*256+x]=4;}
    SurfaceWorld laneWorld(std::move(laneBase));
    std::array<FacilityPlacement,2> laneSites{};for(int n=0;n<2;++n){laneSites[n].kind="farms";laneSites[n].cell={n+1,2};laneSites[n].center=hexCenter(laneSites[n].cell);laneSites[n].mergeSize=2;laneSites[n].group=0;}
    const auto serviceMask=paintSharedYards(laneWorld,{0,0},laneSites,{});const int serviceCrossing=114*256+103;assert(serviceMask[serviceCrossing]);
    std::vector<float> serviceRoad(serviceMask.begin(),serviceMask.end()),testRiver(256*256),testLevel(256*256,4);std::vector<Rgba> bridgeInfo(256*256);
    for(int y=0;y<256;++y)for(int x=97;x<=109;++x)testRiver[y*256+x]=1;
    paintBridgeCrossings(laneWorld,serviceRoad,testRiver,testLevel,bridgeInfo);
    assert(laneWorld.surface.color[serviceCrossing][3]==0&&laneWorld.groundHeight[serviceCrossing]>=8.5&&bridgeInfo[serviceCrossing][3]==255);
    Raster townBase(256,256);std::fill(townBase.color.begin(),townBase.color.end(),Rgba{110,130,80,0});std::fill(townBase.elevation.begin(),townBase.elevation.end(),15.f);
    std::vector<float> townWater(256*256),townRoads(256*256);
    for(int y=0;y<256;++y)for(int x=125;x<=136;++x){townWater[y*256+x]=1;townBase.color[y*256+x]={45,105,110,255};townBase.elevation[y*256+x]=4;}
    SurfaceWorld riverTown(std::move(townBase));const auto townGround=riverTown.groundHeight;
    paintScaledTown(riverTown,{hexCenter({2,2}),30,1e6,true,17},townGround,townWater,Cell{2,2},{0,0},&townRoads);
    paintBridgeCrossings(riverTown,townRoads,townWater,testLevel,bridgeInfo);int urbanCrossings=0;
    for(std::size_t i=0;i<townRoads.size();++i)if(townWater[i]&&townRoads[i]>.5f){++urbanCrossings;assert(riverTown.surface.color[i][3]<128&&riverTown.groundHeight[i]>6);}
    assert(urbanCrossings>4);
    std::vector<TileVisualInput> drainage;
    for(int r=0;r<=10;++r)for(int q=0;q<7;++q){TileVisualInput tile{};tile.cell={q,r};tile.elevation=.85-r*.05;tile.water=r==10;drainage.push_back(tile);}
    drainage[10].area[8]=.5;
    const auto drainageNetwork=buildTerrainNetwork(drainage);assert(!drainageNetwork->streams.empty());
    for(const auto& segment:drainageNetwork->streams)assert(segment.levelB<=segment.levelA);
    // Real seeded worlds have a connected large water body plus small lakes,
    // and river tributaries actually meet an already generated channel.
    hoi5::WorldGenerator generator(50,42);std::vector<TileVisualInput> campaign;
    int wetCount=0;std::set<std::pair<int,int>> wetCells;
    for(int r=0;r<50;++r)for(int q=0;q<50;++q){const auto t=generator.generate(q,r);TileVisualInput tile{};tile.cell={q,r};tile.elevation=t.elevation;tile.ridge=t.ridge;tile.water=t.water;campaign.push_back(tile);if(t.water>.55){++wetCount;wetCells.insert({q,r});}}
    assert(wetCount>100&&wetCount<1250);int largest=0,small=0;
    while(!wetCells.empty()){std::vector<Cell> todo{{wetCells.begin()->first,wetCells.begin()->second}};wetCells.erase(wetCells.begin());
        for(std::size_t n=0;n<todo.size();++n)for(auto cell:hexNeighbors(todo[n]))if(wetCells.erase({cell.q,cell.r}))todo.push_back(cell);
        largest=std::max(largest,int(todo.size()));small+=todo.size()<=8;
    }
    assert(largest>60&&small>0);
    const auto campaignNetwork=buildTerrainNetwork(campaign);int tributaries=0,riverCount=0;
    for(const auto& segment:campaignNetwork->streams){assert(segment.levelB<=segment.levelA);if(segment.along==0){++riverCount;tributaries+=segment.tributary;assert(campaignNetwork->streamAt(segment.a).distance<-2.5);}
        if(segment.tributary&&std::abs(segment.along+segment.length-segment.total)<1e-5){double gap=1e30;for(const auto& other:campaignNetwork->streams){if(&other==&segment||other.total==segment.total)continue;const double dx=other.b.x-other.a.x,dy=other.b.y-other.a.y,t=std::clamp(((segment.b.x-other.a.x)*dx+(segment.b.y-other.a.y)*dy)/(other.length*other.length),0.,1.);gap=std::min(gap,std::hypot(segment.b.x-other.a.x-dx*t,segment.b.y-other.a.y-dy*t));}assert(gap<1e-5);}
    }
    assert(riverCount>=6&&tributaries>=1);
    // Mountain summits no longer repeat the logical hex-centre lattice.
    int offLattice=0;for(const auto& ridge:campaignNetwork->ridges){const auto c=hexCenter(hexAt(ridge.a));offLattice+=std::hypot(c.x-ridge.a.x,c.y-ridge.a.y)>5;}
    assert(offLattice>int(campaignNetwork->ridges.size())*.8);
    std::vector<TileVisualInput> island;
    for(int r=-2;r<7;++r)for(int q=-2;q<7;++q){TileVisualInput tile{};tile.cell={q,r};tile.elevation=.1;tile.water=1;island.push_back(tile);}
    auto dry=std::find_if(island.begin(),island.end(),[](auto& tile){return tile.cell==Cell{2,2};});
    dry->water=0;dry->elevation=.27;dry->grass=1;dry->area[10]=.4;
    const auto shore=prepareWorldSurface(256,224,{0,0},island);
    const auto dryCenter=hexCenter({2,2});
    assert(shore.world.groundColor[int(std::nearbyint(dryCenter.y))*256+int(std::nearbyint(dryCenter.x))][3]==0);
    for(std::size_t i=0;i<shore.world.ids.size();++i)if(shore.world.ids[i]>=0)assert(shore.world.groundColor[i][3]==0);
    SurfaceWorld settlement(Raster(128,96));
    std::vector<float> flat(128*96),roads(flat.size()),water(flat.size());
    for(int y=0;y<96;++y)for(int x=0;x<128;++x)if(x%20<2||y%20<2)roads[y*128+x]=1;
    const int houses=paintTown(settlement,town,flat,roads,water,uniform,integer);assert(houses>10);
    for(std::size_t i=0;i<roads.size();++i)if(roads[i]>0)assert(settlement.ids[i]==-1);
    SurfaceWorld denseTown(Raster(256,224));std::vector<float> cityGround(256*224),cityWater(cityGround.size());
    const int denseHouses=paintScaledTown(denseTown,{{128,112},30,10000000,true,12},cityGround,cityWater);
    assert(denseHouses>60);
    FlightHistory actualFlights;const std::array flight{FlightInput{42,{0,0},{100,30},.3,10,0}};
    FlightHistory crowded;std::vector<FlightInput> formation;for(int n=0;n<20;++n)formation.push_back({std::uint64_t(100+n),{0,0},{150,114},0,10,0});crowded.update(1,formation);assert(crowded.records.size()==3);
    formation.push_back({300,{0,0},{150,114},0,10,0,true});formation.push_back({301,{0,0},{150,114},0,10,0,true});crowded.update(2,formation);assert(crowded.records.size()==5);
    FlightInput falling{941,{0,0},{30,40},1.,1.7,-1,true};
    falling.falling=true;
    const auto higher=flightPose(falling,1.3),lower=flightPose(falling,2.4);
    assert(higher.visible && lower.visible && higher.position.y>lower.position.y);
    assert(!flightPose(falling,2.8).visible);
    FlightInput helicopterAttack{942,{0,0},{100,0},0.,3.8,-1,true};
    helicopterAttack.maneuver=FlightManeuver::hover;
    const auto hover=flightPose(helicopterAttack,1.4);
    const auto held=flightPose(helicopterAttack,2.92);
    const auto retreat=flightPose(helicopterAttack,3.55);
    assert(retreat.visible && retreat.position.x<held.position.x && retreat.position.y>held.position.y);
    const auto leftMount=helicopterHardpoint(hover,0),rightMount=helicopterHardpoint(hover,1);
    assert(hover.visible && held.position.x==hover.position.x && hover.position.x<helicopterAttack.to.x);
    assert(leftMount.x==hover.position.x && rightMount.x==hover.position.x && leftMount.y>hover.position.y && rightMount.y<hover.position.y);
    helicopterAttack.maneuver=FlightManeuver::strafing;
    assert(flightPose(helicopterAttack,2.1).position.x>flightPose(helicopterAttack,1.4).position.x);
    FlightHistory rotaryHistory;const std::array rotary{FlightInput{999,{0,0},{150,114},0,10,0,true}};rotaryHistory.update(2,rotary);assert(rotaryHistory.records.size()==1&&rotaryHistory.records.begin()->second.strips[0].empty());
    actualFlights.update(2,flight);const auto emitted=actualFlights.records.at(42).strips[0].front();
    actualFlights.update(3,flight);const auto frozen=actualFlights.records.at(42).strips[0].front();
    assert(emitted.x==frozen.x&&emitted.y==frozen.y&&emitted.birth==frozen.birth);
    assert(flightPose(flight[0],2).forward.x>0&&flightPose(flight[0],8).forward.x<0);
    actualFlights.update(8,flight);assert(actualFlights.records.at(42).strips[0].size()<=130);
    actualFlights.update(18,{});assert(actualFlights.records.empty());
    FlightHistory resumedFlights;const std::array resumed{FlightInput{9,{0,0},{100,0},-1,4}};
    resumedFlights.update(0,resumed);assert(resumedFlights.records.at(9).strips[0].size()>5);
    for(int circles=0;circles<=3;++circles){
        const FlightInput curved{37,{0,0},{100,30},0,2,circles};const auto route=flightRoute(curved);
        const double hitTime=route.duration*(route.tangent+route.radius*route.angle)/route.length;
        const auto hit=flightPose(curved,hitTime);assert(std::hypot(hit.position.x-curved.to.x,hit.position.y-curved.to.y)<1e-8);
        for(double distance:{route.tangent,route.tangent+route.radius*route.arc}){
            const double time=distance/route.length*route.duration;
            const auto before=flightPose(curved,time-1e-6),after=flightPose(curved,time+1e-6);
            assert(std::hypot(before.position.x-after.position.x,before.position.y-after.position.y)<.001);
            assert(before.forward.x*after.forward.x+before.forward.y*after.forward.y>.999999);
        }
        const auto end=flightPose(curved,route.duration-1e-6);assert(std::hypot(end.position.x-curved.from.x,end.position.y-curved.from.y)<.001);
    }
    std::vector<std::pair<std::string,double>> requests;
    for(int b=2;b<14;++b)requests.push_back({std::string(buildingKinds[b]),.3});
    const auto packed=packFacilities({2,2},requests,true);assert(packed.size()==12);
    SurfaceWorld mixed(Raster(256,224));
    for(const auto& item:packed){const auto art=resizeFacility(facilityBase(item.kind),item.scale);assert(mixed.stampFacility(item.kind,item.center,art)>=0);}
    for(std::size_t a=0;a<mixed.objects.size();++a)for(std::size_t b=a+1;b<mixed.objects.size();++b){
        const auto x=mixed.objects[a].bounds,y=mixed.objects[b].bounds;
        assert(!(x[0]<y[2]&&x[2]>y[0]&&x[1]<y[3]&&x[3]>y[1]));
    }
    const auto plots=mixed.reserved;
    std::vector<float> mixedGround(256*224),mixedWater(mixedGround.size());
    assert(paintScaledTown(mixed,{hexCenter({2,2}),30,10000000,true,12},mixedGround,mixedWater)>0);
    for(std::size_t i=0;i<plots.size();++i)if(plots[i]&&mixed.ids[i]>=0)assert(mixed.objects[mixed.ids[i]].kind!="city");
    auto mixedLandscape=landscape;
    for(auto& tile:mixedLandscape){tile.trees=0;if(tile.cell==Cell{2,2}){tile.area.fill(.2);tile.population=10000000;}}
    const auto fullMixed=prepareWorldSurface(256,224,{0,0},mixedLandscape);
    int materialPixels=0;
    for(std::size_t i=0;i<fullMixed.world.ids.size();++i){
        const int id=fullMixed.world.ids[i];if(id<0||fullMixed.world.surface.color[i][3]>0)continue;
        const auto& object=fullMixed.world.objects[id];if(object.health<.9f)continue;
        const int expected=object.kind=="tree"?1:object.kind=="city"?2:object.kind=="village"?3:object.kind=="industry"?4:5;
        assert(fullMixed.waterInfo[i][3]==expected);
        assert(fullMixed.flow[i].x>=0&&fullMixed.flow[i].x<=1&&fullMixed.flow[i].y>=0&&fullMixed.flow[i].y<=1);
        ++materialPixels;
    }
    assert(materialPixels>100);

    std::set<std::string> represented;for(const auto& object:fullMixed.world.objects)represented.insert(object.kind);
    for(auto kind:buildingKinds)assert(represented.contains(std::string(kind)));
    auto coastMixed=mixedLandscape;
    for(auto& tile:coastMixed)if(tile.cell.q>=3){tile.water=1;tile.elevation=.1;tile.area.fill(0);}
    const auto coastalMixed=prepareWorldSurface(256,224,{0,0},coastMixed);
    std::set<std::string> coastalKinds;const SurfaceObject* coastalPortObject=nullptr;
    for(const auto& object:coastalMixed.world.objects){coastalKinds.insert(object.kind);if(object.kind=="port")coastalPortObject=&object;}
    for(auto kind:buildingKinds)assert(coastalKinds.contains(std::string(kind)));
    assert(coastalPortObject&&coastalPortObject->ownerCell==Cell(2,2));
    for(std::size_t a=0;a<coastalMixed.world.objects.size();++a)for(std::size_t b=a+1;b<coastalMixed.world.objects.size();++b){
        const auto& leftObject=coastalMixed.world.objects[a];const auto& rightObject=coastalMixed.world.objects[b];
        const auto facility=[](const auto& object){return object.kind!="tree"&&object.kind!="city"&&object.kind!="village";};
        if(!facility(leftObject)||!facility(rightObject))continue;
        const auto x=leftObject.bounds,y=rightObject.bounds;
        assert(!(x[0]<y[2]&&x[2]>y[0]&&x[1]<y[3]&&x[3]>y[1]));
    }
    for(std::size_t i=0;i<coastalMixed.world.ids.size();++i)if(coastalMixed.world.ids[i]>=0&&coastalMixed.world.reserved[i]){
        const auto& object=coastalMixed.world.objects[coastalMixed.world.ids[i]];assert(object.kind!="city"&&object.kind!="village");
    }
    std::vector<float> coastWater(coastalMixed.world.groundColor.size());
    for(std::size_t i=0;i<coastWater.size();++i)coastWater[i]=coastalMixed.world.groundColor[i][3]/255.f;
    const auto portFit=portPose(coastWater,256,224,hexCenter({2,2}),.42/std::sqrt(13.),38,{},Cell{2,2});
    assert(portFit&&portFit->pierWater>.7&&portFit->quayLand>.7);
    auto portCluster=coastMixed;
    for(auto& tile:portCluster)if(tile.cell==Cell{2,1}||tile.cell==Cell{2,3}){tile.area[4]=.1;tile.health[4]=tile.cell.r==1?.2:1.;}
    const auto clusteredPorts=prepareWorldSurface(256,224,{0,0},portCluster);
    int portCount=0;bool damagedPort=false;
    for(const auto& object:clusteredPorts.world.objects)if(object.kind=="port"){++portCount;damagedPort|=object.ownerCell==Cell{2,1}&&object.health<.3;}
    assert(portCount==3&&damagedPort);
    for(int angle=0;angle<360;angle+=60){
        const auto center=hexCenter({2,2});const double radians=angle*std::numbers::pi/180.;
        std::vector<float> shoreMask(256*224);
        for(int y=0;y<224;++y)for(int x=0;x<256;++x){const double signedDistance=(x-center.x)*std::cos(radians)+(y-center.y)*std::sin(radians)-32;shoreMask[y*256+x]=float(std::clamp(.5+signedDistance/4,0.,1.));}
        for(double scale:{.42,.42/std::sqrt(13.)}){const auto fit=portPose(shoreMask,256,224,center,scale,38,{},Cell{2,2});assert(fit&&fit->pierWater>.7&&fit->quayLand>.7);}
    }
    std::vector<FacilityPlacement> shared{{"industry",{1,2},hexCenter({1,2}),.42},{"industry",{2,2},hexCenter({2,2}),.42}};
    groupFacilities(shared);SurfaceWorld yards(Raster(256,224));
    const auto laneMask=paintSharedYards(yards,{},shared,{});
    const int joinX=int((shared[0].center.x+shared[1].center.x)*.5),joinY=int(shared[0].center.y);
    assert(laneMask[joinY*256+joinX]&&yards.surface.color[joinY*256+joinX]==Rgba({151,151,131,0}));
    std::vector<TileVisualInput> smallPlots(2);for(int i=0;i<2;++i){smallPlots[i].cell=shared[i].cell;smallPlots[i].area[8]=.1;}
    SurfaceWorld partialYards(Raster(256,224));paintSharedYards(partialYards,{},shared,smallPlots);
    int fullFloor=0,partialFloor=0;for(std::size_t i=0;i<yards.surface.color.size();++i){fullFloor+=yards.surface.color[i][0]!=0;partialFloor+=partialYards.surface.color[i][0]!=0;}
    assert(partialFloor>0&&partialFloor<fullFloor*.55);
    const auto untouched=hexCenter(shared[0].cell);assert(partialYards.surface.color[(int(untouched.y)-29)*256+int(untouched.x)]==Rgba({0,0,0,0}));
    auto blasted=landscape;
    auto centre=std::find_if(blasted.begin(),blasted.end(),[](auto& tile){return tile.cell==Cell{2,2};});
    centre->area[8]=.4;centre->health[8]=.15;centre->scars.push_back({1,hexCenter({2,2}),2,0});
    const auto onceBurned=prepareWorldSurface(256,224,{0,0},blasted);
    for(int i=0;i<32;++i)centre->scars.push_back({std::uint64_t(i+2),hexCenter({2,2}),2,double(i)});
    const auto repeatedBurn=prepareWorldSurface(256,224,{0,0},blasted);
    assert(onceBurned.world.groundColor==repeatedBurn.world.groundColor);
    bool ruinedFactory=false,burnedTree=false;
    for(const auto& object:repeatedBurn.world.objects){ruinedFactory|=object.kind=="industry"&&object.health<.3;burnedTree|=object.kind=="tree"&&object.health<.3;}
    assert(ruinedFactory&&burnedTree);
    for(auto kind:{"port","airbase","fieldHelipad","fortification","farms","mine","industry","warehouse","supplyDepot","refinery","fuelStorage","oilGasRig"}){
        const auto art=facilityBase(kind);
        int pixels=0;for(auto c:art.color)pixels+=c[3]!=0;
        assert(pixels>100&&art.width==96&&art.height==80);
        if(argc==2){
            std::filesystem::create_directories(argv[1]);
            const auto path=std::filesystem::path(argv[1])/kind;
            std::ofstream rgba(path.string()+".rgba",std::ios::binary);
            rgba.write(reinterpret_cast<const char*>(art.color.data()),art.color.size()*sizeof(Rgba));
            std::ofstream heights(path.string()+".height",std::ios::binary);
            heights.write(reinterpret_cast<const char*>(art.elevation.data()),art.elevation.size()*sizeof(float));
            const auto scaled=resizeFacility(art,.42);
            std::ofstream scaledRgba(path.string()+".scaled.rgba",std::ios::binary);
            scaledRgba.write(reinterpret_cast<const char*>(scaled.color.data()),scaled.color.size()*sizeof(Rgba));
            std::ofstream scaledHeight(path.string()+".scaled.height",std::ios::binary);
            scaledHeight.write(reinterpret_cast<const char*>(scaled.elevation.data()),scaled.elevation.size()*sizeof(float));
            for(int angle=15;angle<360;angle+=15){
            const auto rotated=resizeFacility(rotateFacility(art,angle),.42);
            const auto prefix=path.string()+".angle"+std::to_string(angle);
            std::ofstream rotatedRgba(prefix+".rgba",std::ios::binary);
            rotatedRgba.write(reinterpret_cast<const char*>(rotated.color.data()),rotated.color.size()*sizeof(Rgba));
            std::ofstream rotatedHeight(prefix+".height",std::ios::binary);
            rotatedHeight.write(reinterpret_cast<const char*>(rotated.elevation.data()),rotated.elevation.size()*sizeof(float));
            }
        }
    }
    for(int r=0;r<20;++r)for(int q=0;q<20;++q){
        const Cell cell{q,r};const auto point=hexCenter(cell);
        assert(hexAt(point)==cell&&insideHex(point,cell));
    }
    const auto smooth=gaussianSmooth(std::vector<float>(63,7.f),9,7,2.);
    for(float value:smooth)assert(std::abs(value-7.f)<.00001f);
    TrailHistory history;history.update(4,1920,1200);
    const auto old=history.strips[0].front();history.update(5,1920,1200);
    assert(history.strips[0].front().x==old.x&&history.strips[0].front().y==old.y);
    history.update(1000,1920,1200);
    for(const auto& s:history.strips)assert(s.size()<=65);
    assert(scorchCoverage(100,56)==0);
    const auto base=std::array<std::uint8_t,3>{120,130,80};
    float coverage=0;for(int i=0;i<100;++i)coverage=std::max(coverage,scorchCoverage(0,56));
    assert(scorchedColor(base,coverage)==scorchedColor(base,scorchCoverage(0,56)));
}
