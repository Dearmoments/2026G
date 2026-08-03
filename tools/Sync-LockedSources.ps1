# 最后更新：2026-08-03 15:20:00 +08:00
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Stm32Repository,

    [Parameter(Mandatory = $true)]
    [string]$Stm32Commit,

    [Parameter(Mandatory = $true)]
    [string]$FpgaRepository,

    [Parameter(Mandatory = $true)]
    [string]$FpgaCommit,

    [Parameter(Mandatory = $true)]
    [string]$TargetRepository,

    [Parameter(Mandatory = $true)]
    [string]$StagingRoot,

    [switch]$Apply
)

$ErrorActionPreference = 'Stop'
$stm32Prefix = 'stm32/code/stm32_FilterShell_2026GA/'
$fpgaPrefix = 'FPGA_ADDA/ADC_DAC_v4/'
$expectedHmiLength = 18189419L
$expectedHmiSha256 =
    '9B03C2E1E9AA5F966C45726E89A0162CE7500E041A4636C29F5502801AC7C908'

function Resolve-ExistingDirectory {
    param([Parameter(Mandatory = $true)][string]$Path)

    $resolved = (Resolve-Path -LiteralPath $Path).Path
    if (-not (Test-Path -LiteralPath $resolved -PathType Container)) {
        throw "不是目录：$resolved"
    }
    return $resolved.TrimEnd('\')
}

function Assert-LockedCommit {
    param(
        [Parameter(Mandatory = $true)][string]$Repository,
        [Parameter(Mandatory = $true)][string]$ExpectedCommit
    )

    $actual = (git -C $Repository rev-parse HEAD).Trim()
    if ($LASTEXITCODE -ne 0 -or $actual -ne $ExpectedCommit) {
        throw "来源提交不匹配：$Repository，实际 $actual，期望 $ExpectedCommit"
    }
}

function Reset-StagingDirectory {
    param(
        [Parameter(Mandatory = $true)][string]$Root,
        [Parameter(Mandatory = $true)][string]$ChildName
    )

    $rootFull = [System.IO.Path]::GetFullPath($Root).TrimEnd('\')
    if ($rootFull.Length -lt 4 -or $rootFull -match '^[A-Za-z]:$') {
        throw "拒绝使用过宽的 staging 根目录：$rootFull"
    }

    New-Item -ItemType Directory -Force -Path $rootFull | Out-Null
    $child = [System.IO.Path]::GetFullPath(
        (Join-Path $rootFull $ChildName)
    ).TrimEnd('\')
    if (-not $child.StartsWith("$rootFull\", [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "staging 子目录越界：$child"
    }
    if (Test-Path -LiteralPath $child) {
        Remove-Item -LiteralPath $child -Recurse -Force
    }
    New-Item -ItemType Directory -Force -Path $child | Out-Null
    return $child
}

function Export-TrackedSubtree {
    param(
        [Parameter(Mandatory = $true)][string]$Repository,
        [Parameter(Mandatory = $true)][string]$Prefix,
        [Parameter(Mandatory = $true)][string]$Destination
    )

    $tracked = @(
        git -C $Repository -c core.quotepath=false ls-files |
            Where-Object { $_.StartsWith($Prefix) }
    )
    if ($LASTEXITCODE -ne 0 -or $tracked.Count -eq 0) {
        throw "未找到来源子树：$Repository / $Prefix"
    }

    foreach ($gitPath in $tracked) {
        $relative = $gitPath.Substring($Prefix.Length)
        if (-not $relative) {
            continue
        }
        $source = Join-Path $Repository ($gitPath -replace '/', '\')
        $target = Join-Path $Destination ($relative -replace '/', '\')
        if (-not (Test-Path -LiteralPath $source -PathType Leaf)) {
            throw "Git 跟踪文件在工作树中缺失：$source"
        }
        $parent = Split-Path -Parent $target
        New-Item -ItemType Directory -Force -Path $parent | Out-Null
        Copy-Item -LiteralPath $source -Destination $target -Force
    }
}

function Get-TreeFileMap {
    param([Parameter(Mandatory = $true)][string]$Root)

    $map = @{}
    if (-not (Test-Path -LiteralPath $Root -PathType Container)) {
        return $map
    }
    $rootFull = [System.IO.Path]::GetFullPath($Root).TrimEnd('\')
    foreach ($file in Get-ChildItem -LiteralPath $rootFull -Recurse -File -Force) {
        $relative = $file.FullName.Substring($rootFull.Length + 1)
        $map[$relative] = [pscustomobject]@{
            Path = $file.FullName
            Length = $file.Length
            Sha256 = (Get-FileHash -Algorithm SHA256 -LiteralPath $file.FullName).Hash
        }
    }
    return $map
}

function Compare-Tree {
    param(
        [Parameter(Mandatory = $true)][string]$Component,
        [Parameter(Mandatory = $true)][string]$StagedRoot,
        [Parameter(Mandatory = $true)][string]$TargetRoot
    )

    $staged = Get-TreeFileMap -Root $StagedRoot
    $target = Get-TreeFileMap -Root $TargetRoot
    $rows = [System.Collections.Generic.List[object]]::new()

    foreach ($relative in @($staged.Keys | Sort-Object)) {
        if (-not $target.ContainsKey($relative)) {
            $rows.Add([pscustomobject]@{
                Component = $Component
                Action = 'ADD'
                Path = $relative
                SourceSha256 = $staged[$relative].Sha256
                TargetSha256 = ''
            })
        }
        elseif ($staged[$relative].Sha256 -ne $target[$relative].Sha256) {
            $rows.Add([pscustomobject]@{
                Component = $Component
                Action = 'MODIFY'
                Path = $relative
                SourceSha256 = $staged[$relative].Sha256
                TargetSha256 = $target[$relative].Sha256
            })
        }
    }

    foreach ($relative in @($target.Keys | Sort-Object)) {
        if (-not $staged.ContainsKey($relative)) {
            $rows.Add([pscustomobject]@{
                Component = $Component
                Action = 'DELETE'
                Path = $relative
                SourceSha256 = ''
                TargetSha256 = $target[$relative].Sha256
            })
        }
    }
    return $rows
}

function Apply-TreeChanges {
    param(
        [Parameter(Mandatory = $true)][string]$StagedRoot,
        [Parameter(Mandatory = $true)][string]$TargetRoot,
        [Parameter(Mandatory = $true)][object[]]$Changes
    )

    $targetFull = [System.IO.Path]::GetFullPath($TargetRoot).TrimEnd('\')
    New-Item -ItemType Directory -Force -Path $targetFull | Out-Null

    foreach ($change in @($Changes | Where-Object { $_.Action -eq 'DELETE' })) {
        $path = [System.IO.Path]::GetFullPath(
            (Join-Path $targetFull $change.Path)
        )
        if (-not $path.StartsWith("$targetFull\", [System.StringComparison]::OrdinalIgnoreCase)) {
            throw "删除目标越界：$path"
        }
        if (Test-Path -LiteralPath $path -PathType Leaf) {
            Remove-Item -LiteralPath $path -Force
        }
    }

    foreach ($change in @($Changes | Where-Object { $_.Action -ne 'DELETE' })) {
        $source = Join-Path $StagedRoot $change.Path
        $target = Join-Path $targetFull $change.Path
        $parent = Split-Path -Parent $target
        New-Item -ItemType Directory -Force -Path $parent | Out-Null
        Copy-Item -LiteralPath $source -Destination $target -Force
    }

    $directories = @(
        Get-ChildItem -LiteralPath $targetFull -Recurse -Directory -Force |
            Sort-Object { $_.FullName.Length } -Descending
    )
    foreach ($directory in $directories) {
        if (-not (Get-ChildItem -LiteralPath $directory.FullName -Force)) {
            Remove-Item -LiteralPath $directory.FullName -Force
        }
    }
}

$stm32RepositoryFull = Resolve-ExistingDirectory -Path $Stm32Repository
$fpgaRepositoryFull = Resolve-ExistingDirectory -Path $FpgaRepository
$targetRepositoryFull = Resolve-ExistingDirectory -Path $TargetRepository
$stagingRootFull = [System.IO.Path]::GetFullPath($StagingRoot).TrimEnd('\')

Assert-LockedCommit -Repository $stm32RepositoryFull -ExpectedCommit $Stm32Commit
Assert-LockedCommit -Repository $fpgaRepositoryFull -ExpectedCommit $FpgaCommit

$stagedSources = Reset-StagingDirectory `
    -Root $stagingRootFull `
    -ChildName 'sources'
$stagedStm32 = Join-Path $stagedSources 'STM32'
$stagedFpga = Join-Path $stagedSources 'FPGA'
New-Item -ItemType Directory -Force -Path $stagedStm32, $stagedFpga |
    Out-Null

Export-TrackedSubtree `
    -Repository $stm32RepositoryFull `
    -Prefix $stm32Prefix `
    -Destination $stagedStm32
Export-TrackedSubtree `
    -Repository $fpgaRepositoryFull `
    -Prefix $fpgaPrefix `
    -Destination $stagedFpga

$hmiPath = Join-Path $stagedStm32 'HMI\ds_final1.HMI'
$hmiItem = Get-Item -LiteralPath $hmiPath
$hmiHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $hmiPath).Hash
if ($hmiItem.Length -ne $expectedHmiLength -or $hmiHash -ne $expectedHmiSha256) {
    throw "HMI LFS 对象校验失败：length=$($hmiItem.Length), sha256=$hmiHash"
}

$stm32Target = Join-Path $targetRepositoryFull 'STM32'
$fpgaTarget = Join-Path $targetRepositoryFull 'FPGA'
$stm32Changes = @(
    Compare-Tree -Component 'STM32' -StagedRoot $stagedStm32 -TargetRoot $stm32Target
)
$fpgaChanges = @(
    Compare-Tree -Component 'FPGA' -StagedRoot $stagedFpga -TargetRoot $fpgaTarget
)
$changes = @($stm32Changes + $fpgaChanges)

$manifestDirectory = Join-Path $stagingRootFull 'manifests'
New-Item -ItemType Directory -Force -Path $manifestDirectory | Out-Null
$csvPath = Join-Path $manifestDirectory 'source-sync-changes.csv'
$changes |
    Sort-Object Component, Action, Path |
    Export-Csv -LiteralPath $csvPath -NoTypeInformation -Encoding utf8

$summary = [pscustomobject]@{
    Mode = if ($Apply) { 'APPLY' } else { 'DRY-RUN' }
    Stm32Commit = $Stm32Commit
    FpgaCommit = $FpgaCommit
    Add = @($changes | Where-Object { $_.Action -eq 'ADD' }).Count
    Modify = @($changes | Where-Object { $_.Action -eq 'MODIFY' }).Count
    Delete = @($changes | Where-Object { $_.Action -eq 'DELETE' }).Count
    HmiLength = $hmiItem.Length
    HmiSha256 = $hmiHash
    ChangeList = $csvPath
}

if ($Apply) {
    if ($stm32Changes.Count -gt 0) {
        Apply-TreeChanges `
            -StagedRoot $stagedStm32 `
            -TargetRoot $stm32Target `
            -Changes $stm32Changes
    }
    if ($fpgaChanges.Count -gt 0) {
        Apply-TreeChanges `
            -StagedRoot $stagedFpga `
            -TargetRoot $fpgaTarget `
            -Changes $fpgaChanges
    }

    $remaining = @(@(
        (Compare-Tree `
            -Component 'STM32' `
            -StagedRoot $stagedStm32 `
            -TargetRoot $stm32Target) +
        (Compare-Tree `
            -Component 'FPGA' `
            -StagedRoot $stagedFpga `
            -TargetRoot $fpgaTarget)
    ) | Where-Object { $null -ne $_ })
    if ($remaining.Count -ne 0) {
        throw "同步后仍有 $($remaining.Count) 项差异"
    }
}

$summary
