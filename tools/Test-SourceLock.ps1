# 最后更新：2026-08-03 15:30:00 +08:00
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$Stm32Repository,
    [Parameter(Mandatory = $true)][string]$Stm32Commit,
    [Parameter(Mandatory = $true)][string]$FpgaRepository,
    [Parameter(Mandatory = $true)][string]$FpgaCommit,
    [Parameter(Mandatory = $true)][string]$TargetRepository,
    [Parameter(Mandatory = $true)][string]$OutputCsv
)

$ErrorActionPreference = 'Stop'

function Add-ComponentRows {
    param(
        [Parameter(Mandatory = $true)]
        [AllowEmptyCollection()]
        [System.Collections.Generic.List[object]]$Rows,
        [Parameter(Mandatory = $true)][string]$Component,
        [Parameter(Mandatory = $true)][string]$SourceRepository,
        [Parameter(Mandatory = $true)][string]$SourceCommit,
        [Parameter(Mandatory = $true)][string]$SourcePrefix,
        [Parameter(Mandatory = $true)][string]$TargetRoot
    )

    $actualCommit = (git -C $SourceRepository rev-parse HEAD).Trim()
    if ($LASTEXITCODE -ne 0 -or $actualCommit -ne $SourceCommit) {
        throw "$Component 来源提交不匹配：$actualCommit"
    }

    $tracked = @(
        git -C $SourceRepository -c core.quotepath=false ls-files |
            Where-Object { $_.StartsWith($SourcePrefix) }
    )
    foreach ($gitPath in $tracked) {
        $relative = $gitPath.Substring($SourcePrefix.Length)
        $source = Join-Path $SourceRepository ($gitPath -replace '/', '\')
        $target = Join-Path $TargetRoot ($relative -replace '/', '\')
        $extension = [System.IO.Path]::GetExtension($relative).ToLowerInvariant()
        $category = if ($extension -eq '.md') { 'DOCUMENT' } else { 'LOCKED_SOURCE' }
        $sourceHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $source).Hash
        $targetHash = if (Test-Path -LiteralPath $target -PathType Leaf) {
            (Get-FileHash -Algorithm SHA256 -LiteralPath $target).Hash
        }
        else {
            ''
        }
        $status = if (-not $targetHash) {
            'MISSING'
        }
        elseif ($sourceHash -eq $targetHash) {
            'MATCH'
        }
        elseif ($category -eq 'DOCUMENT') {
            'DOCUMENT_UPDATED'
        }
        else {
            'MISMATCH'
        }

        $Rows.Add([pscustomobject]@{
            Component = $Component
            Path = ($relative -replace '\\', '/')
            Category = $category
            SourceCommit = $SourceCommit
            SourceSha256 = $sourceHash
            FinalSha256 = $targetHash
            Status = $status
        })
    }
}

$targetFull = (Resolve-Path -LiteralPath $TargetRepository).Path
$rows = [System.Collections.Generic.List[object]]::new()
Add-ComponentRows `
    -Rows $rows `
    -Component 'STM32' `
    -SourceRepository (Resolve-Path -LiteralPath $Stm32Repository).Path `
    -SourceCommit $Stm32Commit `
    -SourcePrefix 'stm32/code/stm32_FilterShell_2026GA/' `
    -TargetRoot (Join-Path $targetFull 'STM32')
Add-ComponentRows `
    -Rows $rows `
    -Component 'FPGA' `
    -SourceRepository (Resolve-Path -LiteralPath $FpgaRepository).Path `
    -SourceCommit $FpgaCommit `
    -SourcePrefix 'FPGA_ADDA/ADC_DAC_v4/' `
    -TargetRoot (Join-Path $targetFull 'FPGA')

$bad = @($rows | Where-Object { $_.Status -in @('MISSING', 'MISMATCH') })
$outputParent = Split-Path -Parent $OutputCsv
New-Item -ItemType Directory -Force -Path $outputParent | Out-Null
$rows |
    Sort-Object Component, Path |
    Export-Csv -LiteralPath $OutputCsv -NoTypeInformation -Encoding utf8

if ($bad.Count -ne 0) {
    $bad | Format-Table -AutoSize | Out-String | Write-Error
    throw "锁定源码存在 $($bad.Count) 项缺失或哈希不一致"
}

[pscustomobject]@{
    Result = 'PASS'
    LockedSourceFiles = @(
        $rows | Where-Object { $_.Category -eq 'LOCKED_SOURCE' }
    ).Count
    MatchingSourceFiles = @(
        $rows | Where-Object {
            $_.Category -eq 'LOCKED_SOURCE' -and $_.Status -eq 'MATCH'
        }
    ).Count
    UpdatedDocuments = @(
        $rows | Where-Object { $_.Status -eq 'DOCUMENT_UPDATED' }
    ).Count
    Manifest = $OutputCsv
}
