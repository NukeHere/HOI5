"""Summarize measured mixed-difficulty campaigns; never infer victory from survival."""
import csv
import hashlib
import io
import json
import re
import statistics
import sys
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(sys.argv[1])
SOURCE = Path(__file__).resolve().parents[1]
catalog = (SOURCE / "ai_strategy.hpp").read_text(encoding="utf-8-sig")
NAMES = re.findall(r'"([^"]+)"', re.search(r"strategicNames\{(.*?)\};", catalog, re.S).group(1))
DIFFICULTIES = {0: "Лёгкая", 1: "Средняя", 2: "Hard", 3: "Impossible"}


def rows(path):
    if not path.exists():
        return []
    text = path.read_text(encoding="utf-8-sig")
    if not text.endswith("\n"):
        text = text[:text.rfind("\n") + 1]
    return [r for r in csv.DictReader(io.StringIO(text)) if None not in r and all(v is not None for v in r.values())]


def num(row, key):
    return float(row.get(key) or 0)


def snapshot(series, day):
    candidates = [r for r in series if num(r, "day") <= day]
    return candidates[-1] if candidates else {}


def analyze(directory):
    countries = rows(directory / "countries.csv")
    if not countries:
        return None
    grouped = defaultdict(list)
    country_names = {int(r["country"]): r["name"] for r in rows(directory / "countries-names.csv")}
    for row in countries:
        grouped[int(row["country"])].append(row)
    interventions = rows(directory / "interventions.csv")
    shock = int(num(interventions[0], "day")) if interventions else 1095
    enemy_ids = sorted({int(r["country"]) for r in interventions if r["kind"] in ("forced_war", "already_at_war")})
    events = rows(directory / "events.csv")
    pair_rows = rows(directory / "pair-losses.csv")
    pair_series = defaultdict(list)
    for row in pair_rows:
        pair_series[int(row["owner"]), int(row["enemy"])].append(row)
    if not enemy_ids:
        enemy_ids = sorted({int(r["enemy"]) for r in pair_rows if int(r["owner"]) == 1 and int(r["war"]) and num(r, "day") >= shock})
    battle_rows = rows(directory / "battles.csv")
    strike_rows = rows(directory / "strikes.csv")
    latest_strikes = {int(r["id"]): r for r in strike_rows}
    candidate_rows = rows(directory / "decisions.csv")
    top = {}
    for row in candidate_rows:
        key = (int(row["hour"]), int(row["owner"]))
        if key not in top or num(row, "utility") > num(top[key], "utility"):
            top[key] = row
    unit_rows = rows(directory / "units.csv")
    opportunity_rows = rows(directory / "strike-opportunities.csv")
    focus = {}
    end_day = max(num(r, "day") for r in countries)
    for owner in range(1, 8):
        series = grouped[owner]
        # A defeated country can retain administrative state (including water hexes).
        # Do not present its subsequent bookkeeping as decisions of a living state.
        alive_at = lambda hour: num(snapshot(series, hour / 24), "land") > 0
        selected = [r for r in events if int(r["owner"]) == owner and 0 <= int(r["kind"]) < 36 and int(r["reason"]) == 1 and alive_at(num(r, "hour"))]
        ends = [r for r in battle_rows if r["event"] in ("end", "withdraw") and owner in (int(r["attacker"]), int(r["defender"]))]
        attacks = [r for r in ends if int(r["attacker"]) == owner]
        defenses = [r for r in ends if int(r["defender"]) == owner]
        owner_strikes = [r for r in latest_strikes.values() if int(r["owner"]) == owner]
        samples = [r for r in unit_rows if int(r["owner"]) == owner and shock <= num(r, "day") <= shock + 180]
        offensive = [r for r in samples if num(r, "attacking") > 0]
        owner_candidates = [r for (_, who), r in sorted(top.items()) if who == owner and alive_at(num(r, "hour"))]
        intelligence_errors = [abs(num(r, "target_estimated_power") / num(r, "target_actual_power") - 1)
                               for r in owner_candidates if num(r, "target_actual_power") > 0 and num(r, "target_report_age") >= 0]
        selected_counts = Counter(NAMES[int(r["kind"])] for r in selected)
        first_reaction = next((r for r in selected if num(r, "hour") >= shock * 24), None)
        focus[owner] = {
            "name": country_names.get(owner, f"Страна {owner}"),
            "difficulty": int(series[0]["difficulty"]),
            "snapshots": {str(day): snapshot(series, day) for day in (shock, shock + 30, shock + 90, shock + 360, int(end_day))},
            "selected_strategies": dict(selected_counts.most_common()),
            "first_post_shock_strategy": first_reaction,
            "completed_attacks": len(attacks), "territory_taken": sum(int(r["winner"]) == owner for r in attacks),
            "completed_defenses": len(defenses), "territory_held": sum(int(r["winner"]) == owner for r in defenses),
            "strikes": {"operations": len(owner_strikes), "launched": sum(num(r, "launched") for r in owner_strikes),
                        "arrived": sum(num(r, "arrived") for r in owner_strikes),
                        "building_damage": sum(num(r, "building_damage") for r in owner_strikes),
                        "troop_losses_inflicted": sum(num(r, "troop_losses") for r in owner_strikes),
                        "civilian_losses": sum(num(r, "civilian_losses") for r in owner_strikes)},
            "tactical_samples": len(samples), "offensive_samples": len(offensive),
            "offensive_low_supply_fraction": sum(num(r, "supply") < .35 for r in offensive) / len(offensive) if offensive else None,
            "offensive_low_ammo_fraction": sum(min(num(r, k) for k in ("ammo_infantry", "ammo_heavy", "ammo_top")) < .2 for r in offensive) / len(offensive) if offensive and "ammo_infantry" in offensive[0] else None,
            "mean_relative_intelligence_error": statistics.mean(intelligence_errors) if intelligence_errors else None,
            "top_candidates_after_shock": [r for r in owner_candidates if shock * 24 <= num(r, "hour") <= (shock + 90) * 24][:20],
            "legal_ground_opportunity_samples": sum(int(r["owner"]) == owner and num(r, "legal_ground_targets") > 0 for r in opportunity_rows),
            "first_zero_land_day": next((num(r, "day") for r in series if num(r, "day") >= shock and num(r, "land") == 0), None),
            "minimum_budget_while_alive": min((num(r, "budget") for r in series if num(r, "land") > 0), default=0),
        }
    exchanges = []
    for day in (shock + 30, shock + 90, shock + 360, int(end_day)):
        own = enemy = 0
        for opponent in enemy_ids:
            ours, theirs = pair_series[1, opponent], pair_series[opponent, 1]
            own += num(snapshot(ours, day), "people_lost") - num(snapshot(ours, shock), "people_lost")
            enemy += num(snapshot(theirs, day), "people_lost") - num(snapshot(theirs, shock), "people_lost")
        exchanges.append({"day": day, "own_people_lost": own, "enemy_people_lost": enemy,
                          "enemy_to_own_loss_ratio": enemy / own if own > 0 else None})
    before = directory / "before-shock.h5save"
    return {"scenario": directory.name, "last_day": end_day, "shock_day": shock,
            "country_names": country_names,
            "before_shock_sha256": hashlib.sha256(before.read_bytes()).hexdigest() if before.exists() else None,
            "manifest": rows(directory / "manifest.csv"), "interventions": interventions, "focus": focus,
            "focal_opponents": enemy_ids, "focal_casualty_exchange": exchanges,
            "notes": ["A held hex is not proof of enemy destruction.",
                      "Tactical fractions describe logged observations, not every issued order.",
                      "Difficulty comparisons across different countries are not matched geography/army experiments.",
                      "No strike is judged only alongside available platforms, ammunition, range and chosen strategy."]}


