$ErrorActionPreference = "Stop"

$projectRoot = $PSScriptRoot
$runId = Get-Date -Format "yyyyMMdd_HHmmss_fff"
$outputDir = Join-Path $projectRoot "regression_output\$runId"

$compilerFlags = @(
    "-Wall",
    "-Wextra",
    "-Werror",
    "-std=c11",
    "-g",
    "-I.",
    "-Itests"
)

$coreSources = @(
    "nand.c",
    "ftl.c"
)

$performanceSources = $coreSources + @(
    "tests/workload.c",
    "tests/performance.c"
)

function Assert-Condition {
    param(
        [bool]$Condition,
        [string]$Message
    )

    if (-not $Condition) {
        throw $Message
    }
}

function Build-And-Run {
    param(
        [string]$Name,
        [string[]]$Sources,
        [string]$Optimization = "-O0",
        [string[]]$LinkFlags = @()
    )

    Write-Host ""
    Write-Host "========================================"
    Write-Host "Building: $Name"
    Write-Host "========================================"

    foreach ($source in $Sources) {
        Assert-Condition (Test-Path $source -PathType Leaf) "Missing source file: $source"
    }

    $exe = Join-Path $outputDir "$Name.exe"
    $log = Join-Path $outputDir "$Name.log"

    & gcc @compilerFlags $Optimization @Sources -o $exe @LinkFlags

    if ($LASTEXITCODE -ne 0) {
        throw "Compilation failed: $Name"
    }

    Write-Host "Build PASS" -ForegroundColor Green
    Write-Host "Running: $Name"

    Push-Location $outputDir

    try {
        & $exe | Tee-Object -FilePath $log | Out-Host

        if ($LASTEXITCODE -ne 0) {
            throw "Execution failed: $Name"
        }
    }
    finally {
        Pop-Location
    }

    Write-Host "Execution PASS: $Name" -ForegroundColor Green
}

function Test-Csv {
    param(
        [string]$FileName,
        [int]$ExpectedRows
    )

    $path = Join-Path $outputDir $FileName

    Assert-Condition (Test-Path $path -PathType Leaf) "Missing CSV: $FileName"

    $rows = @(Import-Csv $path)

    Assert-Condition ($rows.Count -eq $ExpectedRows) "Incorrect row count: $FileName"

    $requiredColumns = @(
        "total_erases",
        "wear_gap",
        "write_amplification",
        "block_0_erases",
        "block_1_erases",
        "block_2_erases"
    )

    $columns = @($rows[0].PSObject.Properties.Name)

    foreach ($column in $requiredColumns) {
        Assert-Condition ($columns -contains $column) "Missing column: $column"
    }

    for ($i = 0; $i -lt $rows.Count; $i++) {
        $row = $rows[$i]

        foreach ($column in $requiredColumns) {
            Assert-Condition (-not [string]::IsNullOrWhiteSpace($row.$column)) "Empty value: $FileName row $($i + 1)"
        }

        $eraseCounts = @(
            [long]$row.block_0_erases,
            [long]$row.block_1_erases,
            [long]$row.block_2_erases
        )

        $stats = $eraseCounts | Measure-Object -Sum -Minimum -Maximum

        $totalErases = [long]$stats.Sum
        $wearGap = [long]($stats.Maximum - $stats.Minimum)

        Assert-Condition ($stats.Minimum -ge 0) "Negative erase count: $FileName row $($i + 1)"

        Assert-Condition ($totalErases -eq [long]$row.total_erases) "Erase count mismatch: $FileName row $($i + 1)"

        Assert-Condition ($wearGap -eq [long]$row.wear_gap) "Wear gap mismatch: $FileName row $($i + 1)"

        $wa = [double]::Parse(
            $row.write_amplification,
            [System.Globalization.CultureInfo]::InvariantCulture
        )

        Assert-Condition (-not [double]::IsNaN($wa) -and -not [double]::IsInfinity($wa) -and $wa -ge 1.0) "Invalid WA: $FileName row $($i + 1)"

        if (($columns -contains "host_writes") -and ($columns -contains "nand_programs")) {
            $hostWrites = [long]$row.host_writes
            $nandPrograms = [long]$row.nand_programs

            Assert-Condition ($hostWrites -gt 0) "Invalid host writes: $FileName row $($i + 1)"

            $expectedWa = $nandPrograms / [double]$hostWrites

            Assert-Condition ([Math]::Abs($wa - $expectedWa) -le 0.000001) "WA mismatch: $FileName row $($i + 1)"
        }

        if (($columns -contains "static_wl_enabled") -and ([int]$row.static_wl_enabled -eq 0)) {
            Assert-Condition ([long]$row.wl_cycles -eq 0) "Unexpected WL cycle: $FileName row $($i + 1)"

            Assert-Condition ([long]$row.wl_migrations -eq 0) "Unexpected WL migration: $FileName row $($i + 1)"
        }

        if (($columns -contains "check_interval") -and ([int]$row.check_interval -eq 0)) {
            Assert-Condition ([long]$row.attempts -eq 0) "Unexpected WL attempt: $FileName row $($i + 1)"

            Assert-Condition ([long]$row.wl_cycles -eq 0) "Unexpected WL cycle: $FileName row $($i + 1)"

            Assert-Condition ([long]$row.wl_migrations -eq 0) "Unexpected WL migration: $FileName row $($i + 1)"
        }
    }

    Write-Host "CSV PASS: $FileName ($ExpectedRows rows)" -ForegroundColor Green
}

