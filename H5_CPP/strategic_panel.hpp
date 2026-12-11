#pragma once
#include "visual/strategic_art.hpp"

// Presentation keeps fractional progress between discrete simulation updates.
class ProjectileMotion {
public:
    using Key=std::tuple<int,int,int,int,std::string_view,unsigned>;
    void beginFrame() { ++frame; }
    float progress(const Key& key,const hoi5::AirSalvo& salvo,float dt) {
        const float target=float(std::clamp(1-salvo.remaining/std::max(.001,salvo.distance),0.,1.));
        auto& motion=entries.try_emplace(key,Motion{target,target,frame}).first->second;
        if(target+1e-4f<motion.target)motion.progress=0.f;
        motion.target=target;
        motion.frame=frame;
        motion.progress+=(target-motion.progress)*(-std::expm1(-10.f*dt));
        return motion.progress;
    }
    void endFrame() {
        std::erase_if(entries,[&](const auto& entry){return entry.second.frame!=frame;});
    }
private:
    struct Motion {float progress,target;unsigned frame;};
    std::map<Key,Motion> entries;
    unsigned frame{};
};

// Included after World and the shared SFML drawing helpers.
class StrategicPanel {
    struct Hit { sf::FloatRect rect;std::function<void()> action;std::string caption; };
    std::vector<Hit> hits;
    sf::FloatRect bounds;
    int step{},selected=-1,scroll{},knownOwner=-1;
    hoi5::StrategicOrder draft;
    std::string message;
    bool embedded{},sourcePicker{};
    struct LauncherVisual {
        sf::Vector2f point;
        sf::Angle heading=sf::degrees(-25);
    };
    std::map<int,LauncherVisual> launcherVisuals;
    ProjectileMotion rockets;
    static constexpr sf::Color ink{218,229,241},muted{150,171,194},gold{242,188,91},blue{107,197,243};
public:
    sf::Vector2f launcherPoint(const hoi5::MissileBattery& battery,int size) const {
        if (const auto found=launcherVisuals.find(battery.id);found!=launcherVisuals.end())
            return found->second.point;
        return center(battery.tile%size,battery.tile/size);
    }
private:
    template<class Mark>
    void drawLaunchers(sf::RenderTarget& window,const World& world,int owner,float pixel,float dt,Mark marker) {
        std::set<int> visible;
        for (const auto& battery:world.strategic.batteries) {
            if (battery.health<=0 || battery.tile<0 || battery.tile>=int(world.tiles.size()) ||
                (battery.owner!=owner && !world.diplomacy.hostile(owner,battery.owner))) continue;
            visible.insert(battery.id);
            const auto from=center(battery.tile%world.size,battery.tile/world.size);
            sf::Vector2f goal=from,direction{};
            if (!battery.route.empty() && battery.route.front()>=0 && battery.route.front()<int(world.tiles.size())) {
                const int next=battery.route.front();
                direction=center(next%world.size,next/world.size)-from;
                goal+=direction*float(std::clamp(battery.movementHours/6.,0.,1.));
            }
            auto& motion=launcherVisuals.try_emplace(battery.id,LauncherVisual{goal}).first->second;
            const auto travel=goal-motion.point;
            if (travel.lengthSquared()>.25f) {
                motion.point+=travel*(1.f-std::exp(-10.f*dt));
                motion.heading=sf::radians(std::atan2(travel.y,travel.x));
            } else {
                motion.point=goal;
                if (direction.lengthSquared()>0) motion.heading=sf::radians(std::atan2(direction.y,direction.x));
            }
            marker(motion.point,battery.owner==owner?blue:sf::Color(243,113,91),radius*.23f);
            if(open && draft.platform==hoi5::StrikePlatform::ground && battery.id==draft.source)
                marker(motion.point,gold,radius*.38f);
            if(open && sourcePicker && draft.platform==hoi5::StrikePlatform::ground && battery.owner==owner)
                marker(motion.point,blue,std::max(radius*.5f,18.f*pixel));
            hoi5::visual::drawMissileLauncher(window,motion.point+sf::Vector2f{0,42},std::max(1.f,pixel*.25f),motion.heading);
        }
        std::erase_if(launcherVisuals,[&](const auto& item){return !visible.contains(item.first);});
    }
    std::string cell(int tile,int size) const {return tile<0?"не выбран":"("+std::to_string(tile%size)+", "+std::to_string(tile/size)+")";}
    std::vector<int> sources(const World& world) const {
        std::vector<int> result;
        if(draft.platform==hoi5::StrikePlatform::ground) {
            for(const auto& b:world.strategic.batteries)if(b.owner==draft.owner && b.health>0)result.push_back(b.id);
        } else for(int i=0;i<int(world.air.wings.size());++i)
            if(world.air.wings[i].owner==draft.owner) {auto probe=draft;probe.source=i;if(world.strategicAircraftType(probe)>=0)result.push_back(i);}
        return result;
    }
    void chooseSource(const World& world,int delta) {
        message.clear();const auto available=sources(world);if(available.empty()){draft.source=-1;draft.origin=-1;draft.targets.clear();return;}
        auto current=std::ranges::find(available,draft.source);
        const int index=current==available.end()?0:int(current-available.begin());
        draft.source=available[(index+delta+int(available.size()))%available.size()];draft.origin=-1;draft.targets.clear();
    }
    void reset(int owner) {draft={};draft.owner=owner;step=1;selected=-1;scroll=0;sourcePicker=false;message.clear();}
public:
    bool open{};
    std::function<bool(const hoi5::StrategicOrder&)> remoteStrike;
    std::function<bool(int)> remoteCancel;
    void show(int owner){if(knownOwner!=owner){knownOwner=owner;draft={};draft.owner=owner;step=0;selected=-1;scroll=0;sourcePicker=false;message.clear();}open=true;}
    void close(){open=false;}
    bool picking()const{return open && (step==2 || step==3 || sourcePicker);}
    std::optional<sf::Vector2i> controlPoint(std::string_view caption) const {
        const auto hit=std::ranges::find(hits,caption,&Hit::caption);
        return hit==hits.end()?std::nullopt:std::optional(sf::Vector2i(hit->rect.getCenter()));
    }
    bool event(const sf::Event& event,World& world,int owner,sf::RenderWindow& window,const sf::View& camera) {
        if(knownOwner!=owner){show(owner);close();}
        if(const auto* key=event.getIf<sf::Event::KeyPressed>();key && open && key->code==sf::Keyboard::Key::Escape) {if(sourcePicker)sourcePicker=false;else close();return true;}
        if(const auto* wheel=event.getIf<sf::Event::MouseWheelScrolled>();wheel && open && bounds.contains(sf::Vector2f(wheel->position))) {
            scroll=std::max(0,scroll+(wheel->delta<0?1:-1));return true;
        }
        const auto* click=event.getIf<sf::Event::MouseButtonPressed>();if(!click)return false;
        const auto point=sf::Vector2f(click->position);
        if(!open)return false;
        // The global clock remains interactive while choosing a launch hex or target.
        const sf::FloatRect clockBounds({float(window.getSize().x)-312,92},{300,72});
        if(clockBounds.contains(point))return false;
        // The army tabs and global navigation belong to the host, not this body.
        if(embedded && (point.y<82 || (point.y<bounds.position.y && point.x<bounds.position.x+bounds.size.x+12)))return false;
        if(click->button==sf::Mouse::Button::Middle && !bounds.contains(point))return false;
        if(click->button==sf::Mouse::Button::Right){if(!bounds.contains(point))return false;if(sourcePicker)sourcePicker=false;else if(step>1)--step;else close();return true;}
        if(click->button!=sf::Mouse::Button::Left)return true;
        if(bounds.contains(point)) {
            auto hit=std::ranges::find_if(hits,[&](const auto& hit){return hit.rect.contains(point);});
            if(hit!=hits.end()){const auto action=hit->action;action();}return true;
        }
        if(sourcePicker && draft.platform==hoi5::StrikePlatform::ground) {
            const auto available=sources(world);int nearest=-1;float distance=28.f;
            for(int id:available) {
                const auto* battery=world.missileBattery(id);
                const auto p=sf::Vector2f(window.mapCoordsToPixel(launcherPoint(*battery,world.size)+sf::Vector2f{0,42},camera));
                const float d=std::hypot(point.x-p.x,point.y-p.y);
                if(d<distance){distance=d;nearest=id;}
            }
            if(nearest>=0){draft.source=nearest;draft.origin=-1;draft.targets.clear();sourcePicker=false;message.clear();}
            else message="Нажмите подсвеченный комплекс своей страны";
            return true;
        }
        if(!picking() || click->position.y<82)return true;
        const int tile=tileAtWorldPosition(world.size,window.mapPixelToCoords(click->position,camera));if(tile<0)return true;
        if(step==2) {
            if(draft.platform==hoi5::StrikePlatform::ground) {
                message=world.strategicLaunchError(draft,tile);if(!message.empty())return true;
            }
            draft.origin=tile;draft.targets.clear();message.clear();
        } else {
            const auto& weapon=hoi5::munitions[draft.weapon];const int distance=hoi5::airHexDistance(draft.origin,tile,world.size);
            if(distance<weapon.minRange || distance>weapon.maxRange){message="Гекс вне диапазона дальности ракеты";return true;}
            if(!world.strategicTargetValid(owner,tile)){message="Выберите нейтральный гекс или территорию противника в войне";return true;}
            message.clear();
            auto found=std::ranges::find(draft.targets,tile);
            if(found!=draft.targets.end())draft.targets.erase(found);
            else if(draft.targets.size()<8)draft.targets.push_back(tile);
            else message="В одной операции допускается до восьми гексов";
        }
        return true;
    }
    void drawMap(sf::RenderWindow& window,const World& world,const sf::View& camera,int owner,float dt) {
        const auto previous=window.getView();window.setView(camera);
        const float pixel=camera.getSize().x/std::max(1u,window.getSize().x);
        const auto zone=[&](const std::vector<unsigned char>& cells,sf::Color color) {
            sf::VertexArray fill(sf::PrimitiveType::Triangles),edges(sf::PrimitiveType::Triangles);
            for(int tile=0;tile<int(cells.size());++tile)if(cells[tile]) {
                const auto p=center(tile%world.size,tile/world.size);
                for(int side=0;side<6;++side) {
                    const float a=std::numbers::pi_v<float>*(side/3.f+1.f/6.f),b=a+std::numbers::pi_v<float>/3.f;
                    const auto v=p+sf::Vector2f(std::cos(a),std::sin(a))*(radius-.4f);
                    const auto u=p+sf::Vector2f(std::cos(b),std::sin(b))*(radius-.4f);
                    const sf::Color tint(color.r,color.g,color.b,70);
                    fill.append({p,tint});fill.append({v,tint});fill.append({u,tint});
                    const float normal=a+std::numbers::pi_v<float>/6.f;
                    const sf::Vector2f n(std::cos(normal),std::sin(normal));
                    const int adjacent=tileAtWorldPosition(world.size,p+n*spacing);
                    if(adjacent>=0 && cells[adjacent])continue;
                    const auto thickness=n*(2.2f*pixel);
                    for(auto point:{v-thickness,u-thickness,u+thickness,v-thickness,u+thickness,v+thickness})edges.append({point,color});
                }
            }
            window.draw(fill);window.draw(edges);
        };
        const auto pointMarker=[&](sf::Vector2f point,sf::Color color,float radius) {
            sf::CircleShape ring(radius,6);ring.setOrigin({radius,radius});ring.setPosition(point);
            ring.setFillColor({color.r,color.g,color.b,26});ring.setOutlineColor(color);ring.setOutlineThickness(2.5f);window.draw(ring);
        };
        const auto marker=[&](int tile,sf::Color color,float radius) {
            if(tile>=0 && tile<int(world.tiles.size())) pointMarker(center(tile%world.size,tile/world.size),color,radius);
        };
        const auto line=[&](int from,int to,sf::Color color) {
            if(from<0 || to<0)return;
            sf::VertexArray vertices(sf::PrimitiveType::Lines,2);vertices[0]={center(from%world.size,from/world.size),color};
            vertices[1]={center(to%world.size,to/world.size),color};window.draw(vertices);
        };
        drawLaunchers(window,world,owner,pixel,dt,pointMarker);
        const bool preview=open && step>=2 && step<=4;
        if(preview && draft.platform==hoi5::StrikePlatform::air && draft.source>=0 && draft.source<int(world.air.wings.size())) {
            const int type=world.strategicAircraftType(draft);
            if(type>=0) {
                const auto& wing=world.air.wings[draft.source];const float range=float(hoi5::aircraftTypes[type].range)*spacing;
                sf::CircleShape circle(range,96);circle.setOrigin({range,range});circle.setPosition(center(wing.base%world.size,wing.base/world.size));
                circle.setFillColor(sf::Color::Transparent);circle.setOutlineColor(blue);circle.setOutlineThickness(3.f);window.draw(circle);
            }
        }
        if(preview && draft.origin>=0) {
            const auto& weapon=hoi5::munitions[draft.weapon];
            std::vector<unsigned char> range(world.tiles.size()),dead(world.tiles.size()),blast(world.tiles.size());
            for(int tile=0;tile<int(world.tiles.size());++tile) {
                const int distance=hoi5::airHexDistance(draft.origin,tile,world.size);
                range[tile]=distance>=weapon.minRange && distance<=weapon.maxRange;
                dead[tile]=distance<weapon.minRange;
                if(draft.nuclear)for(int target:draft.targets)if(hoi5::airHexDistance(target,tile,world.size)<=1)blast[tile]=1;
            }
            zone(range,{54,212,255,255});zone(dead,{255,151,45,255});zone(blast,{255,87,49,255});
            marker(draft.origin,blue,radius*.8f);
            if(draft.platform==hoi5::StrikePlatform::air && draft.source>=0 && draft.source<int(world.air.wings.size()))
                line(world.air.wings[draft.source].base,draft.origin,blue);
            for(int target:draft.targets) {
                line(draft.origin,target,gold);marker(target,gold,radius*.88f);
            }
        }
        rockets.beginFrame();
        for(const auto& strike:world.strategic.strikes) {
            const bool friendly=strike.order.owner==owner;
            if(friendly && strike.phase==hoi5::StrikePhase::approaching)marker(strike.current,blue,radius*.3f);
            if(strike.phase==hoi5::StrikePhase::missiles){
                std::map<int,int> drawn;
                for(const auto& salvo:strike.projectiles){
                    if(drawn[salvo.target]++>=3)continue;
                    const auto scatter=hoi5::strategicImpactOffset(strike.id,salvo.visualSeed,salvo.target,world.campaignSeed);
                    if(world.matchingProjectileVisual(salvo,{float(scatter[0]/38.),float(-scatter[1]/38.)}))continue;
                    const auto from=center(salvo.origin%world.size,salvo.origin/world.size);
                    const auto to=center(salvo.target%world.size,salvo.target/world.size)+sf::Vector2f{float(scatter[0]*90/38),float(-scatter[1]*90/38)};
                    const float t=rockets.progress({strike.id,salvo.origin,salvo.target,salvo.owner,salvo.weapon->key,
                        salvo.visualSeed?salvo.visualSeed:unsigned(drawn[salvo.target])},salvo,dt);
                    const auto art=hoi5::visual::projectileArt(salvo.weapon->type);
                    const auto pose=hoi5::visual::projectilePose(from,to,t,art);
                    hoi5::visual::drawStrategicRocket(window,pose.point,pose.direction,std::max(1.f,pixel*.30f),world.airVisualSeconds,art);
                }
            }
        }
        rockets.endFrame();
        window.setView(previous);
    }
    void draw(sf::RenderWindow& window,const sf::Font& font,World& world,int owner,sf::FloatRect region={}) {
        if(!open)return;
        if(knownOwner!=owner)show(owner);
        embedded=region.size.x>0 && region.size.y>0;
        const float height=embedded?region.size.y:std::max(430.f,float(window.getSize().y)-110.f);
        bounds=embedded?region:sf::FloatRect({16,92},{std::min(586.f,float(window.getSize().x)-32),height});hits.clear();
        box(window,bounds.position,bounds.size,{17,26,38,250},{95,126,157});
        const float x=bounds.position.x+16,w=bounds.size.x-32;float y=bounds.position.y+17;
        const auto text=[&](std::string value,sf::Color color=ink,unsigned size=14) {label(window,font,value,{x,y},size,color);y+=size+9;};
        const auto control=[&](std::string caption,float bx,float by,float bw,std::function<void()> action,bool enabled=true,bool active=false,int icon=-1,std::string quantity="") {
            sf::FloatRect rect({bx,by},{bw,31});box(window,rect.position,rect.size,active?sf::Color(53,80,101):sf::Color(29,44,60),enabled?sf::Color(100,140,171):sf::Color(50,61,75));
            if(icon>=0) {
                const auto p=sf::Vector2f(bx+19,by+15);const auto color=icon==8?gold:blue;
                if(icon==8) {
                    sf::CircleShape core(3);core.setOrigin({3,3});core.setPosition(p);core.setFillColor(color);window.draw(core);
                    for(int i=0;i<3;++i){sf::CircleShape blade(5,3);blade.setOrigin({5,5});const float a=i*2*std::numbers::pi_v<float>/3;blade.setPosition(p+sf::Vector2f(std::sin(a),std::cos(a))*8.f);blade.setRotation(sf::degrees(float(-i*120)));blade.setFillColor(color);window.draw(blade);}
                } else {
                    const float width=icon==6?7.f:5.f;
                    sf::RectangleShape body({width,17});body.setOrigin({width/2,8});body.setPosition(p);body.setFillColor(color);window.draw(body);
                    sf::CircleShape tip(width,3);tip.setOrigin({width,width});tip.setPosition(p+sf::Vector2f(0,-8));tip.setFillColor(color);window.draw(tip);
                    sf::RectangleShape fins({icon==4?24.f:13.f,3});fins.setOrigin({fins.getSize().x/2,1});fins.setPosition(p+sf::Vector2f(0,icon==4?0:7));fins.setFillColor(color);window.draw(fins);
                    if(icon==7){sf::CircleShape bomb(6);bomb.setOrigin({6,6});bomb.setPosition(p+sf::Vector2f(0,-3));bomb.setFillColor(color);window.draw(bomb);}
                }
            }
            label(window,font,caption,{bx+(icon>=0?38.f:9.f),by+7},13,enabled?ink:muted);
            if(!quantity.empty())battleLabel(window,font,quantity,{bx+bw-10,by+15},13,enabled?gold:muted,1.f);
            if(enabled)hits.push_back({rect,std::move(action),caption});
        };
        text("СТРАТЕГИЧЕСКИЕ УДАРЫ",gold,19);
        control("X",bounds.position.x+bounds.size.x-42,bounds.position.y+10,29,[&]{close();});
        if(step==0) {
            control("+ Новый удар",x,y,w,[&,owner]{reset(owner);chooseSource(world,0);});y+=44;
            text("Операции и последние результаты",muted);
            std::vector<int> visible,completed;
            for(auto it=world.strategic.strikes.rbegin();it!=world.strategic.strikes.rend();++it)if(it->order.owner==owner)
                (it->active() || it->order.repeat ? visible : completed).push_back(it->id);
            visible.insert(visible.end(),completed.begin(),completed.end());
            const int rows=std::max(1,int((bounds.position.y+height-y-32)/91));scroll=std::clamp(scroll,0,std::max(0,int(visible.size())-rows));
            if(visible.empty()){text("Пока нет операций.");text("Назначьте производство ракет и комплексов.",muted);text("Ядерные боевые части производятся отдельно.",muted);}
            for(int i=scroll;i<std::min(int(visible.size()),scroll+rows);++i) {
                auto found=std::ranges::find(world.strategic.strikes,visible[i],&hoi5::StrategicStrike::id);const auto& strike=*found;
                const auto color=strike.result==hoi5::StrikeResult::success?sf::Color(120,222,157):
                    strike.result==hoi5::StrikeResult::failed?sf::Color(239,120,103):gold;
                box(window,{x,y},{w,82},{25,37,51},{61,83,104});
                label(window,font,"#"+std::to_string(strike.id)+"  "+std::string(hoi5::strikePhaseName(strike.phase))+"  "+(strike.order.nuclear?"ЯДЕРНЫЙ":""),{x+10,y+7},14,color);
                label(window,font,strike.order.platform==hoi5::StrikePlatform::ground?"Наземный комплекс":"Авиация",{x+10,y+29},12,muted);
                label(window,font,"Целей: "+std::to_string(strike.order.targets.size())+"  Залп: "+std::to_string(strike.order.count),{x+220,y+29},12,ink);
                const auto status=strike.active()?std::string(hoi5::strikePhaseName(strike.phase)):std::string(hoi5::strikeResultName(strike.result));
                label(window,font,status+(strike.order.repeat?" · АВТО":""),{x+10,y+52},13,color);
                const double progress=strike.phase==hoi5::StrikePhase::preparing?
                    .25*(1.-strike.preparation/(strike.order.platform==hoi5::StrikePlatform::ground?12.:18.)):
                    strike.phase==hoi5::StrikePhase::approaching?.25+.25*std::clamp(strike.routeProgress/std::max(1.,strike.routeDistance),0.,1.):
                    strike.phase==hoi5::StrikePhase::missiles?.5+.5*(strike.arrived+strike.intercepted)/std::max(1,strike.order.count):1.;
                box(window,{x+8,y+76},{w-16,3},{43,57,72});box(window,{x+8,y+76},{float((w-16)*std::clamp(progress,0.,1.)),3},color);
                const int id=strike.id;hits.push_back({{{x,y},{w,82}},[&,id,order=strike.order]{selected=id;draft=order;step=5;message.clear();}});y+=91;
            }
            if(int(visible.size())>rows)label(window,font,"Колесо мыши — история  "+std::to_string(scroll+1)+" / "+std::to_string(visible.size()),{x,bounds.position.y+height-26},12,muted);
            return;
        }
        if(step==5) {
            auto found=std::ranges::find(world.strategic.strikes,selected,&hoi5::StrategicStrike::id);
            if(found==world.strategic.strikes.end()){step=0;return;}const auto& strike=*found;
            text("Операция #"+std::to_string(strike.id),blue,17);text(std::string(hoi5::strikePhaseName(strike.phase))+" / "+std::string(hoi5::strikeResultName(strike.result)),gold);
            text(std::string(resourceDisplayName(hoi5::munitions[strike.order.weapon].key))+(strike.order.nuclear?" + ядерная БЧ":""));
            text("Запланированный залп: "+std::to_string(strike.order.count)+" · платформа: "+
                (strike.order.platform==hoi5::StrikePlatform::ground?"наземный комплекс":"авиакрыло"),muted,12);
            text("Рубеж: "+cell(strike.order.origin,world.size)+" · целей "+std::to_string(strike.order.targets.size()));
            text("Подготовка: "+std::to_string(int(std::ceil(strike.preparation)))+" ч.   Прошло: "+std::to_string(int(world.strategic.hours-strike.created))+" ч.",muted);
            text("Запущено: "+std::to_string(strike.launched)+"   Перехвачено: "+std::to_string(strike.intercepted)+"   Достигло: "+std::to_string(strike.arrived));
            text("Поражено гексов: "+std::to_string(strike.affectedTargets.size())+" / "+std::to_string(strike.order.targets.size()));
            text("Урон зданиям: "+std::to_string(int(strike.buildingDamage*100))+" · потери войск: "+std::to_string(strike.troopLosses));
            text("Потери носителей: "+std::to_string(strike.carrierLosses)+"   Гражданские: "+std::to_string(int(strike.civilianLosses)),muted);
            if(!strike.reason.empty())for(const auto& line:countryTextLines(strike.reason,58))text(line,muted,12);
            if(strike.order.repeat)text("Авто: следующая попытка через "+std::to_string(std::max(0,int(strike.repeatAt-world.strategic.hours)))+" ч.",blue);
            const int id=strike.id;
            control("К списку",x,y,120,[&]{step=0;});
            control(strike.phase==hoi5::StrikePhase::missiles?"Отключить авто":"Отменить / остановить авто",x+132,y,w-132,[&,id,owner] {
                if(remoteCancel) remoteCancel(id);
                else world.cancelStrategicStrike(owner,id);
            },strike.active()||strike.order.repeat);
            return;
        }
        text("1 Платформа  >  2 Рубеж  >  3 Цели  >  4 Подтверждение",muted,12);
        if(sourcePicker) {
            if(draft.platform==hoi5::StrikePlatform::ground)text("ЛКМ по подсвеченному комплексу на карте; ПКМ/СКМ — камера",blue,12);
            text(draft.platform==hoi5::StrikePlatform::ground?"Выберите ракетный комплекс":"Выберите авиакрыло",blue,17);
            const auto available=sources(world);const int rows=std::max(1,int((bounds.position.y+height-y-100)/43));
            scroll=std::clamp(scroll,0,std::max(0,int(available.size())-rows));
            if(available.empty())text("Нет готовых носителей для выбранного боеприпаса.",muted,12);
            for(int i=scroll;i<std::min(int(available.size()),scroll+rows);++i) {
                const int id=available[i];const bool ground=draft.platform==hoi5::StrikePlatform::ground;
                const bool busy=ground?world.strategicBatteryBusy(id):world.strategicWingBusy(id);
                std::string caption=(ground?"Комплекс №":"Авиакрыло №")+std::to_string(id+(ground?0:1));
                if(ground){const auto* b=world.missileBattery(id);caption+=" · "+cell(b->tile,world.size)+" · "+std::to_string(int(b->health*100))+"%";}
                else caption+=" · база "+cell(world.air.wings[id].base,world.size)+" · готово "+std::to_string(world.air.wings[id].readyCount());
                if(busy)caption+=" · выполняет удар";
                control(caption,x,y,w,[&,id]{draft.source=id;draft.origin=-1;draft.targets.clear();sourcePicker=false;message.clear();},!busy,id==draft.source);y+=43;
            }
            text("Колесо мыши — прокрутка списка",muted,12);
            control("Назад к настройке",x,bounds.position.y+height-43,w,[&]{sourcePicker=false;});return;
        }
        if(step==1) {
            control("Наземный комплекс",x,y,w*.51f,[&]{draft.platform=hoi5::StrikePlatform::ground;if(draft.weapon==7)draft.weapon=4;chooseSource(world,0);},true,draft.platform==hoi5::StrikePlatform::ground);
            control("Авиация",x+w*.53f,y,w*.47f,[&]{draft.platform=hoi5::StrikePlatform::air;chooseSource(world,0);},true,draft.platform==hoi5::StrikePlatform::air);y+=43;
            text("Спецбоеприпас",muted);
            for(int weapon:hoi5::strategicWeapons) {
                if(draft.platform==hoi5::StrikePlatform::ground && weapon==7)continue;
                control(std::string(resourceDisplayName(hoi5::munitions[weapon].key)),x,y,w,[&,weapon]{draft.weapon=weapon;chooseSource(world,0);},true,draft.weapon==weapon,weapon,"На складе: "+std::to_string(int(hoi5::value(world.stockpiles[owner],hoi5::munitions[weapon].key))));y+=36;
            }
            std::string source=draft.platform==hoi5::StrikePlatform::ground?"Ракетный комплекс":"Авиакрыло";
            source+=draft.source<0?": нет готовых":" №"+std::to_string(draft.source+(draft.platform==hoi5::StrikePlatform::air?1:0));
            if(draft.source>=0 && draft.platform==hoi5::StrikePlatform::ground) {
                if(auto* battery=world.missileBattery(draft.source))source+=" · "+cell(battery->tile,world.size)+" · исправность "+std::to_string(int(battery->health*100))+"%";
            } else if(draft.source>=0 && draft.source<int(world.air.wings.size())) {
                const auto& wing=world.air.wings[draft.source];source+=" · база "+cell(wing.base,world.size)+" · готово "+std::to_string(wing.readyCount());
            }
            text(source,blue,13);
            control(draft.platform==hoi5::StrikePlatform::ground?"Выбрать комплекс":"Выбрать авиакрыло",x,y,w*.43f,[&]{sourcePicker=true;scroll=0;message.clear();});
            if(draft.platform==hoi5::StrikePlatform::ground) {
                const int stock=int(hoi5::value(world.stockpiles[owner],"missile_launcher"));
                control("Новый комплекс · склад: "+std::to_string(stock),x+w*.45f,y,w*.55f,[&,owner] {
                    if(remoteCancel) { if(remoteCancel(-1)) message="Заявка на развёртывание отправлена"; return; }
                    message=world.deployMissileBattery(owner,world.capitals[owner]);
                    if(message.empty()){draft.source=world.strategic.batteries.back().id;draft.origin=-1;draft.targets.clear();}
                },stock>0);
            }
            y+=43;
            control(std::string(draft.nuclear?"[X]":"[ ]")+" Ядерная боевая часть",x,y,w,[&]{draft.nuclear=!draft.nuclear;},draft.weapon!=7,draft.nuclear,8,"На складе: "+std::to_string(int(hoi5::value(world.stockpiles[owner],"nuclear_warhead"))));y+=42;
            control("Далее: выбрать рубеж на карте",x,y,w,[&]{step=2;message.clear();},draft.source>=0);y+=39;
        } else if(step==2) {
            text("Нажмите гекс запуска на карте справа",blue,17);
            text("Выбран рубеж: "+cell(draft.origin,world.size));
            text(draft.platform==hoi5::StrikePlatform::ground?"Нужны безопасный путь и снабжение от 25%.":"Самолёты выйдут на рубеж; по пути возможен перехват.",muted,12);
            text("Голубые гексы — максимальная дальность боеприпаса.",blue,12);
            if(draft.platform==hoi5::StrikePlatform::air)text("Синяя окружность — радиус самолётов от базы.",blue,12);
            text("Оранжевая граница — мёртвая зона минимальной дальности.",muted,12);
            text("Средняя кнопка — камера; колесо мыши — масштаб.",muted,12);
            control("Далее: выбрать цели",x,y,w,[&]{step=3;message.clear();},draft.origin>=0);y+=42;
        } else if(step==3) {
            text("Нажимайте гексы целей на карте",blue,17);
            text("Повторный щелчок убирает гекс. Выбрано: "+std::to_string(draft.targets.size()),muted,12);
            for(int row=0;row<3;++row) {
                for(int col=0;col<3;++col) {
                    const int category=row*3+col;const float bw=(w-12)/3;
                    control(std::string(hoi5::strikeCategories[category].second),x+col*(bw+6),y,bw,[&,category]{draft.categories^=1u<<category;},true,(draft.categories&(1u<<category))!=0);
                }y+=37;
            }
            if(draft.nuclear)text("Ядерный взрыв поражает все объекты в отмеченной зоне.",gold,12);
            text("Размер залпа: "+std::to_string(draft.count));
            control("-",x,y,45,[&]{draft.count=std::max(1,draft.count-1);});control("+",x+53,y,45,[&]{draft.count=std::min(8,draft.count+1);});y+=44;
            control("Далее: параметры и подтверждение",x,y,w,[&]{step=4;message.clear();},!draft.targets.empty() && draft.categories!=0 && draft.count>=int(draft.targets.size()));y+=40;
            if(draft.count<int(draft.targets.size()))text("Нужен хотя бы один боеприпас на каждую цель.",gold,12);
        } else if(step==4) {
            text(draft.platform==hoi5::StrikePlatform::ground?"Наземный пуск":"Воздушный пуск",blue,17);
            text(std::string(resourceDisplayName(hoi5::munitions[draft.weapon].key)));
            text("Рубеж "+cell(draft.origin,world.size)+" · гексов целей: "+std::to_string(draft.targets.size()));
            text("Залп: "+std::to_string(draft.count)+(draft.nuclear?" · ЯДЕРНЫЙ":" · обычная БЧ"),draft.nuclear?sf::Color(255,131,85):ink);
            if(draft.nuclear) {
                text("Зона поражения: целевой гекс и соседние клетки.",gold,12);
                text("Пострадают также свои / нейтральные войска и жители.",gold,12);
            }
            control(std::string(draft.repeat?"[X]":"[ ]")+" Автоматические повторные удары",x,y,w,[&]{draft.repeat=!draft.repeat;},true,draft.repeat);y+=44;
            if(draft.repeat) {
                const std::array<int,4> intervals{24,72,168,720};
                for(int i=0;i<4;++i)control(std::to_string(intervals[i])+" ч",x+i*(w/4),y,w/4-5,[&,i,intervals]{draft.interval=intervals[i];},true,draft.interval==intervals[i]);
                y+=42;text("Всего залпов: "+std::to_string(draft.maximumVolleys));
                control("-",x,y,45,[&]{draft.maximumVolleys=std::max(2,draft.maximumVolleys-1);});
                control("+",x+53,y,45,[&]{draft.maximumVolleys=std::min(20,draft.maximumVolleys+1);});y+=42;
                text("Повтор ждёт полный запас ракет и готовый носитель.",muted,12);
            }
            const auto error=world.strategicOrderError(draft);
            if(!error.empty())for(const auto& line:countryTextLines(error,58))text(line,gold,12);
            control("Подтвердить и начать подготовку",x,y,w,[&] {
                if(remoteStrike) { if(remoteStrike(draft)) {message="Приказ отправлен";step=0;} return; }
                message=world.createStrategicStrike(draft);
                if(message.empty()){selected=world.strategic.strikes.back().id;step=5;}
            },error.empty());y+=43;
        }
        if(!message.empty())for(const auto& line:countryTextLines(message,58))text(line,gold,12);
        control("Назад",x,bounds.position.y+height-43,104,[&]{if(step>1)--step;else step=0;message.clear();});
    }
};
