#include "surface_map.hpp"
#include "surface_renderer.hpp"
#include "terrain_network.hpp"
#include "chunk_disk_cache.hpp"
#include <bit>
#include <future>
#include <chrono>
#include <cstdlib>
namespace hoi5::visual {
struct SurfaceSceneSnapshot {
    std::vector<TileVisualInput> tiles;int size{};std::uint64_t campaignSeed{};const void* identity{};WorldVisualState visualState;
    std::uint64_t materialRevision{},layoutRevision{};
};
struct SurfaceMap::Impl {
    // Keep the 144-pixel shadow neighbourhood, but amortise it over a larger
    // reusable interior instead of regenerating most pixels in adjacent jobs.
    static constexpr int side=384,halo=144,extent=side+halo*2;
    static constexpr int prefetchRings=3,gpuChunkBudget=320;
    const unsigned workerLimit=std::getenv("HOI5_VISUAL_WORKERS")?unsigned(std::clamp(std::atoi(std::getenv("HOI5_VISUAL_WORKERS")),1,4)):std::clamp(std::thread::hardware_concurrency()/3,1u,4u);
    struct Entry {std::unique_ptr<SurfaceRenderer::Chunk> gpu;std::uint64_t signature{},lastFrame{};};
    struct Pending {std::pair<int,int> key;std::uint64_t signature{};std::future<PreparedSurface> work;bool background=false;};
    SurfaceSceneSnapshot snapshot;
    double snapshotTick=-1;
    std::chrono::steady_clock::time_point refreshed;
    std::chrono::steady_clock::time_point snapshotStarted;
    SurfaceRenderer renderer;
    SurfaceDiskCache disk;
    std::size_t backgroundCursor{};
    std::map<std::pair<int,int>,Entry> chunks;
    struct Job {std::vector<TileVisualInput> data;std::uint64_t signature;Point origin;};
    std::map<std::pair<int,int>,Job> jobs;
    std::uint64_t jobsMaterial{};const TerrainNetwork* jobsGeometry{};
    std::vector<Pending> pending;
    std::vector<std::future<PreparedSurface>> retired;
    std::future<PreparedSurface> overviewWork;
    std::shared_ptr<const TerrainNetwork> geometry;
    std::future<std::shared_ptr<TerrainNetwork>> geometryWork;
    std::vector<std::future<std::shared_ptr<TerrainNetwork>>> retiredGeometry;
    std::unique_ptr<SurfaceRenderer::Chunk> overview;
    std::uint64_t frame{},seed{},geometryRevision{},pendingGeometryRevision{};
    std::uint64_t overviewRevision{};std::chrono::steady_clock::time_point overviewRequested;
    const void* worldIdentity{};
public:
    explicit Impl(const std::filesystem::path& shaderDirectory):renderer(shaderDirectory),disk(shaderDirectory.parent_path()){}
    const std::string& gpuName()const{return renderer.gpuName();}
    bool hasOverview()const{return bool(overview);}
    void setAirLayers(const sf::Texture& trails,const sf::Texture& planes,const sf::View& camera){renderer.setAirLayers(trails,planes,camera);}
    bool draw(SurfaceSceneSnapshot& world,sf::RenderTarget& target,const sf::View& camera,float seconds,const hoi5::Settings& options) {
        using Clock=std::chrono::steady_clock;
        static std::ofstream profile=[] {const char* path=std::getenv("HOI5_VISUAL_PROFILE");return path?std::ofstream(path):std::ofstream{};}();
        const auto started=Clock::now();int uploads=0,queuedCount=0;
        const float sun=-(options.sunAngle+(options.movingSun?std::floor(seconds*12)/12*.18f:0));

        ++frame;
        const auto queueOverview=[&]{
            if(overviewWork.valid())retired.push_back(std::move(overviewWork));
            auto all=world.tiles;
            const double nativeWidth=(world.size+.5)*std::sqrt(3.)*38+916,nativeHeight=world.size*57+916;
            const double pixelSize=std::max(2.,std::max(nativeWidth,nativeHeight)/1024.);
            overviewWork=std::async(std::launch::async,[all=std::move(all),nativeWidth,nativeHeight,pixelSize,geometry=geometry]{return prepareNetworkSurface(int(std::ceil(nativeWidth/pixelSize)),int(std::ceil(nativeHeight/pixelSize)),{-458,-458},all,pixelSize,*geometry);});
            overviewRevision=world.materialRevision;overviewRequested=std::chrono::steady_clock::now();
        };
        if(worldIdentity!=world.identity||seed!=world.campaignSeed){
            for(auto& task:pending)retired.push_back(std::move(task.work));pending.clear();
            if(overviewWork.valid())retired.push_back(std::move(overviewWork));
            if(geometryWork.valid())retiredGeometry.push_back(std::move(geometryWork));
            chunks.clear();jobs.clear();jobsGeometry=nullptr;overview.reset();worldIdentity=world.identity;seed=world.campaignSeed;
            disk.configure(seed,world.size);backgroundCursor=0;
            if(std::getenv("HOI5_CACHE_TRACE"))std::clog<<"Visual cache directory: "<<disk.root()<<'\n';
            pendingGeometryRevision=world.layoutRevision;geometry.reset();geometryWork=std::async(std::launch::async,[all=world.tiles]{return buildTerrainNetwork(all);});
        }
        const auto ready=[](auto& work){return work.wait_for(std::chrono::seconds(0))==std::future_status::ready;};
        for(auto it=retiredGeometry.begin();it!=retiredGeometry.end();)if(ready(*it)){it->get();it=retiredGeometry.erase(it);}else ++it;
        if(geometryWork.valid()&&ready(geometryWork)){geometry=geometryWork.get();geometryRevision=pendingGeometryRevision;queueOverview();}
        if(geometry&&geometryRevision!=world.layoutRevision&&!geometryWork.valid()){pendingGeometryRevision=world.layoutRevision;geometryWork=std::async(std::launch::async,[all=world.tiles]{return buildTerrainNetwork(all);});}
        for(auto it=retired.begin();it!=retired.end();)if(ready(*it)){it->get();it=retired.erase(it);}else ++it;
        if(overviewWork.valid()&&ready(overviewWork)){overview=renderer.upload(overviewWork.get(),sun);++uploads;}
        if(geometry&&!overviewWork.valid()&&overviewRevision!=world.materialRevision&&std::chrono::steady_clock::now()-overviewRequested>std::chrono::milliseconds(500))queueOverview();
        for(auto it=pending.begin();it!=pending.end();)if(ready(it->work)){
            // A burst of completed CPU jobs must not upload several large
            // textures and shadow maps in the same interactive frame.
            if(!it->background && uploads>=1){++it;continue;}
            auto prepared=it->work.get();if(!it->background){chunks[it->key]={renderer.upload(prepared,sun),it->signature,frame};++uploads;}it=pending.erase(it);
        }else ++it;
        if(!overview)return false;
        const auto uploaded=Clock::now();
        std::vector<GroundScar> effects;for(const auto& effect:world.visualState.effects)if(seconds>=effect.birth&&seconds-effect.birth<60)effects.push_back(effect);
        renderer.draw(target,*overview,{{0,0},{overview->width,overview->heightPixels}},seconds,false,options.visualLighting,0,-1,{},world.size,sun,options.visualWind,effects);
        const auto overviewDrawn=Clock::now();
        // All zoom levels use the same material/height renderer. Far views need
        // only the coarse whole-map surface, never the former flat hex colours.
        constexpr double scale=90./38.;
        const bool coarse=target.getSize().x/camera.getSize().x<options.detailZoom;
        if(jobsMaterial!=world.materialRevision || jobsGeometry!=geometry.get()) {
            jobs.clear();jobsMaterial=world.materialRevision;jobsGeometry=geometry.get();
        }
        const auto makeJob=[&](std::pair<int,int> key)->const Job& {
            if(auto cached=jobs.find(key);cached!=jobs.end())return cached->second;
            const auto [cx,cy]=key;const Point origin{double(cx*side-halo),double(cy*side-halo)};
            std::vector<TileVisualInput> data;std::uint64_t signature=1469598103934665603ull;
            const auto hash=[&](std::uint64_t value){signature^=value;signature*=1099511628211ull;};
            hash(geometry->fieldRevision);const auto roadSignature=geometry->roadSignatures.find(key);hash(roadSignature==geometry->roadSignatures.end()?0:roadSignature->second);
            const int r0=std::max(0,int(std::floor((origin.y-150)/57))),r1=std::min(world.size-1,int(std::ceil((origin.y+extent+150)/57)));
            for(int r=r0;r<=r1;++r){
                const int q0=std::max(0,int(std::floor((origin.x-150)/(std::sqrt(3.)*38)-.5*(r&1))));
                const int q1=std::min(world.size-1,int(std::ceil((origin.x+extent+150)/(std::sqrt(3.)*38)-.5*(r&1))));
                for(int q=q0;q<=q1;++q){
                    auto input=world.tiles[r*world.size+q];hash(std::uint64_t(r*world.size+q));
                    for(double field:{input.elevation,input.ridge,input.trees,input.grass,input.rock,input.sand,input.snow,input.water})hash(std::bit_cast<std::uint64_t>(field));
                    for(const auto& scar:input.scars){hash(scar.id);hash(scar.kind);hash(std::bit_cast<std::uint64_t>(scar.position.x));hash(std::bit_cast<std::uint64_t>(scar.position.y));}
                    hash(std::uint64_t(std::min(210.,16+6*std::sqrt(std::max(0.,input.population)/10000)))/16);
                    for(int b=0;b<14;++b){hash(input.area[b]>0?1+std::uint64_t(input.area[b]*100):0);hash(std::uint64_t(input.health[b]*100));}data.push_back(std::move(input));
                }
            }
            return jobs.emplace(key,Job{std::move(data),signature,origin}).first->second;
        };
        const auto queue=[&](std::pair<int,int> key,std::vector<TileVisualInput> data,std::uint64_t signature,Point origin,bool background){
            pending.push_back({key,signature,std::async(std::launch::async,[data=std::move(data),origin,signature,key,geometry=geometry,disk=disk]{
#ifdef _WIN32
                SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
#endif
                if(auto cached=disk.load(key,signature,origin,extent,extent)){if(std::getenv("HOI5_CACHE_TRACE"))std::clog<<"Visual cache disk hit "<<key.first<<','<<key.second<<'\n';return std::move(*cached);}
                auto result=prepareNetworkSurface(extent,extent,origin,data,1,*geometry);disk.save(key,signature,result);return result;
            }),background});++queuedCount;
        };
        const auto background=[&]{
            if(pending.size()>=1||disk.root().empty())return;
            const int columns=int(std::ceil(((world.size+.5)*std::sqrt(3.)*38+38)/side))+1,rows=int(std::ceil((world.size*57.+38)/side))+1;
            for(int checks=0;checks<8&&backgroundCursor<std::size_t(columns)*rows;++checks){
                const std::pair key{int(backgroundCursor%columns)-1,int(backgroundCursor/columns)-1};++backgroundCursor;
                const auto& [data,signature,origin]=makeJob(key);if(data.empty()||disk.contains(key,signature))continue;
                queue(key,data,signature,origin,true);break;
            }
        };
        // Zooming out never fills/evicts the GPU detail cache with a different
        // set of overview-centre chunks. An idle worker warms disk-only chunks.
        if(coarse){background();return true;}
        const auto prefetchSize=camera.getSize();
        const auto half=prefetchSize*.5f,low=camera.getCenter()-half,high=camera.getCenter()+half;
        const int x0=int(std::floor((low.x-100)/scale/side)),x1=int(std::floor((high.x-100)/scale/side));
        const int y0=int(std::floor((-100-high.y)/scale/side)),y1=int(std::floor((-100-low.y)/scale/side));
        bool complete=true;std::vector<std::pair<int,int>> visible;
        std::vector<std::pair<int,int>> candidates;
        // Keep three complete rings ready beyond the viewport, including the
        // corners. Nearest rings must finish before remote speculative work.
        for(int y=y0-prefetchRings;y<=y1+prefetchRings;++y)
            for(int x=x0-prefetchRings;x<=x1+prefetchRings;++x)candidates.emplace_back(x,y);
        const auto priority=[&](auto key){const int ring=std::max({x0-key.first,key.first-x1,y0-key.second,key.second-y1,0});return double(ring)*1e9+std::pow(key.first-(x0+x1)*.5,2)+std::pow(key.second-(y0+y1)*.5,2);};
        std::stable_sort(candidates.begin(),candidates.end(),[&](auto a,auto b){return priority(a)<priority(b);});
        for(const auto [cx,cy]:candidates){
            const bool onScreen=cx>=x0&&cx<=x1&&cy>=y0&&cy<=y1;
            const std::pair key{cx,cy};const auto& [snapshot,signature,origin]=makeJob(key);
            if(snapshot.empty()&&!geometry->intersects(origin,extent))continue;
            if(onScreen)visible.push_back(key);auto found=chunks.find(key);
            if(found!=chunks.end())found->second.lastFrame=frame;
            if(found==chunks.end()||found->second.signature!=signature){
                if(onScreen)complete=false;
                const bool queued=std::any_of(pending.begin(),pending.end(),[&](const auto& task){return task.key==key;});
                if(!queued&&pending.size()<workerLimit)queue(key,snapshot,signature,origin,false);
            }
        }
        const auto scheduled=Clock::now();
        // Retain every ready detailed region while its neighbours load. A
        // missing/stale neighbour never demotes the whole viewport to overview.
        if(!coarse)for(auto key:visible){const auto cached=chunks.find(key);if(cached!=chunks.end())renderer.draw(target,*cached->second.gpu,{{halo,halo},{side,side}},seconds,true,options.visualLighting,0,-1,{},world.size,sun,options.visualWind,effects);}
        while(chunks.size()>gpuChunkBudget){
            auto oldest=std::min_element(chunks.begin(),chunks.end(),[](const auto& a,const auto& b){return a.second.lastFrame<b.second.lastFrame;});
            if(oldest->second.lastFrame==frame)break;chunks.erase(oldest);
        }
        if(complete)background();
        if(profile){const auto ms=[](auto a,auto b){return std::chrono::duration<double,std::milli>(b-a).count();};profile<<frame<<','<<ms(started,uploaded)<<','<<ms(uploaded,overviewDrawn)<<','<<ms(overviewDrawn,scheduled)<<','<<ms(scheduled,Clock::now())<<','<<uploads<<','<<queuedCount<<','<<pending.size()<<','<<chunks.size()<<','<<visible.size()<<'\n';profile.flush();}
        return coarse||complete;
    }
};
SurfaceMap::SurfaceMap(const std::filesystem::path& directory):impl(std::make_unique<Impl>(directory)){}
SurfaceMap::~SurfaceMap()=default;
const std::string& SurfaceMap::gpuName()const{return impl->gpuName();}
bool SurfaceMap::hasOverview()const{return impl->hasOverview();}
void SurfaceMap::setAirLayers(const sf::Texture& trails,const sf::Texture& planes,const sf::View& camera){impl->setAirLayers(trails,planes,camera);}
bool SurfaceMap::snapshotNeeded(const void* identity,std::uint64_t seed,int size,double tick,std::uint64_t revision)const{
    const auto& s=impl->snapshot;
    const bool needed=s.identity!=identity||s.campaignSeed!=seed||s.size!=size||impl->snapshotTick!=tick||s.visualState.revision!=revision||std::chrono::steady_clock::now()-impl->refreshed>std::chrono::seconds(1);
    if(needed)impl->snapshotStarted=std::chrono::steady_clock::now();return needed;
}
void SurfaceMap::installSnapshot(std::vector<TileVisualInput> tiles,int size,std::uint64_t seed,const void* identity,double tick,std::uint64_t revision,std::span<const GroundScar> effects){
    const auto copied=std::chrono::steady_clock::now();
    static std::ofstream profile=[] {const char* path=std::getenv("HOI5_SNAPSHOT_PROFILE");return path?std::ofstream(path):std::ofstream{};}();
    std::uint64_t material=1469598103934665603ull;
    const auto hash=[&](std::uint64_t value){material^=value;material*=1099511628211ull;};
    hash(revision);
    for(const auto& tile:tiles) {
        hash(std::uint64_t(std::min(210.,16+6*std::sqrt(std::max(0.,tile.population)/10000)))/16);
        for(int b=0;b<14;++b){hash(tile.area[b]>0?1+std::uint64_t(tile.area[b]*100):0);hash(std::uint64_t(tile.health[b]*100));}
    }
    std::uint64_t layout=1469598103934665603ull;for(const auto& tile:tiles){bool built=false;for(double area:tile.area)built|=area>0;layout^=built;layout*=1099511628211ull;}
    impl->snapshot.layoutRevision=layout;
    impl->snapshot.materialRevision=material;
    impl->snapshot.tiles=std::move(tiles);impl->snapshot.size=size;impl->snapshot.campaignSeed=seed;impl->snapshot.identity=identity;impl->snapshot.visualState.revision=revision;
    impl->snapshot.visualState.effects.assign(effects.begin(),effects.end());impl->snapshotTick=tick;impl->refreshed=std::chrono::steady_clock::now();
    if(profile.is_open())profile<<size<<','<<std::chrono::duration<double,std::milli>(copied-impl->snapshotStarted).count()<<','<<std::chrono::duration<double,std::milli>(impl->refreshed-copied).count()<<'\n';
}
bool SurfaceMap::drawSnapshot(sf::RenderTarget& target,const sf::View& camera,float seconds,const hoi5::Settings& options){return impl->draw(impl->snapshot,target,camera,seconds,options);}
}
