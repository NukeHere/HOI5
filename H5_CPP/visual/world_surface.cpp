#include "distance_field.hpp"
#include "noise_field.hpp"
#include "world_surface.hpp"
#include "surface.hpp"
#include "settlements.hpp"
#include "hex_layout.hpp"
#include "shared_yards.hpp"
#include "bridge_crossings.hpp"
#include "terrain_network.hpp"
namespace hoi5::visual {
namespace {
Cell surfaceCell(Point point){
    constexpr double spacing=std::numbers::sqrt3*38.;
    const int row=int(std::floor(point.y/57.+.5));Cell best{};double distance=std::numeric_limits<double>::infinity();
    // At a fixed row only its nearest column can win. Ties use the left one.
    for(int r=row-1;r<=row+1;++r){const int q=int(std::ceil(point.x/spacing-.5*(r&1)-.5));const Point center{(q+.5*(r&1))*spacing,r*57.};
        const double dx=center.x-point.x,dy=center.y-point.y,d=dx*dx+dy*dy;if(d<distance){distance=d;best={q,r};}}
    return best;
}
}
PreparedSurface prepareWorldSurface(int width,int height,Point origin,std::span<const TileVisualInput> tiles,double pixelSize) {
    return prepareNetworkSurface(width,height,origin,tiles,pixelSize,*buildTerrainNetwork(tiles));
}
PreparedSurface prepareNetworkSurface(int width,int height,Point origin,std::span<const TileVisualInput> tiles,double pixelSize,const TerrainNetwork& network) {
    const auto count=std::size_t(width)*height;
    Raster raster(width,height);
    std::vector<float> weights(count),elevation(count),trees(count),rock(count),sand(count),snow(count),water(count),grain(count);
    const double support=38*2.2/pixelSize;
    for(const auto& tile:tiles){
        const auto center=hexCenter(tile.cell);const double cx=(center.x-origin.x)/pixelSize,cy=(center.y-origin.y)/pixelSize;
        const int x0=std::max(0,int(cx-support)),x1=std::min(width,int(cx+support)+1),y0=std::max(0,int(cy-support)),y1=std::min(height,int(cy+support)+1);
        // Adapt the game's normalised elevation to the prototype's pixel relief.
        const double z=tile.water>.55?-(2+(tile.water-.55)*50):visualLandHeight(tile);
        for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x){
            const double dx=origin.x+x*pixelSize-center.x,dy=origin.y+y*pixelSize-center.y;
            const double kernel=std::max(0.,1-(dx*dx+dy*dy)/std::pow(38*2.2,2));
            const float weight=float(kernel*kernel*kernel);
            const auto i=std::size_t(y)*width+x;weights[i]+=weight;elevation[i]+=float(z)*weight;
            // Game tree cover is a density; the sketch's .38 threshold is an
            // artistic field offset. Convert the input, keeping its selector.
            trees[i]+=float(.38+tile.trees/2.4)*weight;rock[i]+=float(tile.rock)*weight;sand[i]+=float(tile.sand)*weight;snow[i]+=float(tile.snow)*weight;
        }
    }
    for(std::size_t i=0;i<count;++i){const float divisor=std::max(weights[i],.0001f);elevation[i]/=divisor;trees[i]/=divisor;rock[i]/=divisor;sand[i]/=divisor;snow[i]/=divisor;}
    if(!network.baseHeight.empty())elevation=bicubicNoiseField(width,height,origin,pixelSize,{8,8},[&](int x,int y){return network.heightSample(x,y);});
    if(!network.ridges.empty()){
        std::vector<float> crests(count);std::vector<std::uint8_t> active(count);
        for(std::size_t i=0;i<count;++i)active[i]=elevation[i]>16;
        active=dilate(active,width,height,int(std::ceil(10./pixelSize)));
        // The separable radius-10 filter cannot carry a sample farther than
        // this expanded mask. Outside it the original mountain blend is zero.
        for(int y=0;y<height;++y)for(int x=0;x<width;++x)if(active[y*width+x])crests[y*width+x]=network.ridgeAt({origin.x+x*pixelSize,origin.y+y*pixelSize});
        crests=gaussianSmooth(crests,width,height,4./pixelSize);
        for(std::size_t i=0;i<count;++i){const float mask=std::clamp((elevation[i]-16)/55,0.f,1.f)*float(1-network.edgeBlend({origin.x+(i%width)*pixelSize,origin.y+(i/width)*pixelSize}));elevation[i]=elevation[i]*(1-mask*.58f)+crests[i]*mask*.58f;}
    }
    if(network.border)for(int y=0;y<height;++y)for(int x=0;x<width;++x){const auto i=y*width+x;const double blend=network.edgeBlend({origin.x+x*pixelSize,origin.y+y*pixelSize});rock[i]=float(rock[i]*(1-blend)+blend*.92);snow[i]=std::max(snow[i],float(blend*std::clamp((elevation[i]-175)/85,0.f,1.f)));trees[i]*=float(1-blend);}
    const auto noise=[&](Point spacing,int seed){return bicubicNoiseField(width,height,origin,pixelSize,spacing,[seed](int x,int y){return visualHash(x,y,seed);});};
    const auto coarse=noise({1920./9,1200./9},42),detailField=noise({1920./60,1200./60},43),crackField=noise({1920./45,1200./45},45);
    grain=noise({1920./700,1200./700},44);
    for(std::size_t i=0;i<count;++i){const float mountain=std::clamp((elevation[i]-16)/55,0.f,1.f);elevation[i]+=(coarse[i]-.5f)*5+(detailField[i]-.5f)*mountain*5;}
    elevation=gaussianSmooth(elevation,width,height,1.3/pixelSize);
    const auto meadowRelief=gaussianSmooth(detailField,width,height,2./pixelSize);
    int qmin=0,qmax=-1,rmin=0,rmax=-1;
    if(!tiles.empty()){qmin=qmax=tiles.front().cell.q;rmin=rmax=tiles.front().cell.r;}
    for(const auto& tile:tiles){qmin=std::min(qmin,tile.cell.q);qmax=std::max(qmax,tile.cell.q);rmin=std::min(rmin,tile.cell.r);rmax=std::max(rmax,tile.cell.r);}
    const int columns=qmax-qmin+1;
    std::vector<std::int8_t> wetCells(std::size_t(std::max(0,columns))*std::max(0,rmax-rmin+1),-1);
    std::vector<std::int8_t> buildingCells(wetCells.size(),-1);
    std::vector<float> buildingCoverage(wetCells.size());
    for(const auto& tile:tiles){
        const auto i=(tile.cell.r-rmin)*columns+tile.cell.q-qmin;wetCells[i]=tile.water>.55;
        for(int b=0;b<14;++b)if(tile.area[b]>0&&(buildingCells[i]<0||tile.area[b]>tile.area[buildingCells[i]])){buildingCells[i]=std::int8_t(b);buildingCoverage[i]=float(std::clamp(tile.area[b],0.,1.));}
    }
    const auto wetAt=[&](Cell cell)->int{if(cell.q<qmin||cell.q>qmax||cell.r<rmin||cell.r>rmax)return -1;return wetCells[(cell.r-rmin)*columns+cell.q-qmin];};
    std::vector<float> coastDistance(count);
    std::vector<Cell> pixelCells(count);std::vector<std::uint8_t> wetMask(count);
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        const auto i=std::size_t(y)*width+x;const auto cell=surfaceCell({x*pixelSize+origin.x,y*pixelSize+origin.y});pixelCells[i]=cell;
        const int wet=wetAt(cell);wetMask[i]=wet<0?elevation[i]<0:wet!=0;
    }
    const auto toWater=squaredDistance(wetMask,width,height,true),toLand=squaredDistance(wetMask,width,height,false);
    for(std::size_t i=0;i<count;++i){const double distance=std::min(1000.,std::max(0.,std::sqrt(wetMask[i]?toLand[i]:toWater[i])-.5)*pixelSize);coastDistance[i]=float(wetMask[i]?-distance:distance);}
    const auto originalDistance=coastDistance;
    // Open the water with a round brush, then extend the land slightly. Only
    // water is reduced: smoothing can never flood an existing land hex.
    constexpr double coastRadius=18;
    std::vector<std::uint8_t> waterCore(count),openedWater(count);
    for(std::size_t i=0;i<count;++i)waterCore[i]=wetMask[i]&&toLand[i]*pixelSize*pixelSize>coastRadius*coastRadius;
    const auto toCore=squaredDistance(waterCore,width,height,true);
    for(std::size_t i=0;i<count;++i)openedWater[i]=wetMask[i]&&toCore[i]*pixelSize*pixelSize<=coastRadius*coastRadius;
    const auto toOpenedWater=squaredDistance(openedWater,width,height,true),toOpenedLand=squaredDistance(openedWater,width,height,false);
    for(std::size_t i=0;i<count;++i){const double distance=std::min(1000.,std::max(0.,std::sqrt(openedWater[i]?toOpenedLand[i]:toOpenedWater[i])-.5)*pixelSize);coastDistance[i]=float(openedWater[i]?-distance:distance);}
    coastDistance=gaussianSmooth(coastDistance,width,height,6./pixelSize);
    for(std::size_t i=0;i<count;++i)coastDistance[i]=std::max(originalDistance[i],coastDistance[i]+3.f);
    std::vector<float> roadMask(count),bridgeSeed(count),riverLevels(count),riverMask(count);
    std::vector<Rgba> info(count);std::vector<Point> flow(count);std::vector<std::uint8_t> grid(count),shoreClear(count);
    const auto heightAt=[&](int x,int y){return elevation[std::clamp(y,0,height-1)*width+std::clamp(x,0,width-1)];};
    for(int y=0;y<height;++y)for(int x=0;x<width;++x){
        const auto i=std::size_t(y)*width+x;
        const double gx=(heightAt(x+1,y)-heightAt(x-1,y))*.5,gy=(heightAt(x,y+1)-heightAt(x,y-1))*.5;
        const Point global{x*pixelSize+origin.x,y*pixelSize+origin.y};const auto cell=pixelCells[i];const auto center=hexCenter(cell);
        auto stream=network.streamAt(global);
        const bool occupied=network.protectedCells.contains({cell.q,cell.r});
        if(occupied)stream.distance=1e30;
        const double seaDistance=coastDistance[i],sea=std::clamp(.5-seaDistance/1.4,0.,1.);
        const double join=std::max(14-std::abs(seaDistance-stream.distance),0.)/14;
        const double distance=std::min(seaDistance,stream.distance)-join*join*3.5;
        water[i]=float(std::clamp(.5-distance/1.4,0.,1.));
        const double river=std::clamp(.5-stream.distance/1.4,0.,1.)*(1-sea)*stream.river;
        const double depth=std::clamp(-seaDistance/150,0.,1.),shore=std::exp(-std::max(distance,0.)/9)*(1-water[i]);
        const double detail=detailField[i];
        std::array<double,3> color{119,133,77};const std::array<double,3> stone{125,121,106},beach{173,157,107},ice{218,223,212};
        for(int c=0;c<3;++c){
            color[c]=color[c]*(1-rock[i])+stone[c]*rock[i];
            color[c]+=(detail-.5)*12+(grain[i]-.5)*(12+rock[i]*30)+std::sin(elevation[i]*.35+detail*2.5)*rock[i]*2.2;
            color[c]-=std::exp(-std::abs(crackField[i]-.49)*65)*rock[i]*8;
            color[c]=color[c]*(1-shore*.65)+beach[c]*shore*.65;
            color[c]=color[c]*(1-sand[i]*.65)+beach[c]*sand[i]*.65;
            color[c]=color[c]*(1-snow[i])+ice[c]*snow[i];
            const double seaColor=std::array{53.,121.,127.}[c]*(1-depth)+std::array{20.,52.,72.}[c]*depth;
            const double waterColor=seaColor*(1-river)+std::array{48.,107.,111.}[c]*river;
            color[c]=color[c]*(1-water[i])+waterColor*water[i];
            raster.color[i][c]=std::uint8_t(std::clamp(color[c],0.,255.));
        }
        raster.color[i][3]=std::uint8_t(water[i]*255);
        double ground=std::max(std::max(0.f,elevation[i]),float(std::clamp(seaDistance,0.,1.5)))*std::clamp(seaDistance/10,0.,1.);
        const double riverLevel=std::max(0.,std::min(stream.level,double(elevation[i])-1.6));
        const double bank=std::clamp((12-stream.distance)/12,0.,1.)*(1-sea);
        const double target=riverLevel+std::clamp(stream.distance/10,0.,1.)*2.1;
        ground=ground*(1-bank)+std::min(ground,target)*bank;
        raster.elevation[i]=float(ground*(1-water[i])+riverLevel*river*water[i]);
        raster.elevation[i]+=(meadowRelief[i]-.5f)*1.5f*(1-rock[i])*(1-water[i]);
        info[i]={std::uint8_t(river*255),std::uint8_t(depth*255),0,0};flow[i]=stream.distance<1e20?Point{stream.across,stream.along}:global;
        roadMask[i]=float(std::clamp(3-network.roadDistance(global),0.,1.)*(1-sea));
        bridgeSeed[i]=roadMask[i]*float(river);riverLevels[i]=float(riverLevel);riverMask[i]=float(river);
        shoreClear[i]=distance<9||roadMask[i]>.01;
        const double dx=std::abs(global.x-center.x),dy=std::abs(global.y-center.y),limit=std::sqrt(3.)*19;
        if((!network.border||network.edgeDistance(global)<0)&&std::min(std::abs(dx-limit),std::abs(.5*dx+std::sqrt(3.)*.5*dy-limit))<.45)grid[i]=150;
    }
    if(std::any_of(roadMask.begin(),roadMask.end(),[](float coverage){return coverage>0;})){
        const auto bridgeZone=gaussianSmooth(bridgeSeed,width,height,2./pixelSize);
        for(std::size_t i=0;i<count;++i){const float road=roadMask[i],deck=road*std::max(riverMask[i],std::clamp(bridgeZone[i]*4,0.f,1.f)),rails=deck*std::clamp(1-std::abs(road-.65f)*4,0.f,1.f);
            for(int c=0;c<3;++c){double color=raster.color[i][c]*(1-road)+std::array{150,143,117}[c]*road;color=color*(1-deck)+std::array{145,153,148}[c]*deck+rails*20;raster.color[i][c]=std::uint8_t(std::clamp(color,0.,255.));}
            raster.elevation[i]+=road*.18f;raster.elevation[i]=raster.elevation[i]*(1-deck)+std::max(raster.elevation[i],riverLevels[i]+4.5f)*deck+rails*.9f;
            water[i]*=1-road;raster.color[i][3]=std::uint8_t(water[i]*255);info[i][2]=std::uint8_t(road*255);info[i][3]=std::uint8_t(deck*255);
        }
    }
    SurfaceWorld world(std::move(raster));
    if(pixelSize>1){
        for(std::size_t i=0;i<count;++i){
            world.surface.elevation[i]/=float(pixelSize);
            const float probability=std::clamp((trees[i]-.38f)*2.4f,0.f,1.f);
            const auto cell=pixelCells[i];const int building=cell.q>=qmin&&cell.q<=qmax&&cell.r>=rmin&&cell.r<=rmax?buildingCells[(cell.r-rmin)*columns+cell.q-qmin]:-1;
            const float forest=building>=0?0:(1-std::exp(-1.42f*probability))*(1-water[i]);
            for(int c=0;c<3;++c)world.surface.color[i][c]=std::uint8_t(world.surface.color[i][c]*(1-forest)+std::array{55,83,45}[c]*forest);
            if(building>=0){
                const auto center=hexCenter(cell);const double distance=std::hypot(origin.x+(i%width)*pixelSize-center.x,origin.y+(i/width)*pixelSize-center.y);
                const double coverage=buildingCoverage[(cell.r-rmin)*columns+cell.q-qmin],radius=31*std::sqrt(std::max(.08,coverage));
                const double amount=.24*std::clamp((radius-distance)/6,0.,1.)*(1-water[i])*std::min(1.,coverage/.35);
                const std::array<int,3> tint=building==9?std::array{148,145,93}:building==1?std::array{151,106,73}:building==10?std::array{111,100,77}:std::array{151,158,150};
                for(int c=0;c<3;++c)world.surface.color[i][c]=std::uint8_t(world.surface.color[i][c]*(1-amount)+tint[c]*amount);
            }
        }
        world.groundColor=world.surface.color;applySurfaceDamage(world,origin,pixelSize,tiles);
        return {std::move(world),std::move(info),std::move(flow),std::move(grid),origin,pixelSize};
    }
    auto ground=world.surface.elevation;
    std::vector<std::uint8_t> clear=std::move(shoreClear);
    for(const auto& tile:tiles){
        bool built=false;for(double area:tile.area)built|=area>0;
        if(!built)continue;
        const auto center=hexCenter(tile.cell);
        for(int y=std::max(0,int(center.y-origin.y-42));y<std::min(height,int(center.y-origin.y+43));++y)
            for(int x=std::max(0,int(center.x-origin.x-42));x<std::min(width,int(center.x-origin.x+43));++x)
                if(insideHex({x+origin.x,y+origin.y},tile.cell))clear[y*width+x]=1;
    }
    // Enumerate candidates by global bins rather than chunk RNG: a tree crossing
    // two cached regions has one shape and one birth position in both regions.
    for(int by=int(std::floor((origin.y-8)/8));by<=int(std::floor((origin.y+height+8)/8));++by)
        for(int bx=int(std::floor((origin.x-8)/8));bx<=int(std::floor((origin.x+width+8)/8));++bx){
            const int cx=bx*8+int(visualHash(bx,by,17)*8)-int(origin.x),cy=by*8+int(visualHash(bx,by,27)*8)-int(origin.y);
            if(cx<0||cy<0||cx>=width||cy>=height)continue;
            const int i=cy*width+cx;
            if(clear[i]||water[i]>.02||elevation[i]>69||visualHash(bx,by,37)>std::max(0.f,trees[i]-.38f)*2.4)continue;
            const int radius=4+int(visualHash(bx,by,47)*4),id=int(world.objects.size());
            world.objects.push_back({"tree",{double(cx),double(cy)},{cx-radius,cy-radius,cx+radius+1,cy+radius+1},int(visualHash(bx,by,77)*1e9)});
            stampCrown(world.surface,ground,cx,cy,radius,visualHash(bx,by,57)*2*std::numbers::pi,-8+visualHash(bx,by,67)*18,grain,world.ids,id);
        }
    // scene.py's small rounded outcrops: relief and material, without adding
    // mountain mesh polygons. Global bins keep the same rocks across chunks.
    for(int by=int(std::floor((origin.y-5)/26));by<=int(std::floor((origin.y+height+5)/26));++by)
        for(int bx=int(std::floor((origin.x-5)/26));bx<=int(std::floor((origin.x+width+5)/26));++bx){
            const int cx=bx*26+int(visualHash(bx,by,81)*26)-int(origin.x),cy=by*26+int(visualHash(bx,by,82)*26)-int(origin.y);
            if(cx<0||cy<0||cx>=width||cy>=height)continue;
            const int center=cy*width+cx;if(elevation[center]<32||clear[center]||water[center]>.02)continue;
            const int radius=2+int(visualHash(bx,by,83)*3);const double amplitude=.8+visualHash(bx,by,84)*1.6,variation=-12+visualHash(bx,by,85)*26;
            for(int oy=-radius;oy<=radius;++oy)for(int ox=-radius;ox<=radius;++ox){
                const int x=cx+ox,y=cy+oy;if(x<0||y<0||x>=width||y>=height)continue;
                const int i=y*width+x;const double d=std::pow(double(ox)/radius,2)+std::pow(oy/(radius*.75),2);
                const float top=ground[i]+float(std::pow(std::max(0.,1-d),.65)*amplitude);
                if(d>=1||top<=world.surface.elevation[i]||clear[i]||water[i]>.02)continue;
                for(int c=0;c<3;++c)world.groundColor[i][c]=world.surface.color[i][c]=std::uint8_t(std::clamp(std::array{122,118,105}[c]+variation,0.,255.));
                world.groundHeight[i]=world.surface.elevation[i]=top;world.ids[i]=-1;
            }
        }
    std::vector<FacilityPlacement> facilities;
    std::vector<int> wetPrefix(std::size_t(width+1)*(height+1));
    for(int y=0;y<height;++y)for(int x=0;x<width;++x)wetPrefix[(y+1)*(width+1)+x+1]=(water[y*width+x]>.02)+wetPrefix[y*(width+1)+x+1]+wetPrefix[(y+1)*(width+1)+x]-wetPrefix[y*(width+1)+x];
    const auto dryPlot=[&](std::array<int,4> box){
        const int x0=std::clamp(int(std::floor(box[0]-origin.x)),0,width),x1=std::clamp(int(std::ceil(box[2]-origin.x)),0,width);
        const int y0=std::clamp(int(std::floor(box[1]-origin.y)),0,height),y1=std::clamp(int(std::ceil(box[3]-origin.y)),0,height);
        return wetPrefix[y1*(width+1)+x1]-wetPrefix[y0*(width+1)+x1]-wetPrefix[y1*(width+1)+x0]+wetPrefix[y0*(width+1)+x0]==0;
    };
    for(const auto& tile:tiles){
        const auto center=hexCenter(tile.cell);
        if(center.x<origin.x+48||center.y<origin.y+48||center.x>=origin.x+width-48||center.y>=origin.y+height-48)continue;
        std::vector<std::pair<std::string,double>> active;for(int b=2;b<14;++b)if(tile.area[b]>0)active.push_back({std::string(buildingKinds[b]),tile.area[b]});
        const bool town=tile.area[0]>0||tile.area[1]>0;
        std::vector<FacilityPlacement> coastal;
        if(tile.area[4]>0){
            const auto total=active.size();const double scale=(total==1&&!town?.42:std::min(.23,.42/std::sqrt(double(total)+int(town))))*coverageScale(tile.area[4]);
            if(auto pose=portPose(water,width,height,center,scale,38,origin,tile.cell)){
                coastal.push_back(pose->facility);
                std::erase_if(active,[](const auto& item){return item.first=="port";});
            }
        }
        auto packed=packFacilities(tile.cell,std::move(active),town,std::move(coastal),dryPlot);
        facilities.insert(facilities.end(),packed.begin(),packed.end());
    }
    std::vector<std::array<int,4>> plots;for(const auto& item:facilities)plots.push_back(facilityBounds(item));
    for(std::size_t index=0;index<facilities.size();++index)if(facilities[index].kind=="port"){
        const auto freePose=[&](const FacilityPlacement& pose){const auto box=facilityBounds(pose);for(std::size_t other=0;other<plots.size();++other)if(other!=index){const auto b=plots[other];if(box[0]<b[2]+1&&box[2]+1>b[0]&&box[1]<b[3]+1&&box[3]+1>b[1])return false;}return true;};
        if(freePose(facilities[index]))continue;
        for(double scale=facilities[index].scale;scale>=.1;scale*=.85)if(auto pose=portPose(water,width,height,hexCenter(facilities[index].cell),scale,38,origin,facilities[index].cell,freePose)){
            facilities[index]=pose->facility;plots[index]=facilityBounds(facilities[index]);break;
        }
    }
    groupFacilities(facilities);
    const auto serviceLanes=paintSharedYards(world,origin,facilities,tiles);
    std::vector<float> lateRoads(serviceLanes.begin(),serviceLanes.end());
    paintBridgeCrossings(world,lateRoads,riverMask,riverLevels,info);
    ground=world.groundHeight;std::fill(lateRoads.begin(),lateRoads.end(),0.f);
    for(auto facility:facilities){
        const auto art=resizeFacility(rotateFacility(facilityBase(facility.kind,facility.mergeSize==1),facility.angle),facility.scale);
        const int object=world.stampFacility(facility.kind,{facility.center.x-origin.x,facility.center.y-origin.y},art);
        if(object>=0){world.objects[object].seed=int(visualHash(facility.cell.q,facility.cell.r,int(std::find(buildingKinds.begin(),buildingKinds.end(),facility.kind)-buildingKinds.begin())+17)*1e9);world.objects[object].ownerCell=facility.cell;}
    }
    for(std::size_t i=0;i<serviceLanes.size();++i)world.reserved[i]|=serviceLanes[i]||roadMask[i]>.05;
    for(const auto& tile:tiles){
        if(tile.area[0]<=0&&tile.area[1]<=0)continue;
        const auto center=hexCenter(tile.cell);const Point local{center.x-origin.x,center.y-origin.y};
        if(local.x<48||local.y<48||local.x>=width-48||local.y>=height-48)continue;
        const int seed=int(visualHash(tile.cell.q,tile.cell.r,12)*100000);
        if(tile.area[0]>0&&tile.area[1]>0){
            const double fraction=tile.area[0]/(tile.area[0]+tile.area[1]);
            paintScaledTown(world,{{local.x-8,local.y-6},22,tile.population*fraction,true,seed},ground,water,tile.cell,origin,&lateRoads);
            paintScaledTown(world,{{local.x+15,local.y+15},14,tile.population*(1-fraction),false,seed+21},ground,water,tile.cell,origin,&lateRoads);
        }else{
            const bool modern=tile.area[0]>0;
            paintScaledTown(world,{local,modern?30.:24.,tile.population,modern,seed},ground,water,tile.cell,origin,&lateRoads);
        }
    }
    paintBridgeCrossings(world,lateRoads,riverMask,riverLevels,info);
    applySurfaceDamage(world,origin,pixelSize,tiles);
    // Dry object pixels can reuse the water-only flow coordinates. Keep the
    // near material data in the existing textures and persistent chunk cache;
    // no additional sampler, GPU allocation or zoom-triggered CPU bake is needed.
    for(std::size_t i=0;i<world.ids.size();++i){
        const int id=world.ids[i];if(id<0||world.surface.color[i][3]>0)continue;
        const auto& object=world.objects[id];if(object.health<.9f)continue;
        const int material=object.kind=="tree"?1:object.kind=="city"?2:object.kind=="village"?3:object.kind=="industry"?4:5;
        info[i][3]=std::uint8_t(material);
        const auto& b=object.bounds;
        flow[i]={(double(i%width)+.5-b[0])/std::max(1,b[2]-b[0]),(double(i/width)+.5-b[1])/std::max(1,b[3]-b[1])};
    }
    return {std::move(world),std::move(info),std::move(flow),std::move(grid),origin};
}
}
