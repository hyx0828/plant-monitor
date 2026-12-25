# Publish the dashboard folder to the gh-pages branch used by GitHub Pages.
$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$dashboard = Join-Path $root 'dashboard'
$site = Join-Path ([System.IO.Path]::GetTempPath()) ('plant-pages-' + [guid]::NewGuid().ToString('N'))
$git = (Get-Command git -ErrorAction SilentlyContinue).Source
if (-not $git) {
    $git = 'C:\Program Files\Git\cmd\git.exe'
}
if (-not (Test-Path $git)) {
    throw 'git.exe not found. Install Git or add it to PATH.'
}
if (-not (Test-Path (Join-Path $dashboard 'index.html'))) {
    throw "dashboard/index.html not found under $root"
}

New-Item -ItemType Directory -Force -Path $site | Out-Null
try {
    Copy-Item -Path (Join-Path $dashboard '*') -Destination $site -Recurse -Force
    & $git -C $site init -b gh-pages | Out-Null
    & $git -C $site config user.name 'hyx0828'
    & $git -C $site config user.email 'hyx0828@users.noreply.github.com'
    & $git -C $site add -A
    & $git -C $site commit -m 'deploy: publish dashboard' | Out-Null
    & $git -C $site remote add origin 'https://github.com/hyx0828/plant-monitor.git'
    & $git -C $site push -u origin gh-pages --force
    if ($LASTEXITCODE -ne 0) {
        throw 'git push to gh-pages failed'
    }
    Write-Host 'Published: https://hyx0828.github.io/plant-monitor/'
}
finally {
    if (Test-Path $site) {
        Remove-Item -LiteralPath $site -Recurse -Force
    }
}
