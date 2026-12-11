#include "air_renderer.hpp"
#include "helicopter_art.hpp"
#include <chrono>
#include <cstdlib>
#include <fstream>
namespace hoi5::visual {
struct AirRenderer::Impl {
    FlightHistory history;
    sf::Texture aircraft,helicopter;
    sf::RenderTexture density,planes;
    sf::Shader ribbon,composite;
    bool empty=false;
    explicit Impl(const std::filesystem::path& path){
        if(!aircraft.loadFromFile(path))throw std::runtime_error("Could not load native aircraft material: "+path.string());
        aircraft.setSmooth(true);helicopter=helicopterArt();
        const char* vertex=R"GLSL(#version 330 compatibility
out float vAge,vEdge;out vec2 worldPoint;
void main(){gl_Position=gl_ModelViewProjectionMatrix*gl_Vertex;vAge=gl_MultiTexCoord0.x;vEdge=gl_MultiTexCoord0.y;worldPoint=vec2((gl_Vertex.x-100.)*38./90.,(-100.-gl_Vertex.y)*38./90.);}
)GLSL";
        const char* fragment=R"GLSL(#version 330
in float vAge,vEdge;in vec2 worldPoint;out vec4 density;
void main(){float fade=(1.-smoothstep(1.,6.4,vAge))*smoothstep(0.,.20,vAge);float soft=exp(-vEdge*vEdge*3.)*(1.-smoothstep(.8,1.,abs(vEdge)));float detail=.88+.12*sin(worldPoint.x*.28+sin(worldPoint.y*.32));density=vec4(soft*fade*detail*.26,0,0,1);}
)GLSL";
        const char* combineVertex=R"GLSL(#version 330 compatibility
out vec2 uv;void main(){gl_Position=gl_ModelViewProjectionMatrix*gl_Vertex;uv=(gl_TextureMatrix[0]*gl_MultiTexCoord0).xy;}
)GLSL";
        const char* combineFragment=R"GLSL(#version 330
