#pragma once
inline int checkAIFinance() {
    const auto require=[](bool condition,const char* why){if(!condition)throw std::runtime_error(why);};
    {
        auto exports=generateWorld(20,3,918273,1);exports.startBots(918273);auto& seller=exports.supplyBots.front();
        exports.diplomacy.countries[seller.owner].externalAccess=false;
        exports.stockpiles[seller.owner]["gold"]=1e6;exports.stockpiles[seller.owner]["food"]=200000.;
        hoi5::VehicleRecipe tagged;tagged.id=exports.vehicleModels.nextId++;tagged.design.kind=hoi5::VehicleKind::tank;
        exports.vehicleModels.recipes.push_back(tagged);exports.vehicleCountries[seller.owner].stock.models[tagged.id]=1e6;
        exports.stockpiles[seller.owner]["tank"]=1e6;
        exports.profiles[0].budget=1e9;exports.market.contracts={{0,"food",true,5000.},{0,"tank",true,5000.}};
        seller.tasks.clear();seller.importTargets.clear();
        exports.planBotExports(seller,{{"food",10000.}},{{"food",1000.}},{});
        require(hoi5::value(seller.exportTargets,"gold")==0.,"Gold without buyers displaced real exports");
        require(hoi5::value(seller.exportTargets,"tank")==0.,"Tagged custom models became undeliverable generic tank exports");
        require(hoi5::value(seller.exportTargets,"food")>0 && hoi5::value(seller.exportTargets,"food")<=5000.,"Country food order did not create an export opportunity");
        exports.botLedger={};exports.botLedger.sample(seller.owner,0.);
        exports.botLedger.advance(seller.owner,168.);exports.botHours=168;
        seller.recurringImportCost=1000.;seller.sustainableExportIncome=0.;seller.tradeBalance=-1e9;
        exports.botLedger.record(seller.owner,hoi5::FlowKind::import,"tank",10000.);
        require(exports.botRecurringTrade(seller)==-1000.,"One-time equipment purchase became perpetual import upkeep");
    }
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
    {
        auto insolvent=generateWorld(30,3,146591,1);insolvent.startBots(146591);
        auto& country=insolvent.supplyBots.front();
        const int id=country.owner;
        auto& policy=insolvent.diplomacy.countries[id];
        policy.food=policy.goods=.05;policy.unrest=.85;policy.support=.20;policy.crisisDays=300;
        policy.taxes={2,2,2};policy.capital=20.;
        insolvent.profiles[id].budget=-24e6;
        insolvent.treasury[id].population=1e6;
        insolvent.treasury[id].companies=3e5;
        insolvent.treasury[id].government=2e6;
        country.emergencyDebt=500000.;
        const double opening=insolvent.profiles[id].budget-country.emergencyDebt;
        insolvent.manageBotArrears(country);
        require(insolvent.profiles[id].budget==0. && country.emergencyDebt==24.5e6 &&
            insolvent.profiles[id].budget-country.emergencyDebt==opening,"Restructuring erased arrears or created net wealth");
        require(insolvent.taxedTreasury(id).government<2e6 && insolvent.botFiscalEnvelope(id).discretionary==0.,
            "Insolvent bot retained fully funded administration and discretionary spending");
        insolvent.reviewBotStandingCosts(country);
        require(policy.taxes[0]==1,"A population tax lock prevented relief during prolonged hardship");
        insolvent.profiles[id].budget=500000.;
        insolvent.stockpiles[id].clear();
        insolvent.market.contracts.clear();
        insolvent.executeWeeklyMarket(0);
        require(hoi5::value(insolvent.stockpiles[id],"food")>0. &&
            hoi5::value(insolvent.stockpiles[id],"consumer_goods")>0.,
            "An insolvent bot with operating cash failed to buy household supplies");
        require(country.emergencyDebt==24.5e6,"Household imports changed previous arrears");
    }
    auto campaign=generateWorld(20,3,146591,1);campaign.startBots(146591);
    for(int hour=6;hour<=48;hour+=6)campaign.advance(6,nullptr,hour==48?std::optional{1}:std::nullopt);
    for(int country=0;country<int(campaign.profiles.size());++country) {
        const auto& account=campaign.financeAudit[country];double sum=0.;for(double amount:account.totals)sum+=amount;
        require(std::abs(campaign.profiles[country].budget-account.opening-sum)<.01,"Actual cash movements do not reconcile");
    }
    std::cout<<"AI shared spending budget, no construction overdraft, independent Impossible solvency and cash reconciliation passed\n";
    return 0;
}