summaries = [value for d in sorted(ROOT.iterdir()) if d.is_dir() and (value := analyze(d))]
(ROOT / "analysis.json").write_text(json.dumps(summaries, ensure_ascii=False, indent=2), encoding="utf-8")
lines = ["# Смешанные кампании ИИ", "", "3 Impossible, 4 Hard, 3 средних и 3 лёгких; игрок не управляется ИИ.",
         "География стресс-теста фиксирована: шесть средних/лёгких окружают центральный Impossible.", "",
         "Выживание, удержание территории и уничтожение противника рассматриваются отдельно.", ""]
for case in summaries:
    lines += [f"## {case['scenario']}", "", f"Достигнут день {case['last_day']:g}; контрольная точка/вмешательство: день {case['shock_day']}.", "",
              "### Расшифровка стран", "", "| № | Страна | Сложность |", "|---|---|---|"]
    for owner, value in case["focus"].items():
        lines += [f"| {owner} | {value['name']} | {DIFFICULTIES[value['difficulty']]} |"]
    lines += ["",
              "| Страна | Сложность | Земля до / после | Снабжение до / после | Взято / атак | Удержано / оборон | Удары |", "|---|---:|---:|---:|---:|---:|---:|"]
    for owner, value in case["focus"].items():
        before, after = value["snapshots"][str(case["shock_day"])], value["snapshots"][str(int(case["last_day"]))]
        lines += [f"| {owner} | {value['difficulty']} | {num(before,'land'):g} / {num(after,'land'):g} | {num(before,'mean_supply'):.0%} / {num(after,'mean_supply'):.0%} | {value['territory_taken']} / {value['completed_attacks']} | {value['territory_held']} / {value['completed_defenses']} | {value['strikes']['operations']} |"]
    lines += ["", "### Центральный Impossible", ""]
    focal = case["focus"][1]
    lines += ["Выбранные стратегии: " + "; ".join(f"{name}: {count}" for name, count in focal["selected_strategies"].items()) + ".", ""]
    if focal["first_post_shock_strategy"]:
        event = focal["first_post_shock_strategy"]
        marker = "контрольной точки третьего года" if case["scenario"] == "control" else "вмешательства"
        lines += [f"Первая зафиксированная смена основной стратегии после {marker}: {NAMES[int(event['kind'])]}, час {event['hour']}.", ""]
    for exchange in case["focal_casualty_exchange"]:
        lines += [f"День {exchange['day']}: потери людей центрального Impossible — {exchange['own_people_lost']:g}, его тестовых противников — {exchange['enemy_people_lost']:g}."]
    supply = focal['offensive_low_supply_fraction']
    ammunition = focal['offensive_low_ammo_fraction']
    lines += ["", f"Доля наблюдений наступления с низким снабжением: {supply if supply is not None else 'нет наблюдавшихся наступлений'}; с низким обеспечением боеприпасами: {ammunition if ammunition is not None else 'нет наблюдавшихся наступлений'}.", ""]
    lines += ["### Экономика, исследования и производство к концу прогона", "",
              "| Страна | Население до → после, млн | Казна, млн | Товары | Мощности / свободно | Военные технологии | Чертежи | Завершено строек | Экстренные вливания ИИ, млн |",
              "|---|---:|---:|---:|---:|---:|---:|---:|---:|"]
    for owner, value in case["focus"].items():
        before, after = value["snapshots"][str(case["shock_day"])], value["snapshots"][str(int(case["last_day"]))]
        if num(after, "land") == 0:
            lines += [f"| {owner} | Территория потеряна | — | — | — | — | — | — | — |"]
            continue
        lines += [f"| {owner} | {num(before,'population')/1e6:.2f} → {num(after,'population')/1e6:.2f} | {num(after,'budget')/1e6:.2f} | {num(after,'goods'):.0%} | {num(after,'production_power'):.1f} / {num(after,'idle_power'):.1f} | {num(after,'military_technologies'):g} | {num(after,'models'):g} | {num(after,'completed_projects'):g} | {num(after,'emergency_money')/1e6:.2f} |"]
    lines += ["", "### Разбор решений Impossible и Hard", ""]
    for owner, value in case["focus"].items():
        lines += [f"#### {owner}. {value['name']} — {DIFFICULTIES[value['difficulty']]}", "",
                  "Выбранные стратегии: " + "; ".join(f"{name} ({count})" for name, count in value["selected_strategies"].items()) + ".", ""]
        if value["first_zero_land_day"] is not None:
            lines += [f"Первое наблюдение без территории: день {value['first_zero_land_day']:g}.", ""]
        lines += ["| День | Лучшая оценка кандидата | Полезность | База | Расходы | Военный риск | Цена отношений | Сила своя / цели: фактическая | Сила своя / цели: оценка ИИ | Возраст разведданных цели, ч |",
                  "|---|---|---:|---:|---:|---:|---:|---:|---:|---:|"]
        for r in value["top_candidates_after_shock"][:5]:
            target = case['country_names'].get(int(r['target']), '—' if int(r['target']) < 0 else r['target'])
            lines += [f"| {num(r,'hour')/24:.2f} | {NAMES[int(r['kind'])]} → {target} | {num(r,'utility'):.1f} | {num(r,'base_score'):.1f} | {num(r,'fiscal_penalty'):.1f} | {num(r,'military_risk'):.1f} | {num(r,'loyalty_cost'):.1f} | {num(r,'own_actual_power'):.1f} / {num(r,'target_actual_power'):.1f} | {num(r,'own_estimated_power'):.1f} / {num(r,'target_estimated_power'):.1f} | {r['target_report_age']} |"]
        lines += ["", "Оценка кандидата объясняет пересмотр, но не означает автоматическую смену действующего плана: действуют условия завершения и порог переключения. Все альтернативы сохранены в decisions.csv.", ""]
