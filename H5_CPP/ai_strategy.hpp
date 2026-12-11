#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <map>
#include <set>
#include <string_view>
#include <string>
#include <vector>
#include "achievement_rules.hpp"

namespace hoi5 {
enum class StrategicTrait { survival, expansion, aggression, risk, cooperation, loyalty, grievance, patience, autonomy, count };
struct StrategicPersonality {
    std::array<double,9> values{};
    double playerAffinity{}, playerRivalry{};
    bool initialized{};
    double operator[](StrategicTrait trait) const {return values[std::size_t(trait)];}
    void generate(unsigned seed,int owner) {
        std::uint64_t state=std::uint64_t(seed)^(std::uint64_t(owner+1)*0x9e3779b97f4a7c15ull);
        const auto draw=[&]() {state+=0x9e3779b97f4a7c15ull;auto x=state;x=(x^(x>>30))*0xbf58476d1ce4e5b9ull;x=(x^(x>>27))*0x94d049bb133111ebull;return double((x^(x>>31))>>11)*0x1.0p-53;};
        static constexpr std::array<std::array<double,9>,6> profiles{{
            {.85,.2,.2,.2,.8,.75,.45,.8,.5},
            {.65,.85,.8,.35,.6,.45,.75,.9,.75},
            {.8,.45,.35,.4,.4,.75,.5,.8,.9},
            {.55,.8,.8,.8,.65,.25,.45,.35,.55},
            {.7,.35,.25,.4,.9,.65,.35,.7,.4},
            {.65,.65,.75,.55,.5,.65,.9,.85,.8}
        }};
        values=profiles[std::min<std::size_t>(5,std::size_t(draw()*6.))];
        for(auto& value:values)value=std::clamp(value+(draw()-.5)*.4,.05,.95);
        playerAffinity=draw();playerAffinity*=playerAffinity;
        playerRivalry=draw();playerRivalry*=playerRivalry;initialized=true;
    }
};
enum class StrategicKind {
    protector, counterweight, neutrality, buffer, backupPartner, exitBeforeDisaster,
    supplyInsurance, sovereignty, tradeFriendship, investPartner, warChest, embargo,
    limitedWar, logistics, militaryIndustryStrike, diversion, secondFront, attrition,
    counterattack, revenge, twoFronts, frontAndRear, rescueAlly, jointDeterrence,
    commonWindow, refuseSacrifice, changeProtector, betrayal, independence, repayFriend,
    rearmament, recovery, lastReserve, doubleGame, doctrineChange, escalation, count
};
inline constexpr std::array<std::string_view,36> strategicNames{
    "Под защитой сильного","Противовес","Дружелюбный нейтралитет","Сохранить буфер","Запасной партнёр","Выход до катастрофы",
    "Страховка поставок","Своя промышленная опора","Дружба через торговлю","Помощь будущему партнёру","Касса войны","Экономическое давление",
    "Короткая война","Сначала снабжение","Удар по способности воевать","Приманка и резерв","Второй фронт","Оборона до истощения",
    "Контрудар после восстановления","Ограниченный реванш","Два направления","Фронт и тыл","Спасение союзника","Совместное сдерживание",
    "Окно общего удара","Отказ от роли расходника","Смена покровителя","Выгодное предательство","Зависимость, которая раздражает","Долг важнее выгоды",
    "Окно перевооружения","Восстановление с гарантией","Возвращение с края","Двойная игра","Резкая смена доктрины","Крайняя эскалация"};
enum class StrategicPhase { proposed, preparing, ready, executing, succeeded, failed, cancelled };
enum class StrategicReason { none, selected, conditionsLost, unaffordable, deadline, achieved, emergency, partnerWithdrawn };
struct StrategicMemory {
    double gratitude{}, grievance{}, trust=.5, fear{}, rivalry{}, attachment{}, dependency{};
    int lostRegion=-1,lastHour{};
    double lastBudget{},lastLand{};
    bool wasWar{},wasAllied{};
    double aidGiven{},aidReceived{},peakDependency{};
    int alliedSince=-1,embargoSince=-1,warSince=-1,lastPeace=-1,wins{},lostSince=-1,recoveredSince=-1;
    bool betrayed{},aidInCrisis{},rescued{},aggressor{};
    int crisisAidHour=-1;
    bool recoveredAfterAid{};
    int startOwnLand{},startOtherLand{},emergencyAtWarStart{},emergencyKindsAtWarStart{};
    std::array<int,3> emergencyCountsAtWarStart{};
    int tradeBlockedSince=-1,tradeRestoredHour=-1;
    int militaryHelpHour=-1,capitalRescueHour=-1,capitalRescueTile=-1;
    int bufferThreat=-1,bufferDefenseStart=-1,bufferInitialLand{},bufferCapital=-1;
    void decay(int hour,double persistence) {
        const double elapsed=std::max(0,hour-lastHour);
        const double factor=std::exp(-elapsed/(720.*(6.+18.*persistence)));
        gratitude*=factor;grievance*=factor;lastHour=hour;
    }
};
struct StrategicPlan {
    int id{},target=-1,region=-1,partner=-1,created{},reviewAt{},deadline{},phaseSince{};
    StrategicKind kind=StrategicKind::recovery;
    StrategicPhase phase=StrategicPhase::proposed;
    StrategicReason reason=StrategicReason::none;
    double score{},moneyReserved{},initialLand{},initialPower{},progress{},initialTargetPower{},initialTargetBudget{},initialBudget{};
    int initialResearchCount{};
    double initialModernEquipment{};
    bool active() const {return phase<=StrategicPhase::executing;}
};
enum class CooperationSignal { proposal, conditional, commitment, ready, delay, warning, withdrawal };
enum class CooperationRole { front, secondFront, supplier, reserve, finance };
struct CooperationAgreement {
    int id{},proposer=-1,partner=-1,target=-1,created{},expires{},readyAfter{};
    CooperationSignal signal=CooperationSignal::proposal;
    CooperationRole role=CooperationRole::reserve;
    StrategicKind strategy=StrategicKind::jointDeterrence;
    double budgetLimit{},spent{};
    bool accepted{},partnerReady{},proposerReady{},ended{};
    bool proposerHadTargetTrade{},partnerHadTargetTrade{};
    int brokenBy=-1;
    int warningSince=-1;
};
struct CooperationStory {
    int id{},proposer=-1,partner=-1,target=-1,created{},sourcePlan{},declinedHour=-1,warStarted=-1;
    int initialProposerLand{},initialTargetLand{},initialWinsA{},initialWinsB{};
    int initialObserverTargetWins{};
    bool accepted{},partnerBroke{},ended{},proposerFailed{},bothAtWar{};
    int peaceSince=-1;
};
struct PlayerStrategicObjective {int tile{},country=-1,created{},completed=-1;};
struct StrategicEvent {int hour{},owner=-1,target=-1,plan{},kind{};StrategicReason reason{};double amount{};};
struct StrategicBrain {
    StrategicPersonality personality;
    std::map<int,StrategicMemory> memories;
    StrategicPlan plan;
    std::array<StrategicPlan,2> supportingPlans;
    int nextReview{},nextPlanId=1,lastAction{},lastSignal{},nextStrike{},peaceSince{};
    int nextRegionReview{};
    std::array<int,36> selected{},succeeded{},failed{},cancelled{};
    std::array<int,21> actions{};
    int emergencyUses{},strikes{},nuclearStrikes{},plansDisrupted{};
    unsigned emergencyKinds{};
    std::array<int,3> emergencyKindCounts{};
    double emergencyMoney{},aidGiven{},aidReceived{};
    double landlockedShipsBase{};
    bool peacefulBeforeAggression{},friendlyBeforeAggression{};
    int aggressionHour=-1;
    int lastOffensiveHour=-1;
    int lastNuclearAttackHour=-1,nuclearAttacker=-1;
};
struct StrategicCampaign {
    std::vector<StrategicBrain> brains;
    std::vector<CooperationAgreement> agreements;
    std::deque<StrategicEvent> events;
    int nextAgreement=1;
    std::map<int,int> achievements;
    std::set<std::pair<int,int>> playerEquipmentDeliveries;
    std::map<int,std::pair<int,int>> discoveredReserves;
    std::map<int,std::set<int>> disruptedKinds;
    std::set<int> strongOffers;
    int sanctionInitiator=-1,sanctionPeak{};
    std::map<int,int> knownAgreements;
    std::vector<CooperationStory> cooperationStories;
    int nextIntelligenceHour{};
    std::map<int,PlayerStrategicObjective> playerObjectives;
    int peaceMediationHour=-1;
    bool achievementsEnabled=true;
    int firstNuclearOwner=-1,firstNuclearHour=-1;
    void record(StrategicEvent event) {
        events.push_back(event);
        // Detailed campaign exports drain this bounded diagnostic history.
        while(events.size()>8192)events.pop_front();
    }
};
struct StrategicCandidate {
    StrategicKind kind;int target=-1,region=-1,partner=-1;double score{};
    double baseScore{},scarcityCost{},militaryRisk{},relationCost{};
};
struct StrategyDebugLine {std::string text;int state=0;};
inline double strategicUtility(double benefit,double fit,double memory,double urgency,double cost,double risk,double consequences,double dependency) {
    return benefit+fit+memory+urgency-cost-risk-consequences-dependency;
}
inline bool strategicMaySwitch(double current,double alternative) {
    return alternative>current+std::max(5.,std::abs(current)*.15);
}
}
