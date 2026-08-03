# 最后更新：2026-08-03 15:10:00 +08:00
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$SourceDocx,

    [Parameter(Mandatory = $true)]
    [string]$OutputDocx,

    [Parameter(Mandatory = $true)]
    [string]$OutputPdf,

    [string]$ExpectedSourceSha256 = ''
)

$ErrorActionPreference = 'Stop'

function Replace-WordTextExact {
    param(
        [Parameter(Mandatory = $true)]$Range,
        [Parameter(Mandatory = $true)][string]$OldText,
        [Parameter(Mandatory = $true)][string]$NewText
    )

    $find = $Range.Find
    $find.ClearFormatting()
    $find.Replacement.ClearFormatting()
    $find.Text = $OldText
    $find.Replacement.Text = $NewText
    $find.Forward = $true
    $find.Wrap = 0
    $find.Format = $false
    $find.MatchCase = $true
    $find.MatchWholeWord = $false
    $find.MatchWildcards = $false
    return $find.Execute(
        $OldText,
        $true,
        $false,
        $false,
        $false,
        $false,
        $true,
        0,
        $false,
        $NewText,
        2
    )
}

function Set-ZipXmlEntry {
    param(
        [Parameter(Mandatory = $true)]$Archive,
        [Parameter(Mandatory = $true)][string]$EntryName,
        [Parameter(Mandatory = $true)][xml]$Xml
    )

    $oldEntry = $Archive.GetEntry($EntryName)
    if ($null -eq $oldEntry) {
        return
    }

    $memory = [System.IO.MemoryStream]::new()
    try {
        $settings = [System.Xml.XmlWriterSettings]::new()
        $settings.Encoding = [System.Text.UTF8Encoding]::new($false)
        $settings.Indent = $false
        $settings.OmitXmlDeclaration = $false
        $writer = [System.Xml.XmlWriter]::Create($memory, $settings)
        try {
            $Xml.Save($writer)
        }
        finally {
            $writer.Dispose()
        }

        $bytes = $memory.ToArray()
        $oldEntry.Delete()
        $newEntry = $Archive.CreateEntry(
            $EntryName,
            [System.IO.Compression.CompressionLevel]::Optimal
        )
        $stream = $newEntry.Open()
        try {
            $stream.Write($bytes, 0, $bytes.Length)
        }
        finally {
            $stream.Dispose()
        }
    }
    finally {
        $memory.Dispose()
    }
}

function Read-ZipEntryText {
    param(
        [Parameter(Mandatory = $true)]$Entry
    )

    $reader = [System.IO.StreamReader]::new(
        $Entry.Open(),
        [System.Text.Encoding]::UTF8,
        $true
    )
    try {
        return $reader.ReadToEnd()
    }
    finally {
        $reader.Dispose()
    }
}

function Remove-OpenXmlRevisionMetadata {
    param(
        [Parameter(Mandatory = $true)][string]$DocxPath
    )

    Add-Type -AssemblyName System.IO.Compression
    Add-Type -AssemblyName System.IO.Compression.FileSystem

    $archive = [System.IO.Compression.ZipFile]::Open(
        $DocxPath,
        [System.IO.Compression.ZipArchiveMode]::Update
    )
    try {
        $wordNamespace =
            'http://schemas.openxmlformats.org/wordprocessingml/2006/main'
        $xmlEntries = @(
            $archive.Entries |
                Where-Object { $_.FullName -match '\.(xml|rels)$' } |
                ForEach-Object { $_.FullName }
        )

        foreach ($entryName in $xmlEntries) {
            $entry = $archive.GetEntry($entryName)
            if ($null -eq $entry) {
                continue
            }

            [xml]$xml = Read-ZipEntryText -Entry $entry
            $xml.PreserveWhitespace = $true

            foreach ($node in @($xml.SelectNodes('//*'))) {
                foreach ($attribute in @($node.Attributes)) {
                    if (
                        $attribute.NamespaceURI -eq $wordNamespace -and
                        $attribute.LocalName.StartsWith('rsid')
                    ) {
                        [void]$node.Attributes.Remove($attribute)
                    }
                }
            }

            foreach (
                $rsidsNode in
                @($xml.SelectNodes('//*[local-name()="rsids"]'))
            ) {
                [void]$rsidsNode.ParentNode.RemoveChild($rsidsNode)
            }

            if ($entryName -eq 'docProps/core.xml') {
                $namespaceManager =
                    [System.Xml.XmlNamespaceManager]::new($xml.NameTable)
                $namespaceManager.AddNamespace(
                    'dc',
                    'http://purl.org/dc/elements/1.1/'
                )
                $namespaceManager.AddNamespace(
                    'cp',
                    'http://schemas.openxmlformats.org/package/2006/metadata/core-properties'
                )

                $creator = $xml.SelectSingleNode('//dc:creator', $namespaceManager)
                if ($null -ne $creator) {
                    $creator.InnerText = '2026 G题项目组'
                }
                $lastModifiedBy = $xml.SelectSingleNode(
                    '//cp:lastModifiedBy',
                    $namespaceManager
                )
                if ($null -ne $lastModifiedBy) {
                    $lastModifiedBy.InnerText = '2026 G题项目组'
                }
                $revision = $xml.SelectSingleNode(
                    '//cp:revision',
                    $namespaceManager
                )
                if ($null -ne $revision) {
                    $revision.InnerText = '1'
                }
            }

            Set-ZipXmlEntry -Archive $archive -EntryName $entryName -Xml $xml
        }
    }
    finally {
        $archive.Dispose()
    }

    $scanArchive = [System.IO.Compression.ZipFile]::OpenRead($DocxPath)
    try {
        foreach (
            $entry in
            @($scanArchive.Entries | Where-Object { $_.FullName -match '\.(xml|rels)$' })
        ) {
            $text = Read-ZipEntryText -Entry $entry
            if (
                $text -match
                '1592217311qq\.com|柒\.|file:/+|(?<![A-Za-z])[A-Za-z]:[\\/]'
            ) {
                throw "公开报告仍含私人元数据或本地路径：$($entry.FullName)"
            }
            if ($text -match '<w:(ins|del|moveFrom|moveTo)(\s|>)') {
                throw "公开报告仍含历史修订内容：$($entry.FullName)"
            }
            if ($text -match 'w:rsid') {
                throw "公开报告仍含 rsid：$($entry.FullName)"
            }
        }
    }
    finally {
        $scanArchive.Dispose()
    }
}

