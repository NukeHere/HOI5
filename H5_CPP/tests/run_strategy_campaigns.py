"""Reproducible long-run metrics; step timings are NOT rendered-window FPS."""
import argparse
import csv
import json
import math
import os
from pathlib import Path
import statistics
import subprocess
import time


def percentile(values, fraction):
    ordered = sorted(values)
    return ordered[min(len(ordered) - 1, int((len(ordered) - 1) * fraction))] if ordered else None


def summarize(directory):
    with (directory / "countries.csv").open(encoding="utf-8-sig", newline="") as source:
        rows = list(csv.DictReader(source))
    if not rows:
        raise RuntimeError("Campaign produced no country metrics")
    histories = {}
    for row in rows:
        for key, value in row.items():
            if value is not None and value.lower() in {"nan", "inf", "-inf"}:
                raise RuntimeError(f"Non-finite {key} at day {row['day']}")
        histories.setdefault(int(row["country"]), []).append(row)
    countries = []
    for owner, history in sorted(histories.items()):
        first, last = history[0], history[-1]
        start_population = float(first["population"])
        start_power = float(first["production_power"])
        countries.append({
            "country": owner,
            "born_day": int(float(first["born_day"])),
            "surviving_land": int(last["land"]),
            "population_start": start_population,
            "population_end": float(last["population"]),
            "population_ratio": float(last["population"]) / start_population if start_population else None,
            "industry_ratio": float(last["production_power"]) / start_power if start_power else None,
            "budget_end": float(last["budget"]),
            "food_delivery_min": min(float(row["food_delivery"]) for row in history),
            "goods_delivery_min": min(float(row["goods_delivery"]) for row in history),
            "completed_projects": int(last["completed_projects"]),
            "buildings": {key.removeprefix("built_"): float(value) for key, value in last.items()
                          if key.startswith("built_") and not key.startswith("built_area_")},
            "strategies": {key: int(value) for key, value in last.items()
                           if key.startswith("strategy_") and key.endswith(("_selected", "_succeeded", "_failed", "_cancelled"))},
            "foreign_actions": {key: int(value) for key, value in last.items() if key.startswith("foreign_action_")},
            "strikes": int(last["strategic_strikes"]),
            "nuclear_strikes": int(last["nuclear_strikes"]),
            "max_blocked_streak_days": int(last["max_blocked_streak"]),
        })
    with (directory / "steps.csv").open(newline="") as source:
        steps = list(csv.DictReader(source))
    timing = {}
    for label, low, high in (("start", 0, 365), ("year5", 4 * 365, 5 * 365), ("year10", 9 * 365, 10 * 365)):
        selected = [row for row in steps if low < int(row["hour"]) / 24 <= high]
        durations = [float(row["milliseconds"]) for row in selected]
        if durations:
            timing[label] = {"steps": len(durations), "mean_ms": statistics.mean(durations),
                             "p95_ms": percentile(durations, .95), "p99_ms": percentile(durations, .99),
                             "max_ms": max(durations),
                             "ai_mean_ms": statistics.mean(float(row["ai_ms"]) for row in selected)}
    return {"countries": countries, "simulation_timing": timing,
            "rendered_fps": None, "fps_note": "Requires a real speed-5 window measurement at the saved states."}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--days", type=int, default=3650)
    parser.add_argument("--size", type=int, default=100)
    parser.add_argument("--bots", type=int, default=15)
    parser.add_argument("--seeds", type=int, nargs="+", default=[146591, 918273])
    parser.add_argument("--scenarios", nargs="+", default=["normal", "peace", "scarcity"])
    args = parser.parse_args()
    executable = args.exe.resolve()
    args.output.mkdir(parents=True, exist_ok=True)
    manifest = []
    for seed in args.seeds:
        for scenario in args.scenarios:
            directory = (args.output / f"{scenario}-{seed}").resolve()
            directory.mkdir(parents=True, exist_ok=True)
            command = [str(executable), "--check-economic-development", str(seed), str(args.days), scenario,
                       str(args.size), str(args.bots + 1), "3", str(directory)]
            started = time.monotonic()
            print(f"Starting {scenario}, seed={seed}, bots={args.bots}, days={args.days}", flush=True)
            with (directory / "countries.csv").open("w", encoding="utf-8", newline="") as output, \
                    (directory / "stderr.txt").open("w", encoding="utf-8") as errors:
                result = subprocess.run(command, stdout=output, stderr=errors,
                                        creationflags=subprocess.CREATE_NO_WINDOW if os.name == "nt" else 0)
            entry = {"command": command, "exit_code": result.returncode, "wall_seconds": time.monotonic() - started}
            if result.returncode == 0:
                entry.update(summarize(directory))
            (directory / "summary.json").write_text(json.dumps(entry, ensure_ascii=False, indent=2), encoding="utf-8")
            manifest.append(entry)
            (args.output / "summary.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")
            if result.returncode:
                raise SystemExit(f"Campaign failed; see {directory / 'stderr.txt'}")
            print(f"Finished in {entry['wall_seconds']:.1f}s", flush=True)


if __name__ == "__main__":
    main()
