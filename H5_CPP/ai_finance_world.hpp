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
    double botRecurringTrade(const hoi5::BotSupplyState& bot) const {
        double imports=bot.recurringImportCost;
        double exports=bot.sustainableExportIncome;
        const auto [rates,hours]=botLedger.observedRates(bot.owner,botHours);
        if(hours>=120.) {
            double observed=0.,sold=0.;
            for(const auto& [flow,amount]:rates) {
                if(std::get<0>(flow)==hoi5::FlowKind::import)observed+=std::max(0.,amount)*market.unitPrice(bot.owner,std::get<1>(flow),true);
                if(std::get<0>(flow)==hoi5::FlowKind::export_)sold+=std::max(0.,amount)*market.unitPrice(bot.owner,std::get<1>(flow),false);
            }
            imports=std::max(imports,observed);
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
        const double scale=demand>0?std::min(1.,std::max(0.,result.discretionary-result.research)/demand):0.;
        result.equipment*=scale;result.vehicles*=scale;
        return result;
    }
    double botExpectedUnrestCost(int owner) const {
        const auto& policy=diplomacy.countries[owner];
        return policy.unrest>=.70 || policy.protestPending==3?1e6:0.;
    }
    double botCoreBalance(const hoi5::BotSupplyState& bot) const {
        const auto flows=taxedTreasury(bot.owner);
        return flows.balance()-flows.loanRepayments+botRecurringTrade(bot)-botExpectedUnrestCost(bot.owner);
    }
    double botInvestmentCredit(int owner) const {return hoi5::legacyBotFinance()?botRecoveryCredit(owner):0.;}
    std::vector<double> constructionRecoveryCredit() const {
        return hoi5::legacyBotFinance()?marketRecoveryCredit():std::vector<double>(profiles.size());
    }
    void capBotImportContracts() {
        if(hoi5::legacyBotFinance())return;
        const auto orders=market.normalizedContracts();
        const auto capacities=hoi5::Market::monthlyCapacity(tiles,profiles);
        for(const auto& bot:supplyBots) {
            const int owner=bot.owner;if(owner<0 || owner>=int(treasury.size()))continue;
            const auto flows=taxedTreasury(owner);
            const double reserve=std::max(1e6,flows.expenses()*.5);
            double remaining=std::max(0.,flows.balance()+bot.sustainableExportIncome)*.8+
                std::max(0.,profiles[owner].budget-reserve)/6.;
            std::vector<std::pair<std::string_view,double>> buys;
            for(const auto& order:orders)if(order.country==owner && order.buy)buys.emplace_back(order.resource,order.amount);
            const auto priority=[](std::string_view key){return key=="food"?100:key=="fertilizer"?90:key=="consumer_goods"?80:key=="refined_fuel"?60:key=="field_supplies"?50:10;};
            std::ranges::sort(buys,[&](const auto& a,const auto& b){return priority(a.first)!=priority(b.first)?priority(a.first)>priority(b.first):a.first<b.first;});
            for(const auto& [key,amount]:buys) {
                const double price=std::max(.01,market.unitPrice(owner,key,true));
                const double allowed=std::min(amount,remaining/price);
                remaining=std::max(0.,remaining-allowed*price);
                if(allowed+1e-8<amount)market.changeContract(owner,key,true,allowed-amount,capacities[owner]);
            }
            botBalanceRefresh.insert(owner);
        }
    }
    void exportFinanceAudit(const std::filesystem::path& path,int day,bool truncate=false) const {
        std::ofstream output(path,truncate?std::ios::trunc:std::ios::app);
        if(!output)throw std::runtime_error("Cannot write financial audit");
        output<<std::setprecision(15);
        if(truncate){output<<"day,country,land,opening_budget,budget,observed_hours";for(auto name:hoi5::financeNames)output<<','<<name;output<<",monthly_net,monthly_net_without_relief,reconciliation_error,food_delivery,goods_delivery,support,stability,population,tax_population,tax_small_business,tax_large_business,forecast_core_balance,optional_spending_budget,political_capital,at_war\n";}
        for(int owner=0;owner<int(profiles.size());++owner) {
            const hoi5::FinanceAudit empty{false,profiles[owner].budget,profiles[owner].budget};
            const auto& account=owner<int(financeAudit.size())?financeAudit[owner]:empty;
            const double opening=account.initialized?account.opening:profiles[owner].budget;
            const int land=int(std::ranges::count_if(tiles,[&](const auto& tile){return !tile.water && tile.owner==owner;}));
            output<<day<<','<<owner<<','<<land<<','<<opening<<','<<profiles[owner].budget<<','<<account.hours;
            double total=0.;for(double amount:account.totals){output<<','<<amount;total+=amount;}
            const double factor=account.hours>0?720./account.hours:0.;
            const auto& policy=diplomacy.countries[owner];const auto envelope=botFiscalEnvelope(owner);
            output<<','<<total*factor<<','<<(total-account.totals[std::size_t(hoi5::FinanceKind::impossible)])*factor<<','<<profiles[owner].budget-opening-total
                <<','<<policy.food<<','<<policy.goods<<','<<policy.support<<','<<policy.stability<<','<<profiles[owner].population
                <<','<<policy.taxes[0]<<','<<policy.taxes[1]<<','<<policy.taxes[2]<<','<<envelope.coreBalance<<','<<envelope.discretionary<<','<<policy.capital<<','<<botAtWar(owner)<<'\n';
        }
    }
