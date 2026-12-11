// Audit state is diagnostic, not serialized and never used as a gameplay input.
    void recordFinance(int owner,hoi5::FinanceKind kind,double amount) {
        if(owner<0 || owner>=int(profiles.size()))return;
        financeAudit.resize(profiles.size());auto& account=financeAudit[owner];
        if(!account.initialized){account.initialized=true;account.opening=account.tracked=profiles[owner].budget-amount;}
        account.totals[std::size_t(kind)]+=amount;account.tracked+=amount;
    }
    void checkpointFinance(hoi5::FinanceKind kind) {
        financeAudit.resize(profiles.size());
        for(int owner=0;owner<int(profiles.size());++owner) {
            auto& account=financeAudit[owner];
            if(!account.initialized){account.initialized=true;account.opening=account.tracked=profiles[owner].budget;}
            recordFinance(owner,kind,profiles[owner].budget-account.tracked);
        }
    }
    const hoi5::BotSupplyState* fiscalBot(int owner) const {
        const auto it=std::ranges::find(supplyBots,owner,&hoi5::BotSupplyState::owner);
        return it==supplyBots.end()?nullptr:&*it;
    }
    bool botFiscalRecovery(const hoi5::BotSupplyState& bot) const {
        if(hoi5::legacyBotFinance())return false;
        const auto& policy=diplomacy.countries[bot.owner];
        const double cash=profiles[bot.owner].budget;
        return bot.emergencyDebt>0. || cash<0. ||
            (cash<5e6 && std::min(policy.food,policy.goods)<.85);
    }
    void budgetBotCivilianServices(int owner,hoi5::TreasuryFlows& flows) const {
        const auto* bot=fiscalBot(owner);
        if(!bot || !botFiscalRecovery(*bot))return;
        // Finance wages and debt payments first, then apportion civilian
        // operating costs from revenue while reserving cash for necessities.
        const double revenue=flows.population+flows.companies;
        const double available=std::max(0.,revenue-flows.army-flows.debtService);
        const double civil=flows.government+flows.infrastructure+flows.social;
        const double scale=civil>0.?std::min(1.,available*.66/civil):1.;
        flows.government*=scale;
        flows.infrastructure*=scale;
        flows.social*=scale;
        flows.pensions*=scale;
        flows.children*=scale;
        flows.disability*=scale;
        flows.localServices*=scale;
        flows.politicalPrograms=0.;
    }
    void manageBotArrears(hoi5::BotSupplyState& bot,bool repay=true) {
        if(hoi5::legacyBotFinance())return;
        const int owner=bot.owner;
        auto& balance=profiles[owner].budget;
        const auto& policy=diplomacy.countries[owner];
        if(balance<-1e6 &&
           policy.crisisDays>=30. && std::min(policy.food,policy.goods)<.8 && !botAtWar(owner)) {
            const double moved=-balance;
            bot.emergencyDebt+=moved;
            balance=0.;
            recordFinance(owner,hoi5::FinanceKind::restructuring,moved);
        }
        // Repay outstanding principal from excess cash. Keep operating cash
        // available if food or goods still fail to reach households.
        if(!repay || bot.emergencyDebt<=0. || std::min(policy.food,policy.goods)<.90)return;
        const auto flows=taxedTreasury(owner);
        const double net=botCoreBalance(bot);
        const double reserve=std::max(25000.,flows.expenses()*1.5+bot.recurringImportCost);
        const double payment=std::min({bot.emergencyDebt,std::max(0.,balance-reserve),
            std::max(0.,net)*.35/30.});
        bot.emergencyDebt-=payment;
        balance-=payment;
        if(payment>0.)recordFinance(owner,hoi5::FinanceKind::restructuring,-payment);
    }
    double protestCost(int owner) const {
        const double population=std::max(0.,profiles[owner].population);
        return std::min(1e6,population*.08);
    }
    double botRecurringTrade(const hoi5::BotSupplyState& bot) const {
        double imports=bot.recurringImportCost;
        double exports=bot.sustainableExportIncome;
        double sold=0.;
        const double hours=botLedger.visitObservedRates(bot.owner,botHours,[&](const auto& flow,double amount) {
            if(std::get<0>(flow)==hoi5::FlowKind::export_)sold+=std::max(0.,amount)*market.unitPrice(bot.owner,std::get<1>(flow),false);
        },true,120.);
        if(hours>=120.) {
            // Equipment purchases, construction imports and stockpile filling
            // already reduce cash. They are not permanent monthly upkeep.
            // The economy review prices observed imports capped by its real
            // recurring material deficit, separately from reserve targets.
            exports=std::min(exports,sold);
            return exports-imports;
        }
        return std::min(bot.tradeBalance,exports-imports);
    }
    hoi5::BotFiscalEnvelope botFiscalEnvelope(int owner) const {
        hoi5::BotFiscalEnvelope result;
        const auto* bot=fiscalBot(owner);if(!bot || owner>=int(treasury.size()))return result;
        const auto flows=taxedTreasury(owner);
        result.coreBalance=botCoreBalance(*bot);
        result.reserve=std::max(5e6,(flows.expenses()+botExpectedUnrestCost(owner))*.5+bot->recurringImportCost*.25);
        if(botFiscalRecovery(*bot))return result;
        const double surplus=std::max(0.,result.coreBalance);
        const double recovery=profiles[owner].budget<result.reserve?surplus*.5:surplus*.15;
        const double bridge=std::max(0.,profiles[owner].budget-result.reserve*2.)/12.;
        result.discretionary=std::max(0.,surplus-recovery+bridge);
        if(owner<int(research.size()))for(const auto& slot:research[owner].slots)
            if(const auto* technology=hoi5::researchTechnology(slot.technology))result.research+=technology->dailyCost*30.;
        if(owner<int(production.size()))for(const auto& line:production[owner].lines)
            result.equipment+=line.plannedUnits*equipmentProductionCost(line.recipe);
        if(owner<int(vehicleCountries.size()))for(const auto& line:vehicleCountries[owner].lines)
            if(const auto* recipe=vehicleModels.find(line.model))result.vehicles+=std::max(0.,line.power)*recipe->money/std::max(.001,recipe->work);
        result.research=std::min(result.research,result.discretionary*.15);
        const double demand=result.equipment+result.vehicles;
        // Reserve a fifth of the same optional envelope for inter-country
        // equipment purchases, rather than spending that money a second time.
        const double scale=demand>0?std::min(1.,std::max(0.,result.discretionary-result.research)*.8/demand):0.;
        result.equipment*=scale;result.vehicles*=scale;
        return result;
    }
    double botExpectedUnrestCost(int owner) const {
        const auto& policy=diplomacy.countries[owner];
        return policy.unrest>=.70 || policy.protestPending==3?protestCost(owner):0.;
    }
    double botCoreBalance(const hoi5::BotSupplyState& bot) const {
        const auto flows=taxedTreasury(bot.owner);
        return flows.balance()-flows.loanRepayments+botRecurringTrade(bot)-botExpectedUnrestCost(bot.owner);
    }
    double botInvestmentCredit(int owner) const {return hoi5::legacyBotFinance()?botRecoveryCredit(owner):0.;}
    std::vector<double> constructionRecoveryCredit() const {
        return hoi5::legacyBotFinance()?marketRecoveryCredit():std::vector<double>(profiles.size());
    }
    void planBotRecoveryImports(const hoi5::BotSupplyState& bot,double limit) {
        const int owner=bot.owner;
        const double cash=std::max(0.,profiles[owner].budget)*.75;
        const double weekly=hoi5::Market::weeklyFraction;
        const auto [observed,span]=botLedger.rates(owner,botHours);
        hoi5::Stockpile household;
        double volume=0.,cost=0.;
        for(const std::string_view key:{"food","consumer_goods"}) {
            const double need=hoi5::value(production[owner].passive[hoi5::upkeep].inputs,key);
            double made=0.;
            if(span>=24.) {
                const auto rate=observed.find({hoi5::FlowKind::output,key,-1});
                if(rate!=observed.end())made=std::max(0.,rate->second);
            }
            if(key=="food")
                for(const auto& line:production[owner].lines)
                    if(line.recipe=="consumer_goods")made=std::max(0.,made-hoi5::value(line.inputs,"food"));
            const double stock=hoi5::value(stockpiles[owner],key);
            const double gap=std::max(0.,need-made);
            const double buffer=std::max(0.,need*weekly-stock)/weekly;
            const double posted=market.contractAmount(owner,key,true);
            const double amount=std::min(std::max(gap+buffer*.35,std::min(posted,need)),
                hoi5::freeStorage(capacities[owner],stockpiles[owner],key)/weekly);
            household[key]=amount;
            volume+=amount;
            cost+=amount*market.unitPrice(owner,key,true)*weekly;
        }
        // Size both orders together. Posting food first must never consume the
        // physical quota or cash needed to post the second household order.
        const double credit=botRecoveryCredit(owner);
        const double share=std::max(0.,std::min({1.,volume>0.?limit/volume:1.,cost>0.?(cash+credit)/cost:1.}));
        const auto old=market.normalizedContracts();
        for(const auto& entry:old)if(entry.country==owner && (entry.buy || hoi5::value(household,entry.resource)>1e-8))
            market.changeContract(owner,entry.resource,entry.buy,-entry.amount,limit*2.);
        for(const auto& [key,amount]:household)
            if(amount*share>1e-8)changeResourceContract(owner,key,true,amount*share,limit);
        double materialVolume=std::max(0.,limit-volume*share);
        double materialCash=std::max(0.,cash-cost*share);
        for(const auto& entry:old) {
            if(entry.country!=owner || !entry.buy || household.contains(entry.resource) ||
               !hoi5::Market::recoveryResource(entry.resource))continue;
            const double price=market.unitPrice(owner,entry.resource,true)*weekly;
            const double amount=std::min({entry.amount,materialVolume,materialCash/price});
            if(amount<=1e-8 || !changeResourceContract(owner,entry.resource,true,amount,limit))continue;
            materialVolume-=amount;
            materialCash-=amount*price;
        }
    }
    void capBotImportContracts() {
        if(hoi5::legacyBotFinance())return;
        const auto orders=market.normalizedContracts();
        const auto capacities=hoi5::Market::monthlyCapacity(tiles,profiles);
        for(const auto& bot:supplyBots) {
            const int owner=bot.owner;if(owner<0 || owner>=int(treasury.size()))continue;
            if(botFiscalRecovery(bot) && owner<int(production.size())) {
                planBotRecoveryImports(bot,capacities[owner]);
                botBalanceRefresh.insert(owner);
                continue;
            }
            const auto flows=taxedTreasury(owner);
            const double reserve=std::max(1e6,flows.expenses()*.5);
            double remaining=std::max(0.,flows.balance()+bot.sustainableExportIncome)*.8+
                std::max(0.,profiles[owner].budget-reserve)/6.;
            double emergency=botRecoveryCredit(owner)/hoi5::Market::weeklyFraction;
            std::vector<std::pair<std::string_view,double>> buys;
            for(const auto& order:orders)
                if(order.country==owner && order.buy)buys.emplace_back(order.resource,order.amount);
            const auto priority=[](std::string_view key){return key=="food"?100:key=="consumer_goods"?95:key=="fertilizer"?90:key=="refined_fuel"?60:key=="field_supplies"?50:10;};
            std::ranges::sort(buys,[&](const auto& a,const auto& b){return priority(a.first)!=priority(b.first)?priority(a.first)>priority(b.first):a.first<b.first;});
            for(const auto& [key,amount]:buys) {
                const double price=std::max(.01,market.unitPrice(owner,key,true));
                const bool essential=hoi5::Market::recoveryResource(key);
                const double allowed=canAcquireResource(owner,key)?
                    std::min(amount,(remaining+(essential?emergency:0.))/price):0.;
                const double cost=allowed*price;
                if(essential)emergency=std::max(0.,emergency-std::max(0.,cost-remaining));
                remaining=std::max(0.,remaining-cost);
                if(allowed+1e-8<amount)market.changeContract(owner,key,true,allowed-amount,capacities[owner]);
            }
            botBalanceRefresh.insert(owner);
        }
    }
    void exportFinanceAudit(const std::filesystem::path& path,int day,bool truncate=false) const {
        std::ofstream output(path,truncate?std::ios::trunc:std::ios::app);
        if(!output)throw std::runtime_error("Cannot write financial audit");
        output<<std::setprecision(15);
        if(truncate){output<<"day,country,land,opening_budget,budget,observed_hours";for(auto name:hoi5::financeNames)output<<','<<name;output<<",monthly_net,monthly_net_without_relief,reconciliation_error,food_delivery,goods_delivery,support,stability,population,tax_population,tax_small_business,tax_large_business,forecast_core_balance,optional_spending_budget,political_capital,at_war,arrears,budget_net_of_arrears,crisis_days,unrest,origin_country\n";}
        for(int owner=0;owner<int(profiles.size());++owner) {
            const hoi5::FinanceAudit empty{false,profiles[owner].budget,profiles[owner].budget};
            const auto& account=owner<int(financeAudit.size())?financeAudit[owner]:empty;
            const double opening=account.initialized?account.opening:profiles[owner].budget;
            const int land=int(std::ranges::count_if(tiles,[&](const auto& tile){return !tile.water && tile.owner==owner;}));
            output<<day<<','<<owner<<','<<land<<','<<opening<<','<<profiles[owner].budget<<','<<account.hours;
            double total=0.;for(double amount:account.totals){output<<','<<amount;total+=amount;}
            const double factor=account.hours>0?720./account.hours:0.;
            const auto& policy=diplomacy.countries[owner];const auto envelope=botFiscalEnvelope(owner);
            output<<','<<total*factor<<','<<(total-account.totals[std::size_t(hoi5::FinanceKind::impossible)]-account.totals[std::size_t(hoi5::FinanceKind::restructuring)])*factor<<','<<profiles[owner].budget-opening-total
                <<','<<policy.food<<','<<policy.goods<<','<<policy.support<<','<<policy.stability<<','<<profiles[owner].population
                <<','<<policy.taxes[0]<<','<<policy.taxes[1]<<','<<policy.taxes[2]<<','<<envelope.coreBalance<<','<<envelope.discretionary<<','<<policy.capital<<','<<botAtWar(owner);
            const auto* bot=fiscalBot(owner);
            const double arrears=bot?bot->emergencyDebt:0.;
            output<<','<<arrears<<','<<profiles[owner].budget-arrears<<','<<policy.crisisDays<<','<<policy.unrest;
            const auto origin=civilWarOrigins.find(owner);
            output<<','<<(origin==civilWarOrigins.end()?owner:origin->second)<<'\n';
        }
    }
