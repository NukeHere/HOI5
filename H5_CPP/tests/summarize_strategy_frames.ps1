param([Parameter(Mandatory=$true)][string]$Directory)
$ErrorActionPreference='Stop'
$strategyFrames=@(Import-Csv -LiteralPath (Join-Path $Directory 'frames.csv'))
if($strategyFrames.Count -lt 2){throw 'Not enough rendered frames'}
if(@($strategyFrames | Where-Object {$_.speed -ne '5' -or $_.paused -ne '0'}).Count){throw 'Benchmark changed speed or paused'}
$strategyTimes=@($strategyFrames | ForEach-Object {[double]$_.frame_ms} | Sort-Object)
$strategyFirst=[double]$strategyFrames[0].seconds
$strategyLast=[double]$strategyFrames[-1].seconds
$strategySeconds=$strategyLast-$strategyFirst+[double]$strategyFrames[0].frame_ms/1000.
$strategyBins=@($strategyFrames | Group-Object {[int][math]::Floor([double]$_.seconds)} |
    Where-Object {[int]$_.Name -gt [math]::Floor($strategyFirst) -and [int]$_.Name -lt [math]::Floor($strategyLast)} | ForEach-Object {$_.Count})
$strategyLeft=0;$strategyMinimum=$strategyFrames.Count
for($strategyRight=0;$strategyRight -lt $strategyFrames.Count;++$strategyRight) {
    $strategyNow=[double]$strategyFrames[$strategyRight].seconds
    while($strategyLeft -lt $strategyRight -and [double]$strategyFrames[$strategyLeft].seconds -le $strategyNow-1.){++$strategyLeft}
    if($strategyNow-$strategyFirst -ge 1.){$strategyMinimum=[math]::Min($strategyMinimum,$strategyRight-$strategyLeft+1)}
}
$strategyAdvance=[int]$strategyFrames[-1].simulation_hour-[int]$strategyFrames[0].simulation_hour
if($strategyAdvance -le 0){throw 'Simulation did not advance'}
$strategySummary=[ordered]@{
    frames=$strategyFrames.Count;seconds=$strategySeconds;fps=$strategyFrames.Count/$strategySeconds
    minimum_full_second_fps=($strategyBins | Measure-Object -Minimum).Minimum;minimum_rolling_second_fps=$strategyMinimum
    p95_frame_ms=$strategyTimes[[int][math]::Floor(($strategyTimes.Count-1)*.95)]
    p99_frame_ms=$strategyTimes[[int][math]::Floor(($strategyTimes.Count-1)*.99)];maximum_frame_ms=$strategyTimes[-1]
    simulation_hours_advanced=$strategyAdvance;speed=5;paused=$false
    countries=[int]$strategyFrames[-1].countries;division_records=[int]$strategyFrames[-1].divisions
    passes_20_fps=$strategyMinimum -ge 20
}
$strategySummary | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Directory 'summary.json') -Encoding utf8
$strategySummary | ConvertTo-Json
