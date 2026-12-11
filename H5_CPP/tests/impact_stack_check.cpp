#include "../visual/surface_renderer.hpp"
#include <stdexcept>
int main(int argc,char** argv) try {
    if(argc<3)return 2;
    const std::filesystem::path output=argv[2];std::filesystem::create_directories(output);
    sf::RenderTexture target({768,672});
    constexpr float scale=90.f/38.f;
    target.setView(sf::View({100+128*scale,-100-112*scale},{256*scale,224*scale}));
    hoi5::visual::SurfaceRenderer renderer(argv[1]);
    std::vector<hoi5::visual::TileVisualInput> tiles;
    for(int r=0;r<5;++r)for(int q=0;q<5;++q){hoi5::visual::TileVisualInput tile;tile.cell={q,r};tile.elevation=.4;tile.grass=1.;tiles.push_back(tile);}
    const auto prepared=hoi5::visual::prepareWorldSurface(256,224,{0,0},tiles);
    auto chunk=renderer.upload(prepared,.72f);
    int maximumDifference=0;
    for(int kind:{2,3})for(float age:{25.f,43.f}) {
        const auto render=[&](int count) {
            std::vector<hoi5::visual::GroundScar> effects;
            for(int i=0;i<count;++i)effects.push_back({std::uint64_t(i+1),hoi5::visual::hexCenter({2,2}),kind,0.});
            target.clear({18,24,31});renderer.draw(target,*chunk,{{0,0},{256,224}},age,false,true,0,-1,{},5,.72f,true,effects);
            target.display();return target.getTexture().copyToImage();
        };
        const auto bare=render(0),single=render(1),salvo=render(16);
        int changed=0,localMaximum=0;
        for(unsigned y=0;y<single.getSize().y;++y)for(unsigned x=0;x<single.getSize().x;++x) {
            const auto one=single.getPixel({x,y}),many=salvo.getPixel({x,y});
            changed+=one!=bare.getPixel({x,y});
            localMaximum=std::max({localMaximum,std::abs(int(one.r)-many.r),std::abs(int(one.g)-many.g),std::abs(int(one.b)-many.b)});
        }
        const std::string prefix="kind-"+std::to_string(kind)+"-age-"+std::to_string(int(age));
        if(!single.saveToFile(output/(prefix+"-single.png")) || !salvo.saveToFile(output/(prefix+"-salvo.png")))return 1;
        std::cout<<prefix<<": changed="<<changed<<" salvo_difference="<<localMaximum<<'\n';
        if(changed<50)throw std::runtime_error("Blast comparison did not cover a ground mark");
        maximumDifference=std::max(maximumDifference,localMaximum);
    }
    if(maximumDifference>1)throw std::runtime_error("Repeated simultaneous blast decals darken already darkened terrain");
    {
        std::vector<hoi5::visual::GroundScar> effects{{1,{64,112},3,0.}};
        for(int i=0;i<16;++i)effects.push_back({std::uint64_t(i+2),{400,112},3,0.});
        const auto image=[&](int width) {
            target.clear({18,24,31});renderer.draw(target,*chunk,{{0,0},{width,224}},25.f,false,true,0,-1,{},5,.72f,true,effects);
            target.display();return target.getTexture().copyToImage();
        };
        const auto whole=image(256),cropped=image(128);int seam=0;
        for(unsigned y=10;y<whole.getSize().y-10;++y)for(unsigned x=10;x<whole.getSize().x/2-10;++x) {
            const auto a=whole.getPixel({x,y}),b=cropped.getPixel({x,y});
            seam=std::max({seam,std::abs(int(a.r)-b.r),std::abs(int(a.g)-b.g),std::abs(int(a.b)-b.b)});
        }
        if(seam>1)throw std::runtime_error("Blast selection changes at rectangular render crop boundary");
        std::cout<<"Overlapping explosion selection is consistent across chunk crops: "<<seam<<'\n';
    }
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
