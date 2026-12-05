#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
// Full world snapshots. Snapshots are little-endian IEEE754, with a checksum before deserialization.
namespace hoi5::save {
inline constexpr unsigned formatVersion=15;
struct Info {std::filesystem::path path;std::string version,country;unsigned format{},seed{};int hours{};std::uint64_t length{},checksum{};std::string error;};
inline std::uint64_t hash(std::string_view bytes) {std::uint64_t result=14695981039346656037ull;for(unsigned char c:bytes){result^=c;result*=1099511628211ull;}return result;}
inline Info header(std::istream& in,const std::filesystem::path& path) {
 Info info;info.path=path;std::string magic;std::getline(in,magic);
 if(magic!="HOI5_SAVE" || !(in>>info.format>>std::quoted(info.version)>>info.seed>>info.hours>>std::quoted(info.country)>>info.length>>info.checksum)) throw std::runtime_error("Invalid save header");
 in.ignore(std::numeric_limits<std::streamsize>::max(),'\n');if(info.length>512*1024*1024)throw std::runtime_error("Save exceeds size limit");return info;
}
struct CapturedGame { unsigned seed; int hours; std::string country, bytes; };
inline CapturedGame captureGame(World& world,SimulationClock& clock) {
 world.ensureDemographics();
 if(world.demographicEconomyDirty)world.rebuildEconomy();
 std::stringstream payload(std::ios::in|std::ios::out|std::ios::binary);Archive archive(payload,false);archive(world,clock);
 return {world.campaignSeed,clock.elapsedHours,std::string(world.countryNames[world.controlledCountry]),std::move(payload).str()};
}
inline void writeCapturedGame(const std::filesystem::path& path,const CapturedGame& save,bool overwrite=false) {
 std::filesystem::create_directories(path.parent_path());auto temporary=path;
 temporary+="."+std::to_string(std::random_device{}())+".tmp";
 try {
  std::ofstream out(temporary,std::ios::binary|std::ios::trunc);
  out<<"HOI5_SAVE\n"<<formatVersion<<' '<<std::quoted(std::string(gameVersion))<<' '<<save.seed<<' '<<save.hours<<' '<<std::quoted(save.country)<<' '<<save.bytes.size()<<' '<<hash(save.bytes)<<'\n';
  out.write(save.bytes.data(),save.bytes.size());out.close();if(!out)throw std::runtime_error("Could not write save");
  if(!overwrite && std::filesystem::exists(path))throw std::runtime_error("Save already exists");
#ifdef _WIN32
  if(!MoveFileExW(temporary.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH|(overwrite?MOVEFILE_REPLACE_EXISTING:0)))
      throw std::runtime_error("Could not replace save file");
#else
  std::filesystem::rename(temporary,path);
#endif
 }catch(...){std::error_code ec;std::filesystem::remove(temporary,ec);throw;}
}
inline void writeGame(const std::filesystem::path& path,World& world,SimulationClock& clock,bool overwrite=false) {
 writeCapturedGame(path,captureGame(world,clock),overwrite);
}
inline World readGame(const std::filesystem::path& path,SimulationClock& clock) {
 std::ifstream input(path,std::ios::binary);auto info=header(input,path);
 if(info.format<1 || info.format>formatVersion)throw std::runtime_error("Unsupported save format");
 std::string bytes(info.length,'\0');input.read(bytes.data(),bytes.size());
 if(!input || input.peek()!=std::char_traits<char>::eof() || hash(bytes)!=info.checksum)throw std::runtime_error("Damaged save file");
 const auto decode=[&](bool legacy) {
 std::stringstream payload(bytes,std::ios::in|std::ios::out|std::ios::binary);Archive archive(payload,true);archive.legacyWorld=legacy;archive.demographicFormat=info.format>=3;archive.strategicFormat=info.format>=4;archive.researchFormat=info.format>=5;archive.vehicleFormat=info.format>=6;archive.exclusiveResearchFormat=info.format>=7;archive.strategyFormat=info.format>=8;archive.visualFormat=info.format>=9;archive.vehicleMarketFormat=info.format>=10;archive.aircraftModelsFormat=info.format>=12;archive.warOutcomeFormat=info.format>=15;World candidate;SimulationClock candidateClock;archive(candidate,candidateClock);
 if(payload.peek()!=std::char_traits<char>::eof() || candidate.size<1 || candidate.size>150 || candidate.tiles.size()!=std::size_t(candidate.size*candidate.size) || candidate.profiles.empty() || candidate.profiles.size()>30 || candidate.controlledCountry<0 || candidate.controlledCountry>=int(candidate.profiles.size()) || candidateClock.speed<1 || candidateClock.speed>5)throw std::runtime_error("Invalid saved world");
 if(info.format>=9){
  if(candidate.visualState.nextId==0||candidate.visualState.effects.size()>128||candidate.visualState.scars.size()>candidate.tiles.size())throw std::runtime_error("Invalid saved visual state");
  const auto valid=[&](const auto& event){return event.id>0&&event.id<candidate.visualState.nextId&&event.kind>=1&&event.kind<=3&&std::isfinite(event.birth)&&event.birth>=0&&std::isfinite(event.position.x)&&std::isfinite(event.position.y)&&event.position.x>=-100&&event.position.y>=-100&&event.position.x<candidate.size*70.+100&&event.position.y<candidate.size*60.+100;};
  for(const auto& [tile,events]:candidate.visualState.scars){if(tile<0||tile>=int(candidate.tiles.size()))throw std::runtime_error("Invalid saved scar tile");for(const auto& event:events)if(!valid(event))throw std::runtime_error("Invalid saved ground scar");}
  for(const auto& event:candidate.visualState.effects)if(!valid(event))throw std::runtime_error("Invalid saved blast effect");
 }
 for(auto& d:candidate.divisions)if(!candidate.contains(d.q,d.r)||d.owner<0||d.owner>=int(candidate.profiles.size()))throw std::runtime_error("Invalid saved division");
 if(info.format>=4) {
  const auto validTile=[&](int tile){return tile>=0 && tile<int(candidate.tiles.size());};
  if(candidate.strategic.strikes.size()>4096 || candidate.strategic.batteries.size()>30000 ||
     !std::isfinite(candidate.strategic.hours) || candidate.strategic.hours<0)throw std::runtime_error("Invalid saved strategic operations");
  for(const auto& battery:candidate.strategic.batteries) {
   if(battery.id<1 || battery.owner<0 || battery.owner>=int(candidate.profiles.size()) || !validTile(battery.tile) ||
      !std::isfinite(battery.health) || battery.health<0 || battery.health>1 || !std::ranges::all_of(battery.route,validTile))
    throw std::runtime_error("Invalid saved missile battery");
  }
  for(const auto& strike:candidate.strategic.strikes) {
   const auto& order=strike.order;
   if(strike.id<1 || order.owner<0 || order.owner>=int(candidate.profiles.size()) || !validTile(order.origin) ||
      std::ranges::find(hoi5::strategicWeapons,order.weapon)==hoi5::strategicWeapons.end() || order.count<1 || order.count>8 ||
      order.targets.empty() || order.targets.size()>8 || !std::ranges::all_of(order.targets,validTile) || strike.projectiles.size()>8 ||
      (order.platform!=hoi5::StrikePlatform::ground && order.platform!=hoi5::StrikePlatform::air) ||
      strike.phase<hoi5::StrikePhase::preparing || strike.phase>hoi5::StrikePhase::cancelled ||
      (strike.active() && order.platform==hoi5::StrikePlatform::air && (order.source<0 || order.source>=int(candidate.air.wings.size()))))
    throw std::runtime_error("Invalid saved strategic strike");
   for(const auto& salvo:strike.projectiles)if(!salvo.weapon || !validTile(salvo.origin) || !validTile(salvo.current) || !validTile(salvo.target) ||
      !std::isfinite(salvo.remaining) || salvo.remaining<0 || !std::isfinite(salvo.distance) || salvo.distance<=0)
    throw std::runtime_error("Invalid saved strategic projectile");
  }
 }
 for(auto& d:candidate.divisions) {
  for(const auto& design:hoi5::divisionTemplates) if(d.design->key==design.key && !design.key.empty()) {d.design=&design;break;}
  if(d.design->key.empty()) for(const auto& design:candidate.playerDesigns) if(d.design->name==design->design.name && d.design->capacity==design->design.capacity){d.design=&design->design;break;}
 }
 if(legacy){candidate.tileStorageSnapshots.resize(candidate.profiles.size());candidate.refreshControlledSummary();if(candidate.campaignSeed==0)candidate.campaignSeed=candidate.news.seedValue();}
 if(info.format<3) {
  // Old populations included serving troops. Seed civilian cohorts once, then
  // remove only the people actually alive in deployed formations.
  candidate.ensureDemographics();
  std::vector<double> serving(candidate.profiles.size());
  for(const auto& unit:candidate.divisions)
   if(unit.combat.strength>0 && unit.manpower>0)serving[unit.owner]+=unit.manpower;
  for(int owner=0;owner<int(serving.size());++owner) {
   double missing=std::max(0.,serving[owner]-candidate.civilianRecruitable(owner));
   // Old saves have no age/sex data. Calibrate that initial estimate to the
   // known serving army, transferring residents without inventing population.
   for(int i=0;i<int(candidate.tiles.size()) && missing>1e-9;++i) {
    if(candidate.tiles[i].owner!=owner || candidate.tiles[i].water)continue;
    auto& cohorts=candidate.demographics[i].cohorts;
    for(int cohort=0;cohort<6 && missing>1e-9;++cohort)if(cohort!=2) {
     const double moved=std::min(missing,cohorts[cohort]);
     cohorts[cohort]-=moved;cohorts[2]+=moved;missing-=moved;
    }
   }
  }
  candidate.refreshDemographicTotals();
  candidate.refreshDemographicTotals();
  for(const auto& unit:candidate.divisions)
   if(unit.combat.strength>0 && unit.manpower>0)candidate.mobilizePeople(unit.owner,unit.manpower);
  for(int owner=0;owner<int(candidate.profiles.size());++owner)candidate.refreshManpowerReserve(owner);
  if(candidate.demographicEconomyDirty)candidate.rebuildEconomy();
  if(candidate.demographicEconomyDirty)candidate.rebuildEconomy();
 } else {
  if(candidate.demographics.size()!=candidate.tiles.size())throw std::runtime_error("Invalid saved demographics");
  for(const auto& population:candidate.demographics)for(double cohort:population.cohorts)
   if(!std::isfinite(cohort) || cohort<0)throw std::runtime_error("Invalid saved demographic cohort");
  candidate.ensureDemographics();
 }
 if(info.format<7)candidate.migrateExclusiveResearch();
 if(info.format>=8) {
  if(candidate.strategyCampaign.brains.size()>candidate.profiles.size() || candidate.strategyCampaign.agreements.size()>4096 || candidate.strategyCampaign.events.size()>8192 ||
     candidate.strategyCampaign.cooperationStories.size()>4096 || candidate.strategyCampaign.playerObjectives.size()>128 || candidate.strategyCampaign.knownAgreements.size()>4096)
   throw std::runtime_error("Invalid saved strategy collections");
  for(const auto& brain:candidate.strategyCampaign.brains) {
   if(brain.memories.size()>candidate.profiles.size() || int(brain.plan.kind)<0 || int(brain.plan.kind)>=int(hoi5::StrategicKind::count) ||
      int(brain.plan.phase)<0 || int(brain.plan.phase)>int(hoi5::StrategicPhase::cancelled) ||
      !std::isfinite(brain.plan.moneyReserved) || brain.plan.moneyReserved<0 || !std::isfinite(brain.plan.progress))
    throw std::runtime_error("Invalid saved strategy plan");
   for(double trait:brain.personality.values)if(!std::isfinite(trait) || trait<0 || trait>1)throw std::runtime_error("Invalid saved personality");
   for(const auto& support:brain.supportingPlans)if(int(support.kind)<0 || int(support.kind)>=int(hoi5::StrategicKind::count) ||
       int(support.phase)<0 || int(support.phase)>int(hoi5::StrategicPhase::cancelled) || !std::isfinite(support.moneyReserved) || support.moneyReserved<0)
    throw std::runtime_error("Invalid saved supporting strategy");
   for(const auto& [other,memory]:brain.memories) {
    if(other<0 || other>=int(candidate.profiles.size()) || !std::isfinite(memory.gratitude) || !std::isfinite(memory.grievance) || !std::isfinite(memory.trust))
     throw std::runtime_error("Invalid saved diplomatic memory");
   }
  }
  for(const auto& agreement:candidate.strategyCampaign.agreements)
   if(agreement.proposer<0 || agreement.partner<0 || agreement.target<0 || agreement.proposer>=int(candidate.profiles.size()) ||
      agreement.partner>=int(candidate.profiles.size()) || agreement.target>=int(candidate.profiles.size()) ||
      !std::isfinite(agreement.budgetLimit) || agreement.budgetLimit<0 || !std::isfinite(agreement.spent) || agreement.spent<0 || agreement.spent>agreement.budgetLimit+1. ||
      int(agreement.role)<0 || int(agreement.role)>int(hoi5::CooperationRole::finance) ||
      int(agreement.signal)<0 || int(agreement.signal)>int(hoi5::CooperationSignal::withdrawal) ||
      int(agreement.strategy)<0 || int(agreement.strategy)>=int(hoi5::StrategicKind::count))throw std::runtime_error("Invalid saved cooperation");
  for(const auto& [achievement,hour]:candidate.strategyCampaign.achievements)
   if(achievement<0 || achievement>=int(hoi5::strategicAchievements.size()) || hour<0)throw std::runtime_error("Invalid saved achievement");
  for(const auto& [tile,objective]:candidate.strategyCampaign.playerObjectives)
   if(tile<0 || tile>=int(candidate.tiles.size()) || objective.tile!=tile || objective.country<0 || objective.country>=int(candidate.profiles.size()) || objective.created<0)
    throw std::runtime_error("Invalid saved player objective");
 }
 candidate.validateResearchVehicles();candidate.ensureResearch();
 if(info.format>=6 && info.format<11 && candidate.controlledCountry>=0 &&
    candidate.controlledCountry<int(candidate.vehicleCountries.size()) &&
    !candidate.vehicleCountries[candidate.controlledCountry].lines.empty())candidate.rebuildEconomy();
 candidate.saveBacking=archive.backing;clock=candidateClock;return candidate;
 };
 if(info.format==1){try{return decode(false);}catch(const std::exception&){return decode(true);}}
 return decode(false);
}
inline std::vector<Info> list(const std::filesystem::path& directory) {
 std::vector<Info> result;std::error_code ec;
 std::map<std::filesystem::path,std::filesystem::file_time_type> modified;
 for(std::filesystem::directory_iterator it(directory,ec),end;!ec && it!=end;it.increment(ec)) {
  if(it->path().extension()!=".h5save")continue;
  std::error_code timeError;const auto time=it->last_write_time(timeError);
  modified[it->path()]=timeError?std::filesystem::file_time_type::min():time;
  try {std::ifstream input(it->path(),std::ios::binary);result.push_back(header(input,it->path()));}
  catch(const std::exception& e){Info info;info.path=it->path();info.error=e.what();result.push_back(info);}
 }
 std::ranges::sort(result,[&](const Info& a,const Info& b){
  if(modified[a.path]!=modified[b.path])return modified[a.path]>modified[b.path];
  return a.path.filename()<b.path.filename();
 });return result;
}
}
