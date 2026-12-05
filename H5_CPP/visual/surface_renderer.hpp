#pragma once
#include "world_surface.hpp"
#include <SFML/Graphics.hpp>
#include <SFML/OpenGL.hpp>
#ifdef near
#undef near
#endif
#ifdef far
#undef far
#endif
#include <filesystem>
#include <memory>
#include <fstream>
#include <iostream>
#include <chrono>
#include <cstdlib>
namespace hoi5::visual {
class SurfaceRenderer {
    sf::Shader terrainShader,shadowShader,borderShader;
    sf::Texture empty;
    std::string gpu;
    const sf::Texture* airTrails{},*airPlanes{};
    sf::Glsl::Vec2 airOrigin,airSize;
    static constexpr const char* vertex=R"GLSL(#version 330 compatibility
out vec2 uv;
void main(){gl_Position=gl_ModelViewProjectionMatrix*gl_Vertex;uv=(gl_TextureMatrix[0]*gl_MultiTexCoord0).xy;}
)GLSL";
public:
    struct Chunk {
        sf::Texture color,height,grid,info,flow;
        std::unique_ptr<sf::RenderTexture> shadow;
        Point origin;int width{},heightPixels{};
        float shadowSun=std::numeric_limits<float>::quiet_NaN();
        double pixelSize=1;
    };
    explicit SurfaceRenderer(const std::filesystem::path& shaders) {
        if(const char* path=std::getenv("HOI5_GL_DEBUG")){
            static FILE* output=std::fopen(path,"w");
            using Callback=void(APIENTRY*)(GLenum,GLenum,GLuint,GLenum,GLsizei,const char*,const void*);
            using Install=void(APIENTRY*)(Callback,const void*);
            if(output)if(auto install=reinterpret_cast<Install>(sf::Context::getFunction("glDebugMessageCallback"))){
                install(+[](GLenum,GLenum type,GLuint id,GLenum,GLsizei length,const char* message,const void* user){if(type==0x8250||type==0x824c){auto file=static_cast<FILE*>(const_cast<void*>(user));std::fprintf(file,"%u %.*s\n",id,int(length),message);std::fflush(file);}},output);
                glEnable(0x92e0);glEnable(0x8242);
            }
        }
        const auto read=[](const auto& path){std::ifstream stream(path);if(!stream)throw std::runtime_error("Missing visual shader: "+path.string());return std::string(std::istreambuf_iterator<char>(stream),{});};
        auto nativeTerrain=read(shaders/"terrain.frag");nativeTerrain.insert(nativeTerrain.find('\n')+1,"#define HOI5_NATIVE_SURFACE 1\n");
        if(!terrainShader.loadFromMemory(vertex,nativeTerrain)||!shadowShader.loadFromMemory(vertex,read(shaders/"shadow.frag"))||!borderShader.loadFromMemory(vertex,read(shaders/"border.frag")))throw std::runtime_error("Could not compile visual v4.1 shaders");
        // SFML reserves texture unit zero for the sprite. Using it for albedo
        // leaves exactly seven auxiliary bindings (units 1..7), within the
        // compatibility texture-matrix limit as well as the sampler limit.
        terrainShader.setUniform("colorMap",sf::Shader::CurrentTexture);
        if(!empty.resize({1,1}))throw std::runtime_error("Could not allocate empty visual texture");
        const std::uint8_t transparent[4]{};empty.update(transparent);
        if(const auto* name=glGetString(GL_RENDERER))gpu=reinterpret_cast<const char*>(name);
        std::clog<<"Visual renderer GPU: "<<gpu<<'\n';
    }
    const std::string& gpuName()const{return gpu;}
    void drawBorder(sf::RenderTarget& target,const sf::View& camera,int size,float sun,bool light){
        const auto top=camera.getCenter()-camera.getSize()*.5f;constexpr float scale=38.f/90.f;
        borderShader.setUniform("viewOrigin",sf::Glsl::Vec2((top.x-100)*scale,(-100-top.y)*scale));
        borderShader.setUniform("viewSize",sf::Glsl::Vec2(camera.getSize().x*scale,-camera.getSize().y*scale));
        borderShader.setUniform("mapSize",size);borderShader.setUniform("sunAngle",sun);borderShader.setUniform("lighting",light);
        sf::Sprite quad(empty);quad.setPosition(top);quad.setScale(camera.getSize());target.draw(quad,&borderShader);
    }
    void setAirLayers(const sf::Texture& trails,const sf::Texture& planes,const sf::View& camera){
        airTrails=&trails;airPlanes=&planes;const auto top=camera.getCenter()-camera.getSize()*.5f;
        constexpr float scale=38.f/90.f;airOrigin={(top.x-100)*scale,(-100-top.y)*scale};airSize={camera.getSize().x*scale,-camera.getSize().y*scale};
    }
    static void rawTexture(sf::Texture& texture,int width,int height,int internal,int format,const void* bytes) {
        if(!texture.resize({unsigned(width),unsigned(height)}))throw std::runtime_error("Could not allocate visual surface texture");
        sf::Texture::bind(&texture);
        glTexImage2D(GL_TEXTURE_2D,0,internal,width,height,0,format,GL_FLOAT,bytes);
        sf::Texture::bind(nullptr);texture.setSmooth(true);
    }
    std::unique_ptr<Chunk> upload(const PreparedSurface& source,float sunAngle=.72f) {
        auto out=std::make_unique<Chunk>();const auto& raster=source.world.surface;
        const sf::Vector2u size{unsigned(raster.width),unsigned(raster.height)};
        out->origin=source.origin;out->width=raster.width;out->heightPixels=raster.height;
        out->pixelSize=source.pixelSize;
        for(auto* texture:{&out->color,&out->grid,&out->info})if(!texture->resize(size))throw std::runtime_error("Could not allocate visual material");
        out->color.update(reinterpret_cast<const std::uint8_t*>(raster.color.data()));out->color.setSmooth(true);
        out->info.update(reinterpret_cast<const std::uint8_t*>(source.waterInfo.data()));out->info.setSmooth(true);
        std::vector<Rgba> grid(source.grid.size());for(std::size_t i=0;i<grid.size();++i)grid[i]={source.grid[i],0,0,255};
        out->grid.update(reinterpret_cast<const std::uint8_t*>(grid.data()));
        rawTexture(out->height,raster.width,raster.height,0x822e,GL_RED,raster.elevation.data()); // R32F
        std::vector<std::array<float,2>> flow(source.flow.size());for(std::size_t i=0;i<flow.size();++i)flow[i]={float(source.flow[i].x),float(source.flow[i].y)};
        rawTexture(out->flow,raster.width,raster.height,0x8230,0x8227,flow.data()); // RG32F, RG
        out->shadow=std::make_unique<sf::RenderTexture>(sf::Vector2u{unsigned((raster.width+1)/2),unsigned((raster.height+1)/2)});
        shadowShader.setUniform("heightMap",out->height);shadowShader.setUniform("worldSize",sf::Glsl::Vec2(float(raster.width),float(raster.height)));shadowShader.setUniform("sunAngle",sunAngle);
        sf::Sprite quad(out->color);quad.setScale({float(out->shadow->getSize().x)/raster.width,float(out->shadow->getSize().y)/raster.height});
        out->shadow->clear(sf::Color::White);out->shadow->draw(quad,&shadowShader);out->shadow->display();out->shadow->setSmooth(true);
        out->shadowSun=sunAngle;
        return out;
    }
    void draw(sf::RenderTarget& target,Chunk& chunk,sf::IntRect crop,float seconds,bool grid=true,bool light=true,
              int effect=0,float age=-1,Point impact={},int mapSize=0,float sunAngle=.72f,bool wind=true,std::span<const GroundScar> effects={}) {
        using Clock=std::chrono::steady_clock;
        static std::ofstream profile=[] {const char* path=std::getenv("HOI5_SURFACE_PROFILE");return path?std::ofstream(path):std::ofstream{};}();
        const auto started=Clock::now();
        if(light&&chunk.shadowSun!=sunAngle){
            shadowShader.setUniform("heightMap",chunk.height);shadowShader.setUniform("worldSize",sf::Glsl::Vec2(float(chunk.width),float(chunk.heightPixels)));shadowShader.setUniform("sunAngle",sunAngle);
            sf::Sprite quad(chunk.color);quad.setScale({float(chunk.shadow->getSize().x)/chunk.width,float(chunk.shadow->getSize().y)/chunk.heightPixels});
            chunk.shadow->clear(sf::Color::White);chunk.shadow->draw(quad,&shadowShader);chunk.shadow->display();chunk.shadowSun=sunAngle;
        }
        const auto shadowed=Clock::now();
        terrainShader.setUniform("heightMap",chunk.height);
        const auto bound=Clock::now();
        terrainShader.setUniform("useAirLayers",airTrails&&airPlanes);
        terrainShader.setUniform("airOrigin",airOrigin);terrainShader.setUniform("airSize",airSize);
        terrainShader.setUniform("airTrailScreen",airTrails?*airTrails:empty);terrainShader.setUniform("airPlaneScreen",airPlanes?*airPlanes:empty);
        terrainShader.setUniform("gridMap",chunk.grid);terrainShader.setUniform("waterInfo",chunk.info);terrainShader.setUniform("flowMap",chunk.flow);
        terrainShader.setUniform("shadowMap",chunk.shadow->getTexture());
        terrainShader.setUniform("worldSize",sf::Glsl::Vec2(float(chunk.width*chunk.pixelSize),float(chunk.heightPixels*chunk.pixelSize)));
        terrainShader.setUniform("mapSize",mapSize);terrainShader.setUniform("worldOffset",sf::Glsl::Vec2(float(chunk.origin.x),float(chunk.origin.y)));
        terrainShader.setUniform("seconds",seconds);terrainShader.setUniform("sunAngle",sunAngle);terrainShader.setUniform("lighting",light);
        const float viewZoom=target.getSize().x/target.getView().getSize().x;
        terrainShader.setUniform("nearDetail",grid?std::clamp((viewZoom-.80f)/.10f,0.f,1.f):0.f);
        terrainShader.setUniform("showGrid",grid);terrainShader.setUniform("wind",wind);terrainShader.setUniform("weather",false);
        std::array<sf::Glsl::Vec2,16> positions{};std::array<float,16> ages{},kinds{};std::size_t count=0;
        std::size_t activeEffects=0;
        for(auto it=effects.rbegin();it!=effects.rend()&&activeEffects<16;++it){
            const double a=seconds-it->birth;if(a<0||a>=60)continue;
            // Every chunk must use the same event set. Choosing 16 *local*
            // events made smoke/decal layers change at rectangular chunk edges.
            ++activeEffects;
            const double influence=it->kind==2?(a<7?700:450):it->kind==3?220:120;
            const double x=it->position.x-chunk.origin.x,y=it->position.y-chunk.origin.y;
            if(x<crop.position.x*chunk.pixelSize-influence||y<crop.position.y*chunk.pixelSize-influence||x>(crop.position.x+crop.size.x)*chunk.pixelSize+influence||y>(crop.position.y+crop.size.y)*chunk.pixelSize+influence)continue;
            positions[count]={float(x/(chunk.width*chunk.pixelSize)),float(y/(chunk.heightPixels*chunk.pixelSize))};ages[count]=float(a);kinds[count]=it->kind;++count;
        }
        terrainShader.setUniform("eventCount",int(count));
        if(count){terrainShader.setUniformArray("eventPosition",positions.data(),count);terrainShader.setUniformArray("eventAges",ages.data(),count);terrainShader.setUniformArray("eventKinds",kinds.data(),count);}
        sf::Sprite sprite(chunk.color,crop);
        const float scale=90.f/38.f;
        sprite.setPosition({100+float(chunk.origin.x+crop.position.x*chunk.pixelSize)*scale,-100-float(chunk.origin.y+crop.position.y*chunk.pixelSize)*scale});sprite.setScale({float(scale*chunk.pixelSize),-float(scale*chunk.pixelSize)});
        const auto uniforms=Clock::now();
        target.draw(sprite,&terrainShader);
        if(profile){const auto ms=[](auto a,auto b){return std::chrono::duration<double,std::milli>(b-a).count();};profile<<chunk.width<<','<<ms(started,shadowed)<<','<<ms(shadowed,bound)<<','<<ms(bound,uniforms)<<','<<ms(uniforms,Clock::now())<<','<<count<<'\n';profile.flush();}
    }
};
}
