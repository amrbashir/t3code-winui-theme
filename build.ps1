# Builds winui.json from src/theme.json and src/theme.css,
# and winui-mica.json from the same sources plus src/mica.css.
$ErrorActionPreference = 'Stop'

function Read-Source([string] $Name) {
    $path = Join-Path (Join-Path $PSScriptRoot 'src') $Name
    [IO.File]::ReadAllText($path).Replace("`r", '').TrimEnd("`n")
}

function Build-Theme([string] $Out, [string] $Name, [string] $Description, [string[]] $CssFiles) {
    $theme = (Read-Source 'theme.json') `
        -replace '(?m)^  "name": ".*",$', "  `"name`": `"$Name`"," `
        -replace '(?m)^  "description": ".*",$', "  `"description`": `"$Description`","
    # theme.json without its closing brace, ready for one more property
    $theme = $theme -replace '\n\}$', ','

    $source = ($CssFiles | ForEach-Object { Read-Source $_ }) -join "`n"
    # Match strings and escapes as well as block comments so their contents stay intact.
    $css = [regex]::Replace($source, '(?s)/\*.*?(?:\*/|\z)|"(?:\\.|[^"\\])*"|''(?:\\.|[^''\\])*''|\\.', {
        param($match)
        if ($match.Value.StartsWith('/*')) { return '' }
        return $match.Value
    }).TrimEnd("`n") + "`n"
    $css = $css.Replace('\', '\\').Replace('"', '\"').Replace("`t", '\t').Replace("`n", '\n')

    $json = $theme + "`n" + '  "css": "' + $css + '"' + "`n}`n"
    [IO.File]::WriteAllText((Join-Path $PSScriptRoot $Out), $json, (New-Object Text.UTF8Encoding $false))
    Write-Host "Built $Out"
}

Build-Theme 'winui.json' 'WinUI' 'Windows 11 / WinUI 3 inspired theme' @('theme.css')
Build-Theme 'winui-mica.json' 'WinUI Mica' "WinUI on the window's Mica backdrop (needs the t3code-mica Windhawk mod)" @('theme.css', 'mica.css')
