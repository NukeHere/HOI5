#pragma once
#include <array>
#include <algorithm>
#include <cstdlib>
namespace hoi5 {
enum class FinanceKind {taxes,government,social,infrastructure,army,exports,imports,research,equipment,vehicles,programs,loansPolitics,construction,aiActions,impossible,other,diplomacyFees,unrest,restructuring,count};
inline constexpr std::array<const char*,19> financeNames{"taxes","government","social","infrastructure","army","exports","imports","research","equipment","vehicles","programs","loans_politics","construction","ai_actions","impossible_relief","other","diplomacy_and_aid","unrest_damage","restructured_arrears"};
struct FinanceAudit {
    bool initialized{};double opening{},tracked{};int hours{};
    std::array<double,std::size_t(FinanceKind::count)> totals{};
};
struct BotFiscalEnvelope {
    double coreBalance{},reserve{},discretionary{},research{},equipment{},vehicles{};
};
inline bool legacyBotFinance() {static const bool legacy=std::getenv("HOI5_LEGACY_BOT_FINANCE")!=nullptr;return legacy;}
}