lines += ["## Как читать показатели", "",
          "День 1095 — три года, день 3650 — десять лет. Время в decisions/events задано в игровых часах; разделить на 24 — получить день.", "",
          "Числа сложности в сырых CSV: 0 — лёгкая, 1 — средняя, 2 — Hard, 3 — Impossible. Игрок №0 не управляется ИИ.", "",
          "Сила — внутренний индекс боевой мощи для сравнения решений ИИ. Это не число людей или дивизий. Фактическая сила используется для аудита; бот выбирает по собственной оценке и возрасту разведданных.", "",
          "Оценка кандидата: базовая полезность минус расходы, военный риск и цена отношений. Лучшая оценка не равна выполненному действию: активный план защищён сроками и порогом переключения. Факт выбора хранится в events.csv, факт боя — в battles.csv, итог потерь — в pair-losses.csv.", "",
          "Снабжение — средний локальный показатель дивизий, отдельно от запасов страны и выпуска боеприпасов. Наблюдение с низким снабжением не означает само по себе, что был отдан ошибочный приказ наступать.", "",
          "Товары/еда — обеспечение населения на момент снимка. План выпуска, фактический выпуск и потребность разнесены в adaptation.csv. Свободная мощность — неназначенная мощность; назначенная линия тоже может не дать выпуск из-за входных ограничений.", "",
          "production_power/idle_power относятся к обычным производственным линиям. Выделение мощности чертежам техники показано отдельно в adaptation.csv. Чертежи — количество моделей, а не количество изготовленных танков. model_output — месячный эквивалент темпа последнего шестичасового шага, не суммарный выпуск за партию.", "",
          "Изменение населения страны включает переходы территории и гражданские войны, поэтому это не чистый демографический прирост. Отрицательная казна — денежный дефицит; это не полный остаток всех дипломатических кредитов.", "",
          "Статьи finance.csv — накопленные денежные потоки с начала аудита. monthly_net — их средний эквивалент за 30 дней, forecast_core_balance — оценка текущего регулярного баланса. reconciliation_error показывает разницу между изменением казны и суммой учтённых потоков. Экстренные вливания ИИ отделены от собственных доходов; техническая категория impossible_relief включает также ограниченную помощь Hard.", "",
          "Количество стран может вырасти после гражданских войн. Записи дивизий в FPS-журнале включают сохранённые записи, а не только живые подразделения. Удержание гекса, выживание страны и уничтожение врага — разные результаты."]
(ROOT / "analysis.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
print(json.dumps([{k: c[k] for k in ("scenario", "last_day", "shock_day", "before_shock_sha256")} for c in summaries], ensure_ascii=False, indent=2))
