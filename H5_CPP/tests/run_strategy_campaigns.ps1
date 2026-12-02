param(
    [string]$Executable = './build/cpp/HOI5-strategy.exe',
    [string]$OutputDirectory = './build/strategy-campaigns',
    [int]$Days = 3650,
    [int]$MapSize = 100,
    [int]$Bots = 15,
    [ValidateRange(0,3)][int]$Difficulty = 3,
    [int[]]$Seeds = @(146591,918273),
    [string[]]$Scenarios = @('normal','peace','scarcity'),
    [switch]$SummarizeOnly
)
$ErrorActionPreference='Stop'
$strategyExe=(Resolve-Path -LiteralPath $Executable).Path
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$strategyRoot=(Resolve-Path -LiteralPath $OutputDirectory).Path
$strategyManifest=@()
foreach($strategySeed in $Seeds) {
    foreach($strategyScenario in $Scenarios) {
        $strategyDirectory=Join-Path $strategyRoot "$strategyScenario-$strategySeed"
        New-Item -ItemType Directory -Force -Path $strategyDirectory | Out-Null
        $strategyCsv=Join-Path $strategyDirectory 'countries.csv'
        $strategyStart=Get-Date
        $strategyCode=0
        if(!$SummarizeOnly) {
            Write-Output "Starting $strategyScenario seed=$strategySeed bots=$Bots days=$Days"
            $strategyArgs=@('--check-economic-development',"$strategySeed","$Days",$strategyScenario,"$MapSize","$($Bots+1)","$Difficulty",$strategyDirectory)
            & $strategyExe @strategyArgs 1> $strategyCsv 2> (Join-Path $strategyDirectory 'stderr.txt')
            $strategyCode=$LASTEXITCODE
            if($strategyCode -ne 0) { throw "Campaign failed ($strategyCode): $strategyDirectory" }
        }
        $strategyRows=Import-Csv -LiteralPath $strategyCsv
        if(!$strategyRows) {throw "Missing campaign metrics: $strategyCsv"}
        $strategyCountries=@($strategyRows | Group-Object country | ForEach-Object {
            $strategyFirst=$_.Group[0];$strategyLast=$_.Group[-1]
            $strategySelection=@{};$strategyActions=@{};$strategyBuildings=@{}
            foreach($strategyProperty in $strategyLast.PSObject.Properties) {
                if($strategyProperty.Name -match '^strategy_\d+_(selected|succeeded|failed|cancelled)$') {$strategySelection[$strategyProperty.Name]=[int]$strategyProperty.Value}
                if($strategyProperty.Name -match '^foreign_action_\d+$') {$strategyActions[$strategyProperty.Name]=[int]$strategyProperty.Value}
                if($strategyProperty.Name -match '^built_(?!area_)') {$strategyBuildings[$strategyProperty.Name]=[double]$strategyProperty.Value}
            }
            [pscustomobject]@{
                country=[int]$strategyLast.country;day=[int]$strategyLast.day;land=[int]$strategyLast.land
                population_start=[double]$strategyFirst.population;population_end=[double]$strategyLast.population
                population_ratio=if([double]$strategyFirst.population -gt 0){[double]$strategyLast.population/[double]$strategyFirst.population}else{$null}
                industry_start=[double]$strategyFirst.production_power;industry_end=[double]$strategyLast.production_power
                budget_end=[double]$strategyLast.budget;completed_projects=[int]$strategyLast.completed_projects
                max_blocked_streak_days=[int]$strategyLast.max_blocked_streak
                strategies=$strategySelection;foreign_actions=$strategyActions;buildings=$strategyBuildings
            }
        })
        $strategySteps=Import-Csv -LiteralPath (Join-Path $strategyDirectory 'steps.csv')
        $strategyTiming=@{}
        foreach($strategyYear in @(1,5,10)) {
            $strategyWindow=@($strategySteps | Where-Object { [int]$_.hour -gt (($strategyYear-1)*365*24) -and [int]$_.hour -le ($strategyYear*365*24) })
            $strategyDurations=@($strategyWindow | ForEach-Object { [double]$_.milliseconds } | Sort-Object)
            if($strategyDurations.Count) {
                $strategyTiming["year$strategyYear"]=@{
                    mean_ms=($strategyDurations | Measure-Object -Average).Average
                    p95_ms=$strategyDurations[[int][math]::Floor(($strategyDurations.Count-1)*.95)]
                    p99_ms=$strategyDurations[[int][math]::Floor(($strategyDurations.Count-1)*.99)]
                    maximum_ms=$strategyDurations[-1]
                    ai_mean_ms=($strategyWindow | ForEach-Object {[double]$_.ai_ms} | Measure-Object -Average).Average
                }
            }
        }
        $strategySummary=@{
            seed=$strategySeed;scenario=$strategyScenario;difficulty=$Difficulty;exit_code=$strategyCode;wall_seconds=((Get-Date)-$strategyStart).TotalSeconds
            countries=$strategyCountries;simulation_timing=$strategyTiming;rendered_fps=$null
            fps_note='Simulation times do not establish rendered FPS. Measure speed 5 in the real window using year-5 and year-10 saves.'
        }
        $strategySummary | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $strategyDirectory 'summary.json') -Encoding utf8
        $strategyManifest+=$strategySummary
        $strategyManifest | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath (Join-Path $strategyRoot 'summary.json') -Encoding utf8
        Write-Output "Completed $strategyScenario seed=$strategySeed"
    }
}
