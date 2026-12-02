#pragma once
inline int checkAIFinance() {
    const auto require=[](bool condition,const char* why){if(!condition)throw std::runtime_error(why);};
    auto test=generateWorld(20,3,918273,1);test.startBots(918273);
    auto& bot=test.supplyBots.front();const int owner=bot.owner;
    test.treasury[owner]={};test.treasury[owner].population=1e7;
    test.profiles[owner].budget=2e6;
    require(!test.production[owner].lines.empty(),"Missing production fixture");
    auto line=test.production[owner].lines.front();line.recipe="tank";line.plannedUnits=1e6;
    test.production[owner].lines={line};
    const auto envelope=test.botFiscalEnvelope(owner);
    require(envelope.coreBalance>0 && envelope.equipment>0,"Positive recurring income must allow funded production");
    require(envelope.research+envelope.equipment+envelope.vehicles<=envelope.discretionary+.001,"Optional spending exceeded the shared budget");
    const auto funded=test.fundedProduction(owner,6);
    const double productionCost=funded.lines.front().plannedUnits*test.equipmentProductionCost("tank")*6./720.;
    require(productionCost<=envelope.equipment*6./720.+.001,"Production spent operating reserves");
    require(test.profiles[owner].budget==2e6,"Forecasting spent money");
    require(test.botInvestmentCredit(owner)==0 && test.botRecoveryCredit(owner)>0,"Construction must not silently borrow survival credit");
    test.profiles[owner].budget=6e6;
    require(!test.performForeignAction(owner,0,hoi5::foreignActions[0],0.,true).empty() && test.profiles[owner].budget==6e6,"Paid diplomacy consumed the operating reserve");
    test.profiles[owner].budget=1e8;
    require(test.performForeignAction(owner,0,hoi5::foreignActions[0],0.,true).empty(),"Affordable paid diplomacy was blocked");
    const double paid=test.profiles[owner].budget;
    require(!test.performForeignAction(owner,2,hoi5::foreignActions[0],0.,true).empty() && test.profiles[owner].budget==paid,"Bot bypassed monthly spending restraint by changing diplomacy target");
    auto& politics=test.diplomacy.countries[owner];politics.support=.3;politics.unrest=.5;politics.capital=10.;
    const auto alliance=std::ranges::find(hoi5::foreignActions,hoi5::ForeignAction::alliance,&hoi5::ForeignActionInfo::action);
    require(!test.performForeignAction(owner,2,*alliance,0.,true).empty() && politics.capital==10.,"Optional diplomacy consumed domestic crisis capital");
    test.profiles[owner].budget=-3e6;test.difficulty=3;test.lobbyDifficulty.fill(3);
    bot.nextEmergencyDay=test.diplomacy.day+100;
    const int capital=test.capitals[owner];test.tiles[capital].owner=0;
    test.checkpointFinance(hoi5::FinanceKind::other);
    const double before=test.profiles[owner].budget;
    require(test.botEmergencySupport(bot),"Impossible solvency was blocked by cooldown, positive income or unsafe capital");
    require(test.profiles[owner].budget>=5e6,"Impossible grant did not repay debt and leave operating cash");
    require(bot.nextEmergencyDay==test.diplomacy.day+100,"Financial aid changed the military cooldown");
    require(std::abs(test.strategyCampaign.brains[owner].emergencyMoney-(test.profiles[owner].budget-before))<.001,"Grant accounting lost actual money");
    test.tiles[capital].owner=owner;
    require(!test.botEmergencySupport(bot),"Solvent Impossible received repeated emergency money");
    auto recovery=generateWorld(20,2,146591,1);recovery.startBots(146591);
    auto& recovering=recovery.supplyBots.front();const int country=recovering.owner;
    recovery.treasury[country]={};recovery.treasury[country].population=1e5;recovery.profiles[country].budget=-1e6;
    recovery.reviewBotStandingCosts(recovering);
    require(recovery.diplomacy.countries[country].taxes[2]==1 && recovering.demobilizedDivisions==0,"Fiscal review failed to use a legal business-tax lever before demobilizing");
    auto& reform=recovery.diplomacy.countries[country];reform.taxes={0,1,2};reform.capital=2.;reform.unrest=.8;reform.support=.2;
    reform.taxReady.fill(0);recovering.nextFiscalReview=0;recovery.diplomacy.relation(country,0).war=true;
    recovery.reviewBotStandingCosts(recovering);
    require(reform.taxes[1]==2 && reform.capital==0. && recovering.demobilizedDivisions==0,"Wartime fiscal reform was blocked or wrongly demobilized the army");
    auto campaign=generateWorld(20,3,146591,1);campaign.startBots(146591);
    for(int hour=6;hour<=48;hour+=6)campaign.advance(6,nullptr,hour==48?std::optional{1}:std::nullopt);
    for(int country=0;country<int(campaign.profiles.size());++country) {
        const auto& account=campaign.financeAudit[country];double sum=0.;for(double amount:account.totals)sum+=amount;
        require(std::abs(campaign.profiles[country].budget-account.opening-sum)<.01,"Actual cash movements do not reconcile");
    }
    std::cout<<"AI shared spending budget, no construction overdraft, independent Impossible solvency and cash reconciliation passed\n";
    return 0;
}
