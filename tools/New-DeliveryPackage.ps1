# 最后更新：2026-08-03 16:55:00 +08:00
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$SourceTree,
    [Parameter(Mandatory = $true)][string]$OutputDirectory,
    [string]$Stm32Hex = '',
    [string]$FpgaSof = '',
    [string]$HmiTft = '',
    [string]$TjcEditorVersion = '',
    [string]$ReleaseTag = '2026g-final-v1.0',
    [switch]$Apply
)

$ErrorActionPreference = 'Stop'
$expectedHmiSha256 =
    '9B03C2E1E9AA5F966C45726E89A0162CE7500E041A4636C29F5502801AC7C908'
$expectedHmiLength = 18189419L
$expectedHmiTftSha256 =
    '58198D26D0C2BD8F0B7A8FB2D0E7008BE8E636DD47322D42AD382E04D055C422'
$expectedHmiTftLength = 5133860L
$expectedTjcEditorVersion = '1.68.1.3037'
$originalReportSha256 =
    'DABB3094E78956640B2B85D8A1BE09871C95FC19730AE24814E04109E9CB4EE6'
$publicDocxSha256 =
    'D7E1AE749768BACB7A2667B94AC99EA74181A19D32EF204EEAEA0F4C3D986852'
$publicPdfSha256 =
    '7C321282130C517D25BD265F89966CB79B36558FA65E99E0319C452C2FC30CF5'

$sourceFull = (Resolve-Path -LiteralPath $SourceTree).Path.TrimEnd('\')
$blockers = [System.Collections.Generic.List[string]]::new()

$statusFile = Join-Path $sourceFull 'VERIFICATION_STATUS.md'
if (-not (Test-Path -LiteralPath $statusFile -PathType Leaf)) {
    $blockers.Add('缺少 VERIFICATION_STATUS.md')
}
else {
    $statusText = Get-Content -LiteralPath $statusFile -Raw
    if ($statusText -match '\|\s*(PENDING|FAIL)\s*\|') {
        $blockers.Add('VERIFICATION_STATUS.md 仍含 PENDING 或 FAIL')
    }
}

$gitStatus = @(git -C $sourceFull status --porcelain)
if ($LASTEXITCODE -ne 0) {
    $blockers.Add('SourceTree 不是有效 Git 工作树')
}
elseif ($gitStatus.Count -ne 0) {
    $blockers.Add('SourceTree 不是干净工作树')
}

$headOutput = git -C $sourceFull rev-parse HEAD 2>$null
$head = if ($headOutput) { "$headOutput".Trim() } else { '' }
$tagOutput = git -C $sourceFull rev-list -n 1 $ReleaseTag 2>$null
$tagCommit = if ($tagOutput) { "$tagOutput".Trim() } else { '' }
if (-not $tagCommit -or $tagCommit -ne $head) {
    $blockers.Add("HEAD 未准确对应标签 $ReleaseTag")
}

$artifactInputs = [ordered]@{
    STM32_HEX = $Stm32Hex
    FPGA_SOF = $FpgaSof
    HMI_TFT = $HmiTft
}
foreach ($name in $artifactInputs.Keys) {
    $path = $artifactInputs[$name]
    if (-not $path -or -not (Test-Path -LiteralPath $path -PathType Leaf)) {
        $blockers.Add("缺少制品：$name")
    }
}
if (-not $TjcEditorVersion) {
    $blockers.Add('缺少 TJC 编辑器版本记录')
}
elseif ($TjcEditorVersion -ne $expectedTjcEditorVersion) {
    $blockers.Add(
        "TJC 编辑器版本不匹配：要求 $expectedTjcEditorVersion"
    )
}

if ($HmiTft -and (Test-Path -LiteralPath $HmiTft -PathType Leaf)) {
    $hmiTftItem = Get-Item -LiteralPath $HmiTft
    $hmiTftHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $HmiTft).Hash
    if (
        $hmiTftItem.Length -ne $expectedHmiTftLength -or
        $hmiTftHash -ne $expectedHmiTftSha256
    ) {
        $blockers.Add('HMI TFT 大小或 SHA256 不匹配')
    }
}