Push-Location $projectRoot

try {
    Get-Command gcc -ErrorAction Stop | Out-Null

    New-Item -ItemType Directory -Path $outputDir -Force | Out-Null

    Write-Host "SSD FTL Simulator - Final Regression Test"
    Write-Host "========================================"

    # Stage 1-6: Functional and unit tests
    Build-And-Run -Name "main" -Sources ($performanceSources + @(
        "main.c",
        "tests/test_nand.c",
        "tests/test_ftl.c",
        "tests/test_gc.c",
        "tests/test_wl.c",
        "tests/test_workload.c",
        "tests/test_performance.c"
    )) -LinkFlags @("-lm")

    $unitTestLog = Join-Path $outputDir "main.log"
    $expectedUnitTestCount = 77

    $unitTestCount = @(
        Get-Content $unitTestLog | Where-Object {
            $_ -match '^\s*\[\s*PASS\s*\]'
        }
    ).Count

    Assert-Condition ($unitTestCount -eq $expectedUnitTestCount) "Unit test count mismatch: expected $expectedUnitTestCount, found $unitTestCount"

    Write-Host "Unit tests passed: $unitTestCount/$expectedUnitTestCount"

    # Stage 4: GC stress test
    Build-And-Run -Name "gc_stress" -Sources ($coreSources + @(
        "tests/gc_stress.c"
    )) -Optimization "-O2"

    $stressLog = Join-Path $outputDir "gc_stress.log"
    $stressContent = Get-Content $stressLog -Raw

    Assert-Condition ($stressContent -match '(?m)^Successful updates:\s*1000000\s*$') "GC stress update count mismatch"

    Assert-Condition ($stressContent -match '(?m)^No-free-page responses:\s*0\s*$') "GC stress encountered no-free-page responses"

    Assert-Condition ($stressContent -match 'All LPN readbacks and PPN ownership checks passed\.') "GC stress integrity check missing"

    Write-Host "GC stress validation: 1000000/1000000 updates PASS" -ForegroundColor Green

    # Stage 5: WL workload test
    Build-And-Run -Name "wl_workload" -Sources ($coreSources + @(
        "tests/wl_workload.c"
    ))

    # Stage 6: Parameter sweep
    Build-And-Run -Name "performance_sweep" -Sources ($performanceSources + @(
        "tests/performance_sweep.c"
    )) -LinkFlags @("-lm")

    Test-Csv -FileName "performance_sweep.csv" -ExpectedRows 64

    # Stage 6: GC and Static WL comparison
    Build-And-Run -Name "performance_comparison" -Sources ($performanceSources + @(
        "tests/performance_comparison.c"
    )) -LinkFlags @("-lm")

    Test-Csv -FileName "performance_comparison.csv" -ExpectedRows 128

    # Stage 6: Static WL optimization
    Build-And-Run -Name "static_wl_optimization" -Sources ($performanceSources + @(
        "tests/static_wl_optimization.c"
    )) -LinkFlags @("-lm")

    Test-Csv -FileName "static_wl_optimization.csv" -ExpectedRows 320

    Write-Host ""
    Write-Host "========================================"
    Write-Host "FINAL REGRESSION TEST: PASS" -ForegroundColor Green
    Write-Host "========================================"
    Write-Host "Build and execution targets : 6/6"
    Write-Host "Unit tests passed           : $unitTestCount"
    Write-Host "CSV files validated         : 3/3"
    Write-Host "CSV cases validated         : 512/512"
    Write-Host "Output directory            : $outputDir"

    exit 0
}
catch {
    Write-Host ""
    Write-Host "FINAL REGRESSION TEST: FAIL" -ForegroundColor Red
    Write-Host $_.Exception.Message -ForegroundColor Red

    exit 1
}
finally {
    Pop-Location
}