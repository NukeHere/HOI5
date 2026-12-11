// Included inside World. Inspection never initializes brains or changes history.
    std::vector<hoi5::StrategyDebugLine> strategicDebugLines() const {
        std::vector<hoi5::StrategyDebugLine> rows;
        const auto add=[&](std::string text,int state=0){rows.push_back({std::move(text),state});};
        const auto check=[&](std::string text,bool met){add(std::string(met?"[+] ":"[ ] ")+text,met?1:-1);};
        const auto name=[&](int id){return id>=0 && id<int(countryNames.size())?std::string(countryNames[id]):std::string("нет");};
        const auto number=[](double value){std::ostringstream out;out<<std::fixed<<std::setprecision(2)<<value;return out.str();};
        static constexpr std::array phases{"предложена","подготовка","готовность","выполнение","успех","провал","прервана"};
        static constexpr std::array reasons{"нет","выбрана","условия потеряны","не по средствам","срок истёк","цель достигнута","кризис","партнёр вышел"};
        const int viewer=controlledCountry;
        if(viewer>0 && viewer<int(profiles.size()) && viewer>=int(strategyCampaign.brains.size())) {
            add("ВЫБРАННЫЙ БОТ: "+name(viewer)+" — стратегический пересмотр ещё не выполнялся",2);
            add("Действующих стратегий пока нет. Просмотр не запускает ИИ и не меняет паузу.");
        }
        const auto planRows=[&](const hoi5::StrategicPlan& plan,std::string_view role,bool details) {
            if(!plan.id){add(std::string(role)+": не назначена");return;}
            const auto index=std::size_t(plan.kind);
            if(index>=hoi5::strategicNames.size())return;
            add(std::string(role)+": "+std::string(hoi5::strategicNames[index])+" #"+std::to_string(plan.id)+" · "+phases[std::size_t(plan.phase)],2);
            add("Цель: "+name(plan.target)+"; партнёр: "+name(plan.partner)+"; гекс: "+std::to_string(plan.region));
            add("Создан: "+std::to_string(plan.created)+" ч; первый пересмотр: "+std::to_string(plan.reviewAt)+"; предел: "+std::to_string(plan.deadline)+"; сейчас: "+std::to_string(botHours));
            add("Оценка: "+number(plan.score)+"; прогресс: "+number(plan.progress)+"; резерв денег: "+number(plan.moneyReserved)+"; причина состояния: "+reasons[std::size_t(plan.reason)]);
            if(!details)return;
            const auto& rule=hoi5::strategicRules[index];
            const bool main=viewer>=0 && viewer<int(strategyCampaign.brains.size()) && strategyCampaign.brains[viewer].plan.id==plan.id;
            if(main)add("Условия выбора: "+std::string(rule.launch));
            else add("Условия выбора: вспомогательный этап основной стратегии; снабжение и касса — при войне/подготовке, страхование поставок и запасной партнёр — в мирном плане при наличии соответствующей зависимости или партнёра.");
            add("Действия: "+std::string(rule.actions));
            if(main)add("Условия успеха: "+std::string(rule.success));
            else if(plan.kind==hoi5::StrategicKind::logistics)add("Условия успеха: есть действующие войска; их среднее снабжение не ниже 75%.");
            else if(plan.kind==hoi5::StrategicKind::warChest)add("Условия успеха: казна не ниже max(5 млн, три месяца армейских расходов и регулярного импорта).");
            else if(plan.kind==hoi5::StrategicKind::supplyInsurance)add("Условия успеха: доля поставщика ниже 20%, обеспечение едой и товарами от 90%.");
            else add("Условия успеха: заключён союз с запасным партнёром.");
            add("Риски плана: "+std::string(rule.abort));
            if(main)add("Условия прерывания: исчезновение страны-цели; предел времени; казна ниже нуля или поддержка ниже 40% (кроме восстановления, смены доктрины, последнего резерва и эскалации); через 30 дней — смена на цель с преимуществом оценки больше max(5, 15%).");
            else add("Условия прерывания: окончание, провал или отмена основной стратегии. Незавершённый вспомогательный этап отменяется вместе с ней.");
            if(plan.kind==hoi5::StrategicKind::embargo)add("Дополнительно: прекращение эмбарго из-за отрицательной казны либо потери половины начальной казны при отрицательном текущем балансе.");
            check("Стратегия действует",plan.active());
            check("Срок не истёк",botHours<=plan.deadline);
            if(plan.target>=0) {
                check("Цель существует",plan.target<int(profiles.size()) && std::ranges::any_of(tiles,[&](const auto& tile){return !tile.water && tile.owner==plan.target;}));
                check("С целью идёт война",diplomacy.hostile(viewer,plan.target));
                check("С целью заключён союз",diplomacy.allied(viewer,plan.target));
            }
            if(plan.region>=0 && plan.region<int(tiles.size()))check("Целевой гекс захвачен",tiles[plan.region].owner==viewer);
            add("Начальные показатели: территория "+number(plan.initialLand)+"; сила "+number(plan.initialPower)+"; казна "+number(plan.initialBudget)+"; сила цели "+number(plan.initialTargetPower)+"; казна цели "+number(plan.initialTargetBudget));
        };
        if(viewer>0 && viewer<int(strategyCampaign.brains.size())) {
            const auto& brain=strategyCampaign.brains[viewer];
            add("ВЫБРАННЫЙ БОТ: "+name(viewer)+" — все действующие стратегии",2);
            add("Следующий пересмотр ИИ: "+std::to_string(brain.nextReview)+" ч; казна: "+number(profiles[viewer].budget)+"; поддержка: "+number(diplomacy.countries[viewer].support*100.)+"%");
            for(const auto& reason:botWarReasonLines(viewer))add(reason);
            if(brain.plan.active())planRows(brain.plan,"Основная",true);
            for(const auto& plan:brain.supportingPlans)if(plan.active())planRows(plan,"Вспомогательная",true);
            if(!brain.plan.active())planRows(brain.plan,"Последняя основная",true);
            static constexpr std::array traits{"выживание","экспансия","агрессия","риск","кооперация","верность","реваншизм","терпение","самостоятельность"};
            for(std::size_t i=0;i<traits.size();++i)add(std::string(traits[i])+": "+number(brain.personality.values[i]));
            add("Дружба с игроком: "+number(brain.personality.playerAffinity)+"; соперничество с игроком: "+number(brain.personality.playerRivalry));
        }
        add("ОТНОШЕНИЯ И СТРАТЕГИИ К СТРАНЕ: "+name(viewer),2);
        for(int owner=0;owner<int(strategyCampaign.brains.size());++owner) {
            if(owner==viewer)continue;
            for(const auto& reason:botWarReasonLines(owner))add(name(owner)+": "+reason);
            const auto& brain=strategyCampaign.brains[owner];
            add(name(owner)+" → "+name(viewer)+(diplomacy.hostile(owner,viewer)?" · ВОЙНА":diplomacy.allied(owner,viewer)?" · СОЮЗ":" · мир"),2);
            const auto& relation=diplomacy.relation(owner,viewer);
            const auto opinion=relation.opinion.find(owner);
            add("Дипломатическое отношение: "+number(opinion==relation.opinion.end()?0.:opinion->second)+"; напряжённость: "+number(relation.crisis)+"; торговый договор: "+std::to_string(relation.treaties.contains(hoi5::ForeignAction::trade))+"; эмбарго бота: "+std::to_string(relation.embargoes.contains(owner)));
            if(const auto it=brain.memories.find(viewer);it!=brain.memories.end()) {
                const auto& m=it->second;
                add("Доверие "+number(m.trust)+"; благодарность "+number(m.gratitude)+"; обида "+number(m.grievance)+"; страх "+number(m.fear)+"; соперничество "+number(m.rivalry)+"; привязанность "+number(m.attachment)+"; зависимость "+number(m.dependency));
                add("Помощь от нас / нам: "+number(m.aidReceived)+" / "+number(m.aidGiven)+"; победы над наблюдаемой страной: "+std::to_string(m.wins));
            }else add("Память взаимодействий пока пуста");
            planRows(brain.plan,"Основная",false);
            for(const auto& plan:brain.supportingPlans)if(plan.active())planRows(plan,"Вспомогательная",false);
            for(const auto& agreement:strategyCampaign.agreements)if(!agreement.ended && (agreement.proposer==owner || agreement.partner==owner))
                add("Кооперация #"+std::to_string(agreement.id)+": "+name(agreement.proposer)+" + "+name(agreement.partner)+" против "+name(agreement.target)+"; принята "+std::to_string(agreement.accepted)+"; готовы "+std::to_string(agreement.proposerReady)+"/"+std::to_string(agreement.partnerReady)+"; расходы "+number(agreement.spent)+" / "+number(agreement.budgetLimit)+"; срок "+std::to_string(agreement.expires));
        }
        for(int owner=int(strategyCampaign.brains.size());owner<int(profiles.size());++owner)if(owner!=viewer) {
            const auto& relation=diplomacy.relation(owner,viewer);
            const auto opinion=relation.opinion.find(owner);
            add(name(owner)+" → "+name(viewer)+(diplomacy.hostile(owner,viewer)?" · ВОЙНА":diplomacy.allied(owner,viewer)?" · СОЮЗ":" · мир"),2);
            add("Дипломатическое отношение: "+number(opinion==relation.opinion.end()?0.:opinion->second)+"; напряжённость: "+number(relation.crisis));
            add("Стратегический пересмотр ещё не выполнялся; действующих стратегий нет.");
        }
        add("ДОСТИЖЕНИЯ ТЕКУЩЕЙ ПАРТИИ — полный список, включая скрытые",2);
        check("Начисление разрешено (переключение страны F4 отключает начисление)",strategyCampaign.achievementsEnabled);
        for(int index=0;index<int(hoi5::strategicAchievements.size());++index) {
            const auto& definition=hoi5::strategicAchievements[index];
            const auto awarded=strategyCampaign.achievements.find(index);
            add(std::to_string(index+1)+". "+std::string(definition.name),2);
            add("Полные условия: "+std::string(definition.condition));
            if(index==9 || index==11 || index==12 || index==13)
                add("Пока недоступно в обычной партии: игровое действие отложено пользователем. Показано для отладки условий.",-1);
            check("Историческое выполнение подтверждено"+(awarded==strategyCampaign.achievements.end()?std::string():" на часу "+std::to_string(awarded->second)),awarded!=strategyCampaign.achievements.end());
            if(viewer<0 || viewer>=int(strategyCampaign.brains.size()))continue;
            const auto& brain=strategyCampaign.brains[viewer];
            // Country-specific facts are kept together; evidence from different partners is never combined.
            if(index==0 || index==1 || index==5 || index==6 || index==14 || index==16 || index==21 || index==22 || index==23 || index==24 || index==25) {
                for(const auto& [other,m]:brain.memories) {
                    add("Участник: "+name(other));
                    if(index<=1){check("Помощь свыше 1 млн",m.aidGiven>1e6);check("Восстановление после кризисной помощи подтверждено",m.recoveredAfterAid);check("Зафиксировано предательство",m.betrayed);check("Есть победа над участником",m.wins>0);}
                    if(index==5){check("Союз длится десять лет",m.alliedSince>=0 && botHours-m.alliedSince>=87600);check("Помощь в обе стороны свыше 1 млн",m.aidGiven>1e6 && m.aidReceived>1e6);}
                    if(index==6){check("Ранее оказана существенная помощь",m.aidGiven>1e6);check("Помощь у столицы зафиксирована",m.capitalRescueHour>=0);check("С момента спасения прошёл месяц",m.capitalRescueHour>=0 && botHours-m.capitalRescueHour>=720);}
                    if(index==14){check("Зафиксирована поддержка буфера",m.bufferDefenseStart>=0);add("Угроза: "+name(m.bufferThreat)+"; начало защиты "+std::to_string(m.bufferDefenseStart)+"; исходная территория "+std::to_string(m.bufferInitialLand));}
                    if(index==16){check("Пиковая зависимость выше 60%",m.peakDependency>.6);check("Текущая зависимость ниже 20%",m.dependency<.2);check("Год устойчивости под эмбарго",m.embargoSince>=0 && botHours-m.embargoSince>=8760);}
                    if(index==21){check("Война оборонительная",!m.aggressor && m.warSince>=0);check("Война длится год",m.warSince>=0 && botHours-m.warSince>=8760);check("Своих наступлений не было",m.warSince>=0 && brain.lastOffensiveHour<m.warSince);}
                    if(index==22){check("Есть утраченный район",m.lostRegion>=0);check("Возвращён после двух лет",m.lostSince>=0 && m.recoveredSince-m.lostSince>=17520);check("Удержан год",m.recoveredSince>=0 && botHours-m.recoveredSince>=8760);}
                    if(index==23){check("Две победы",m.wins>=2);check("Противник реваншист",other>=0 && other<int(strategyCampaign.brains.size()) && strategyCampaign.brains[other].personality[hoi5::StrategicTrait::grievance]>.5);}
                    if((index==24 || index==25) && other>=0 && other<int(strategyCampaign.brains.size())){const auto& opponent=strategyCampaign.brains[other];check("Сложность Impossible",botDifficulty(other)==3);check("Чрезвычайная помощь в этой войне",opponent.emergencyUses>m.emergencyAtWarStart);int types=0;for(int k=0;k<3;++k)types+=opponent.emergencyKindCounts[k]>m.emergencyCountsAtWarStart[k];if(index==25)check("Два разных вида помощи в этой войне",types>=2);check("Победа зафиксирована",m.wins>0);}
                }
            }else if(index==2 || index==3){check("Первое ядерное применение зафиксировано",strategyCampaign.firstNuclearHour>=0);add("Первая применившая страна: "+name(strategyCampaign.firstNuclearOwner));check("Пять мирных лет перед агрессией",brain.peacefulBeforeAggression);check("Высокая дружба перед агрессией",brain.friendlyBeforeAggression);}
            else if(index==4)add("Учтённых поставок моделей: "+std::to_string(strategyCampaign.playerEquipmentDeliveries.size()));
            else if(index==7){int helpers=0;for(const auto& [other,m]:brain.memories)helpers+=m.aidGiven>1e6 && m.warSince>=0 && m.militaryHelpHour>=m.warSince;check("Три прежних получателя помощи помогают",helpers>=3);add("Подходящих участников: "+std::to_string(helpers));}
            else if(index==8 || index==9 || index==10 || index==12 || index==13 || index==27){for(const auto& story:strategyCampaign.cooperationStories){add("Операция #"+std::to_string(story.id)+": "+name(story.proposer)+" + "+name(story.partner)+" → "+name(story.target));check("Принята",story.accepted);check("Оба участника вступили в войну",story.bothAtWar);check("Обязательство нарушено",story.partnerBroke);check("Отказ до начала войны",story.declinedHour>=0 && story.warStarted>=story.declinedHour);check("Инициатор потерпел неудачу",story.proposerFailed);check("Мир длится пять лет",story.peaceSince>=0 && botHours-story.peaceSince>=43800);}add("Раскрыто соглашений: "+std::to_string(strategyCampaign.knownAgreements.size()));}
            else if(index==11){for(const auto& [tile,objective]:strategyCampaign.playerObjectives){add("Цель: гекс "+std::to_string(tile)+"; страна "+name(objective.country)+"; выбрана на часу "+std::to_string(objective.created));check("Цель захвачена",objective.completed>=0);}}
            else if(index==15){add("Предложений сильных стран: "+std::to_string(strategyCampaign.strongOffers.size())+" / 3");check("Получено три предложения",strategyCampaign.strongOffers.size()>=3);}
            else if(index==17){add("Инициатор: "+name(strategyCampaign.sanctionInitiator)+"; пик участников давления: "+std::to_string(strategyCampaign.sanctionPeak));check("Согласованное давление зафиксировано",strategyCampaign.sanctionPeak>=2);}
            else if(index==18){for(const auto& [other,m]:brain.memories)if(m.tradeBlockedSince>=0)add(name(other)+": блокада с "+std::to_string(m.tradeBlockedSince)+" ч; восстановление с "+std::to_string(m.tradeRestoredHour)+" ч");}
            else if(index==19)add("База счётчика кораблей без побережья: "+number(brain.landlockedShipsBase));
            else if(index==20)add("Обнаруженных резервов в истории: "+std::to_string(strategyCampaign.discoveredReserves.size()));
            else if(index==26){for(const auto& [opponent,kinds]:strategyCampaign.disruptedKinds){add(name(opponent)+": сорвано разных стратегий "+std::to_string(kinds.size())+" / 3");check("Три разных стратегии одного противника",kinds.size()>=3);}}
        }
        return rows;
    }