$publicReportPaths = [ordered]@{
    DOCX = @(
        (Join-Path $sourceFull 'Report\G题设计报告_最终版.docx'),
        $publicDocxSha256
    )
    PDF = @(
        (Join-Path $sourceFull 'Report\G题设计报告_最终版.pdf'),
        $publicPdfSha256
    )
}
foreach ($reportType in $publicReportPaths.Keys) {
    $reportPath = $publicReportPaths[$reportType][0]
    $expectedHash = $publicReportPaths[$reportType][1]
    if (-not (Test-Path -LiteralPath $reportPath -PathType Leaf)) {
        $blockers.Add("缺少公开报告：$reportType")
    }
    elseif ((Get-FileHash -Algorithm SHA256 -LiteralPath $reportPath).Hash -ne $expectedHash) {
        $blockers.Add("公开报告哈希不匹配：$reportType")
    }
}

$hmiPath = Join-Path $sourceFull 'STM32\HMI\ds_final1.HMI'
if (-not (Test-Path -LiteralPath $hmiPath -PathType Leaf)) {
    $blockers.Add('缺少锁定 HMI 源文件')
}
else {
    $hmiItem = Get-Item -LiteralPath $hmiPath
    $hmiHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $hmiPath).Hash
    if ($hmiItem.Length -ne $expectedHmiLength -or $hmiHash -ne $expectedHmiSha256) {
        $blockers.Add('锁定 HMI 大小或 SHA256 不匹配')
    }
}

$gateResult = [pscustomobject]@{
    Result = if ($blockers.Count -eq 0) { 'READY' } else { 'BLOCKED' }
    Apply = [bool]$Apply
    Head = $head
    ReleaseTag = $ReleaseTag
    Blockers = @($blockers)
}

if ($blockers.Count -ne 0) {
    $gateResult
    if ($Apply) {
        throw "正式打包门禁未通过：$($blockers -join '；')"
    }
    return
}

if (-not $Apply) {
    $gateResult
    return
}

