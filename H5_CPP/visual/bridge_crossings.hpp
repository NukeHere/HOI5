#pragma once
#include "surface_world.hpp"
namespace hoi5::visual {
// All road producers use the same deck treatment, including later-painted
// industrial lanes and settlement streets. Coverage must remain uncut by water.
inline void paintBridgeCrossings(SurfaceWorld& world,std::span<const float> roads,
        std::span<const float> river,std::span<const float> level,std::span<Rgba> info){
    const int w=world.surface.width,h=world.surface.height;std::vector<float> seed(roads.size());
    bool crossing=false;for(std::size_t i=0;i<seed.size();++i){seed[i]=roads[i]*river[i];crossing|=seed[i]>0;}
    if(!crossing)return;
    const auto zone=gaussianSmooth(seed,w,h,2);
    for(std::size_t i=0;i<roads.size();++i){if(world.ids[i]>=0)continue;const float road=roads[i],deck=road*std::max(river[i],std::clamp(zone[i]*4,0.f,1.f));if(deck<=.001f)continue;
        const float rails=deck*std::clamp(1-std::abs(road-.65f)*4,0.f,1.f);
        for(int c=0;c<3;++c)world.groundColor[i][c]=world.surface.color[i][c]=std::uint8_t(std::clamp(world.surface.color[i][c]*(1-deck)+std::array{145,153,148}[c]*deck+rails*20.,0.,255.));
        world.groundHeight[i]=world.surface.elevation[i]=world.surface.elevation[i]*(1-deck)+std::max(world.surface.elevation[i],level[i]+4.5f)*deck+rails*.9f;
        world.groundColor[i][3]=world.surface.color[i][3]=std::uint8_t(world.surface.color[i][3]*(1-road*river[i]));
        info[i][2]=std::max(info[i][2],std::uint8_t(road*255));info[i][3]=std::max(info[i][3],std::uint8_t(deck*255));
    }
}
}