$sourceItem = Get-Item -LiteralPath $SourceDocx
if (-not $sourceItem.Exists) {
    throw "找不到源报告：$SourceDocx"
}

$sourceHashBefore = (
    Get-FileHash -Algorithm SHA256 -LiteralPath $SourceDocx
).Hash
if (
    $ExpectedSourceSha256 -and
    $sourceHashBefore -ne $ExpectedSourceSha256.ToUpperInvariant()
) {
    throw "源报告 SHA256 不匹配：$sourceHashBefore"
}

$outputDirectory = Split-Path -Parent $OutputDocx
$pdfDirectory = Split-Path -Parent $OutputPdf
New-Item -ItemType Directory -Force -Path $outputDirectory, $pdfDirectory |
    Out-Null
Copy-Item -LiteralPath $SourceDocx -Destination $OutputDocx -Force

$word = New-Object -ComObject Word.Application
$word.Visible = $false
$word.DisplayAlerts = 0
try {
    $document = $word.Documents.Open($OutputDocx, $false, $false)
    try {
        if ($document.Revisions.Count -gt 0) {
            $document.AcceptAllRevisions()
        }
        if ($document.Comments.Count -gt 0) {
            $document.DeleteAllComments()
        }

        $oldPowerText =
            '为前端信号调理运放提供 ±5V 双极性供电，为FPGA提供负电源'
        $newPowerText =
            '为 AD8065、AD8138 等前端模拟调理电路提供 ±5 V 供电；FPGA 使用其数字正电源'
        if (-not (Replace-WordTextExact -Range $document.Content `
            -OldText $oldPowerText -NewText $newPowerText)) {
            throw '未找到 MAX660 技术表述，报告未修改'
        }

        if (-not (Replace-WordTextExact -Range $document.Content `
            -OldText '最大误差0 Hz' -NewText '显示值误差 0 Hz')) {
            throw '未找到频率误差表述，报告未修改'
        }

        $nonBreakingSpace = [char]0x00A0
        foreach ($replacement in @(
            @('112.590 mV', "112.590${nonBreakingSpace}mV"),
            @('14.85 mV', "14.85${nonBreakingSpace}mV")
        )) {
            if (-not (Replace-WordTextExact `
                -Range $document.Tables.Item(1).Range `
                -OldText $replacement[0] -NewText $replacement[1])) {
                throw "未找到需要保持同行的表格数值：$($replacement[0])"
            }
        }

        $table = $document.Tables.Item(1)
        $table.AllowAutoFit = $false
        $table.TopPadding = 2.5
        $table.BottomPadding = 2.5
        $table.LeftPadding = 3.0
        $table.RightPadding = 3.0
        $table.Rows.AllowBreakAcrossPages = $false
        $table.Range.Font.Size = 10.5
        $table.Rows.Item(1).Range.Font.Size = 11.5
        $widths = @(73.0, 98.0, 120.0, 68.0, 56.0)
        for ($column = 1; $column -le $widths.Count; $column++) {
            $table.Columns.Item($column).SetWidth($widths[$column - 1], 0)
        }

        $document.RemovePersonalInformation = $true
        $document.RemoveDocumentInformation(99)
        $document.SaveAs2($OutputDocx, 12)
    }
    finally {
        $document.Close(0)
        [void][Runtime.InteropServices.Marshal]::ReleaseComObject($document)
    }
}
finally {
    $word.Quit()
    [void][Runtime.InteropServices.Marshal]::ReleaseComObject($word)
}

Remove-OpenXmlRevisionMetadata -DocxPath $OutputDocx

$word = New-Object -ComObject Word.Application
$word.Visible = $false
$word.DisplayAlerts = 0
try {
    $document = $word.Documents.Open($OutputDocx, $false, $true)
    try {
        $pageCount = $document.ComputeStatistics(2)
        if ($pageCount -ne 9) {
            throw "报告页数发生变化，实际为 $pageCount 页"
        }
        $document.ExportAsFixedFormat($OutputPdf, 17)
    }
    finally {
        $document.Close(0)
        [void][Runtime.InteropServices.Marshal]::ReleaseComObject($document)
    }
}
finally {
    $word.Quit()
    [void][Runtime.InteropServices.Marshal]::ReleaseComObject($word)
}

$sourceHashAfter = (
    Get-FileHash -Algorithm SHA256 -LiteralPath $SourceDocx
).Hash
if ($sourceHashAfter -ne $sourceHashBefore) {
    throw '源报告在处理过程中发生变化'
}

[pscustomobject]@{
    SourceSha256 = $sourceHashAfter
    PublicDocxSha256 = (
        Get-FileHash -Algorithm SHA256 -LiteralPath $OutputDocx
    ).Hash
    PublicPdfSha256 = (
        Get-FileHash -Algorithm SHA256 -LiteralPath $OutputPdf
    ).Hash
    Pages = 9
}
