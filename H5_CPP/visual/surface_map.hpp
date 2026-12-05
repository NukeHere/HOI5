#pragma once
#include "world_surface.hpp"
#include "../settings.hpp"
#include <SFML/Graphics.hpp>
#include <filesystem>
#include <memory>
namespace hoi5::visual {
class SurfaceMap {
    struct Impl;std::unique_ptr<Impl> impl;
    bool snapshotNeeded(const void*,std::uint64_t,int,double,std::uint64_t)const;
    void installSnapshot(std::vector<TileVisualInput>,int,std::uint64_t,const void*,double,std::uint64_t,std::span<const GroundScar>);
    bool drawSnapshot(sf::RenderTarget&,const sf::View&,float,const hoi5::Settings&);
public:
    explicit SurfaceMap(const std::filesystem::path& shaders);
    ~SurfaceMap();
    const std::string& gpuName()const;
    bool hasOverview()const;
    void setAirLayers(const sf::Texture& trails,const sf::Texture& planes,const sf::View& camera);
    template<class World> bool draw(World& world,sf::RenderTarget& target,const sf::View& camera,float seconds,const hoi5::Settings& options){
        if(snapshotNeeded(world.tiles.data(),world.campaignSeed,world.size,world.botHours,world.visualState.revision)){
            std::vector<TileVisualInput> data;data.reserve(world.tiles.size());
            for(int r=0;r<world.size;++r)for(int q=0;q<world.size;++q){
                const auto& tile=world.tiles[r*world.size+q];const auto& n=tile.natural;
                TileVisualInput input{{q,r},n.elevation,n.ridge,n.trees,n.grass,n.rock,n.sand,n.snow,std::max(n.water,double(tile.water!=0)),tile.population};
                if(n.water+n.trees+n.grass+n.rock+n.sand+n.snow==0){input.elevation=input.water>.5?.1:.4;input.grass=input.water>.5?0:1;}
                for(int b=0;b<14;++b){input.area[b]=tile.buildings[b].area;input.health[b]=tile.buildings[b].health;}
                if(auto scars=world.visualState.scars.find(r*world.size+q);scars!=world.visualState.scars.end())input.scars=scars->second;
                data.push_back(std::move(input));
            }
            const std::vector<GroundScar> effects(world.visualState.effects.begin(),world.visualState.effects.end());
            installSnapshot(std::move(data),world.size,world.campaignSeed,world.tiles.data(),world.botHours,world.visualState.revision,effects);
        }
        return drawSnapshot(target,camera,seconds,options);
    }
};
}