uniform sampler2D densityMap;in vec2 uv;out vec4 color;void main(){color=vec4(.87,.90,.88,min(texture(densityMap,uv).r,.48));}
)GLSL";
        if(!ribbon.loadFromMemory(vertex,fragment)||!composite.loadFromMemory(combineVertex,combineFragment))throw std::runtime_error("Could not compile aircraft trail shaders");
    }
};
AirRenderer::AirRenderer(const std::filesystem::path& image):impl(std::make_unique<Impl>(image)){}
AirRenderer::~AirRenderer()=default;
void AirRenderer::prepare(sf::Vector2u size,const sf::View& camera,double seconds,std::span<const FlightInput> flights,float sunAngle,bool lighting){
    static std::ofstream profile=[] {const char* path=std::getenv("HOI5_AIR_PROFILE");return path?std::ofstream(path):std::ofstream{};}();
    struct Timer {std::ofstream& output;std::size_t flights;std::chrono::steady_clock::time_point start;std::array<double,6> marks{};void mark(int n){marks[n]=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();}~Timer(){if(output.is_open()){output<<flights<<','<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();for(auto value:marks)output<<','<<value;output<<'\n';output.flush();}}} timer{profile,flights.size(),std::chrono::steady_clock::now()};
    auto& state=*impl;state.history.update(seconds,flights);
    timer.mark(0);
    if(state.history.records.empty()){
        if(state.empty)return;
        if(state.density.getSize().x==0&&!state.density.resize({1,1}))throw std::runtime_error("Could not allocate empty trail layer");
        if(state.planes.getSize().x==0&&!state.planes.resize({1,1}))throw std::runtime_error("Could not allocate empty aircraft layer");
        state.density.clear(sf::Color::Transparent);state.density.display();state.planes.clear(sf::Color::Transparent);state.planes.display();state.empty=true;return;
    }
    state.empty=false;
    if(state.density.getSize()!=size){if(!state.density.resize(size))throw std::runtime_error("Could not allocate aircraft trail surface");state.density.setSmooth(true);}
    state.density.setView(camera);state.density.clear(sf::Color::Transparent);
    timer.mark(1);
    sf::VertexArray geometry(sf::PrimitiveType::Triangles);
    constexpr double scale=90./38.;
    const auto world=[](Point p){return sf::Vector2f{float(100+p.x*scale),float(-100-p.y*scale)};};
    const auto viewLow=camera.getCenter()-camera.getSize()*.5f,viewHigh=camera.getCenter()+camera.getSize()*.5f;
    for(const auto& [id,record]:state.history.records)for(const auto& strip:record.strips)for(std::size_t i=1;i<strip.size();++i){
        const auto a=strip[i-1],b=strip[i];const auto wa=world({a.x,a.y}),wb=world({b.x,b.y});
        if(std::max(wa.x,wb.x)<viewLow.x-12||std::min(wa.x,wb.x)>viewHigh.x+12||std::max(wa.y,wb.y)<viewLow.y-12||std::min(wa.y,wb.y)>viewHigh.y+12)continue;
        const auto normalAt=[&](std::size_t n){const auto& before=strip[n?n-1:n];const auto& after=strip[std::min(n+1,strip.size()-1)];const double x=after.x-before.x,y=after.y-before.y,l=std::max(std::hypot(x,y),.001);return Point{-y/l,x/l};};
        const auto append=[&](const SmokePoint& p,Point normal,float edge){const float age=float(std::max(0.,seconds-p.birth));const double width=.65+age*.60;
            geometry.append({world({p.x+normal.x*edge*width,p.y+normal.y*edge*width}),sf::Color::White,{age,edge}});};
        const auto na=normalAt(i-1),nb=normalAt(i);
        append(a,na,-1);append(a,na,1);append(b,nb,-1);append(b,nb,-1);append(a,na,1);append(b,nb,1);
    }
    timer.mark(2);
    sf::RenderStates states;states.shader=&state.ribbon;states.blendMode=sf::BlendAdd;
    state.density.draw(geometry,states);state.density.display();
    timer.mark(3);
    if(state.planes.getSize()!=size){if(!state.planes.resize(size))throw std::runtime_error("Could not allocate aircraft scene layer");state.planes.setSmooth(true);}
    state.planes.setView(camera);state.planes.clear(sf::Color::Transparent);
    timer.mark(4);
    std::map<std::pair<int,int>,std::array<int,2>> spatialDensity;
    for(const auto& [id,record]:state.history.records){const auto pose=flightPose(record.flight,seconds);if(!pose.visible)continue;
        const auto visiblePosition=world(pose.position);if(visiblePosition.x<viewLow.x-64||visiblePosition.x>viewHigh.x+64||visiblePosition.y<viewLow.y-64||visiblePosition.y>viewHigh.y+64)continue;
        const bool rotary=record.flight.helicopter,falling=record.flight.falling;
        const auto cell=hexAt(pose.position);
        auto& visible=spatialDensity[{cell.q,cell.r}][rotary?1:0];
        if(!falling && visible>=(rotary?2:3))continue;
        if(!falling)++visible;
        const float span=rotary?28.f:45.f;
        sf::Sprite sprite(rotary?state.helicopter:state.aircraft);const float pixels=float(sprite.getTexture().getSize().x);sprite.setOrigin({pixels*.5f,pixels*.5f});sprite.setScale({float(span*scale/pixels),float(span*scale/pixels)});
        sprite.setRotation(sf::radians(float(std::atan2(-pose.forward.y,pose.forward.x)+std::numbers::pi/2)));
        const auto position=world(pose.position);
        if(lighting && !falling){
            sprite.setColor({0,0,0,31});const sf::Vector2f shadow{float(std::cos(sunAngle)*(rotary?8:14)*scale),float(std::sin(sunAngle)*(rotary?8:14)*scale)};
            sprite.setPosition(position+shadow);state.planes.draw(sprite,sf::BlendAdd);
            sprite.setPosition(position+shadow+sf::Vector2f{float(-1.2*scale),float(1.2*scale)});state.planes.draw(sprite,sf::BlendAdd);
        }
        const auto& paint=record.flight.paint;
        sprite.setColor({paint[0],paint[1],paint[2]});
        sprite.setPosition(position);
        if(falling) {
            for(int i=14;i>=0;--i) {
                const double sample=seconds-i*.045;
                const auto trail=flightPose(record.flight,sample);
                if(!trail.visible)continue;
                const float radius=float(scale)*(2.2f+i*.65f);
                sf::CircleShape particle(radius,12);
                particle.setOrigin({radius,radius});
                particle.setPosition(world(trail.position)+sf::Vector2f{float(std::sin(i*2.7+sample*8)*i*.32*scale),-float(i*.5*scale)});
                particle.setFillColor(i>2?sf::Color(47,39,39,static_cast<unsigned char>(170-i*7)):
                    sf::Color(255,static_cast<unsigned char>(195-i*42),32,232));
                state.planes.draw(particle);
            }
        }
        state.planes.draw(sprite);
        if(falling) {
            const auto plume=world({pose.position.x-pose.forward.x*9,pose.position.y-pose.forward.y*9});
            const float size=float(scale)*(3.1f+.7f*std::sin(float(seconds*25)));
            sf::CircleShape flame(size,9);
            flame.setOrigin({size,size});
            flame.setPosition(plume);
            flame.setFillColor({255,127,36,240});
            state.planes.draw(flame);
            flame.setScale({.48f,.48f});
            flame.setFillColor({255,228,98,250});
            state.planes.draw(flame);
        }
        if(rotary && !falling){const auto hub=world({pose.position.x+pose.forward.x*2.4,pose.position.y+pose.forward.y*2.4});const float r=float(18*scale);
            sf::CircleShape disc(r,40);disc.setOrigin({r,r});disc.setPosition(hub);disc.setFillColor({192,207,192,9});disc.setOutlineColor({203,215,203,22});disc.setOutlineThickness(float(.45*scale));state.planes.draw(disc);
            for(int blade=0;blade<2;++blade){sf::RectangleShape rotor({float(1.05*scale),r*2});rotor.setOrigin({float(.525*scale),r});rotor.setPosition(hub);rotor.setRotation(sf::radians(float(seconds*32+blade*std::numbers::pi/2)));rotor.setFillColor({220,230,216,40});state.planes.draw(rotor);}
        }
    }
    state.planes.display();
    timer.mark(5);
}
const sf::Texture& AirRenderer::trailTexture()const{return impl->density.getTexture();}
const sf::Texture& AirRenderer::planeTexture()const{return impl->planes.getTexture();}
void AirRenderer::draw(sf::RenderTarget& target,const sf::View& camera,double seconds,std::span<const FlightInput> flights,float sunAngle,bool lighting){
    prepare(target.getSize(),camera,seconds,flights,sunAngle,lighting);
    const auto previous=target.getView();
    // getDefaultView retains the creation size after a window resize. These
    // FBOs are in current framebuffer pixels, so use an explicit pixel view.
    target.setView(sf::View(sf::FloatRect({0,0},sf::Vector2f(target.getSize()))));
    impl->composite.setUniform("densityMap",impl->density.getTexture());target.draw(sf::Sprite(impl->density.getTexture()),&impl->composite);
    target.draw(sf::Sprite(impl->planes.getTexture()),sf::BlendMode(sf::BlendMode::Factor::One,sf::BlendMode::Factor::OneMinusSrcAlpha));
    target.setView(previous);
}

}