$outputFull = [System.IO.Path]::GetFullPath($OutputDirectory).TrimEnd('\')
if ($outputFull.Length -lt 4 -or $outputFull -match '^[A-Za-z]:$') {
    throw "拒绝使用过宽的输出目录：$outputFull"
}
New-Item -ItemType Directory -Force -Path $outputFull | Out-Null

$zipPath = Join-Path $outputFull '2026G_v1.0_delivery.zip'
$zipHashPath = Join-Path $outputFull '2026G_v1.0_delivery.zip.sha256'
$externalManifest = Join-Path $outputFull 'manifest.json'
foreach ($path in @($zipPath, $zipHashPath, $externalManifest)) {
    if (Test-Path -LiteralPath $path) {
        throw "输出已存在，拒绝覆盖：$path"
    }
}

$assemblyRoot = Join-Path $outputFull (
    '.release-work-' + [guid]::NewGuid().ToString('N')
)
New-Item -ItemType Directory -Force -Path $assemblyRoot | Out-Null
try {
    $tracked = @(git -C $sourceFull -c core.quotepath=false ls-files)
    foreach ($relativeGit in $tracked) {
        $relative = $relativeGit -replace '/', '\'
        $source = Join-Path $sourceFull $relative
        if (-not (Test-Path -LiteralPath $source -PathType Leaf)) {
            throw "跟踪文件缺失或 LFS 未还原：$relativeGit"
        }
        $target = Join-Path $assemblyRoot $relative
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $target) |
            Out-Null
        Copy-Item -LiteralPath $source -Destination $target -Force
    }

    $artifactDirectory = Join-Path $assemblyRoot 'Artifacts'
    New-Item -ItemType Directory -Force -Path $artifactDirectory | Out-Null
    Copy-Item -LiteralPath $Stm32Hex -Destination (
        Join-Path $artifactDirectory 'stm32_FilterShell_2026GA.hex'
    )
    Copy-Item -LiteralPath $FpgaSof -Destination (
        Join-Path $artifactDirectory 'ADC_RAM_G.sof'
    )
    Copy-Item -LiteralPath $HmiTft -Destination (
        Join-Path $artifactDirectory 'ds_final1.TFT'
    )

    $fileRecords = @(
        Get-ChildItem -LiteralPath $assemblyRoot -Recurse -File -Force |
            Sort-Object FullName |
            ForEach-Object {
                [pscustomobject]@{
                    path = ($_.FullName.Substring($assemblyRoot.Length + 1) -replace '\\', '/')
                    size = $_.Length
                    sha256 = (Get-FileHash -Algorithm SHA256 -LiteralPath $_.FullName).Hash
                }
            }
    )

    $manifest = [ordered]@{
        schema = '2026G-delivery-manifest/v1'
        created_at = (Get-Date).ToString('yyyy-MM-ddTHH:mm:sszzz')
        release_tag = $ReleaseTag
        repository_commit = $head
        stm32_source_commit = '4585502fc486e6b5cff8079cb0716b113b1bdbd0'
        fpga_source_commit = 'ef0fb71c767e0fddb7d1c15d22a7a1dec953b1a6'
        original_report_sha256 = $originalReportSha256
        public_report_docx_sha256 = (
            Get-FileHash -Algorithm SHA256 -LiteralPath (
                Join-Path $assemblyRoot 'Report\G题设计报告_最终版.docx'
            )
        ).Hash
        public_report_pdf_sha256 = (
            Get-FileHash -Algorithm SHA256 -LiteralPath (
                Join-Path $assemblyRoot 'Report\G题设计报告_最终版.pdf'
            )
        ).Hash
        tools = [ordered]@{
            gcc = '15.2.0'
            keil_mdk = '5.41'
            arm_compiler = '5.06 update 7 (build 960)'
            modelsim = 'Intel FPGA Starter Edition 2020.1'
            quartus = '18.0.0 Build 614'
            tjc_editor = $TjcEditorVersion
        }
        files = $fileRecords
    }

    $manifestPath = Join-Path $assemblyRoot 'manifest.json'
    $manifest | ConvertTo-Json -Depth 8 |
        Set-Content -LiteralPath $manifestPath -Encoding utf8

    $checksumLines = @(
        Get-ChildItem -LiteralPath $assemblyRoot -Recurse -File -Force |
            Where-Object { $_.Name -ne 'SHA256SUMS.txt' } |
            Sort-Object FullName |
            ForEach-Object {
                $relative = $_.FullName.Substring($assemblyRoot.Length + 1) -replace '\\', '/'
                $hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $_.FullName).Hash
                "$hash  $relative"
            }
    )
    $checksumLines |
        Set-Content -LiteralPath (Join-Path $assemblyRoot 'SHA256SUMS.txt') -Encoding utf8

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [System.IO.Compression.ZipFile]::CreateFromDirectory(
        $assemblyRoot,
        $zipPath,
        [System.IO.Compression.CompressionLevel]::Optimal,
        $false
    )
    $zipHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $zipPath).Hash
    "$zipHash  2026G_v1.0_delivery.zip" |
        Set-Content -LiteralPath $zipHashPath -Encoding ascii
    Copy-Item -LiteralPath $manifestPath -Destination $externalManifest

    [pscustomobject]@{
        Result = 'PASS'
        Zip = $zipPath
        ZipSha256 = $zipHash
        Manifest = $externalManifest
    }
}
finally {
    if (
        (Test-Path -LiteralPath $assemblyRoot) -and
        $assemblyRoot.StartsWith("$outputFull\.release-work-", [System.StringComparison]::OrdinalIgnoreCase)
    ) {
        Remove-Item -LiteralPath $assemblyRoot -Recurse -Force
    }
}
