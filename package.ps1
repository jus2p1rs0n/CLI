# 打包「給使用者的」發佈資料夾與 zip：只放執行時需要的東西（白名單），開發用的一律不放。
#   用法：powershell -ExecutionPolicy Bypass -File package.ps1 -Version 1.1.0
#   注意：不要拿掉 Qt Quick Controls 的其他樣式（Imagine / Material / Universal / Fusion）——實測拿掉後程式一啟動就結束。
# 不放進去的（開發者才需要）：
#   原始碼、CMake／Ninja 產物（CMakeFiles、build.ninja、*_autogen）、.qt（Qt 部署用的 cmake）、qmltooling（QML 除錯器）、
#   cooltest.exe、各種 .log／.out、xterm/test.html、*.full.ttf（字型來源檔）、PDB、個人資料（accounts.json、cookies、avatars、urls.txt、credentials）。
param([string]$Version = 'dev')
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$build = Join-Path $root 'build-main'
$name = 'Cool-Desktop-win64'
$out = Join-Path $root "dist\$name"
$app = Join-Path $out 'app'
if (-not (Test-Path (Join-Path $build 'coolqml.exe'))) { throw "找不到 build-main\coolqml.exe，請先執行 rebuild.bat 與 deploy_main.bat" }
if (Test-Path $out) { Remove-Item $out -Recurse -Force }
New-Item -ItemType Directory -Force $app | Out-Null

# ── app/：執行檔與 Qt 執行階段（白名單）──
$runtimeFiles = 'coolqml.exe', 'QtWebEngineProcess.exe', 'Qt6*.dll', 'd3dcompiler_47.dll', 'dxcompiler.dll', 'dxil.dll', 'opengl32sw.dll', 'vc_redist.x64.exe'
foreach ($pat in $runtimeFiles) { Copy-Item (Join-Path $build $pat) $app -Force }
$runtimeDirs = 'conpty', 'generic', 'iconengines', 'imageformats', 'networkinformation', 'platforms', 'position', 'qml', 'resources', 'styles', 'tls', 'translations'
foreach ($d in $runtimeDirs) { if (Test-Path (Join-Path $build $d)) { Copy-Item (Join-Path $build $d) $app -Recurse -Force } }

# ── app 外：QML、CLI、xterm、字型（robocopy 排除個人資料與開發檔）──
function Copy-Clean($src, $dst, [string[]]$xd = @(), [string[]]$xf = @()) {
    $xdAll = @('__pycache__', '.git') + $xd
    $xfAll = @('*.pyc', '*.log', '*.out') + $xf
    robocopy $src $dst /E /NFL /NDL /NJH /NJS /NP /XD $xdAll /XF $xfAll | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "robocopy 失敗：$src ($LASTEXITCODE)" }
}
Copy-Clean (Join-Path $root 'qml') (Join-Path $out 'qml')
Copy-Clean (Join-Path $root 'cli') (Join-Path $out 'cli') @('cookies', 'avatars') @('accounts.json', 'urls.txt', 'link_kinds.json', 'credentials.json', 'colors.json', 'network.json', 'reports.json', 'settings.json', 'cli_settings.json', 'focus_log.json')
Copy-Clean (Join-Path $root 'xterm') (Join-Path $out 'xterm') @() @('test.html')
Copy-Clean (Join-Path $root 'assets') (Join-Path $out 'assets') @() @('*.full.ttf')   # *.full.ttf 是產生精簡字型的來源檔，執行時用不到
Copy-Item (Join-Path $root 'packaging\Start Cool Desktop.bat') $out -Force
Copy-Item (Join-Path $root 'setup.ps1') $out -Force
Copy-Item (Join-Path $root 'packaging\README-user.txt') (Join-Path $out '使用說明.txt') -Force
if (Test-Path (Join-Path $root 'LICENSE')) { Copy-Item (Join-Path $root 'LICENSE') $out -Force }
if (Test-Path (Join-Path $root 'THIRD_PARTY_NOTICES.md')) { Copy-Item (Join-Path $root 'THIRD_PARTY_NOTICES.md') $out -Force }

# ── 自我檢查：發佈資料夾裡不該出現的東西 ──
$bad = Get-ChildItem $out -Recurse -Force | Where-Object {
    $_.FullName -match '\\(CMakeFiles|\.qt|qmltooling|__pycache__|cookies|avatars)(\\|$)|_autogen|\\(accounts|credentials|urls)\.(json|txt)$|\.(pdb|ilk|obj|ninja|cmake|log|out|pyc|cpp)$|cooltest|test\.html|build\.ninja|\.full\.ttf$'
}
if ($bad) { $bad | ForEach-Object { Write-Host "不該出現：$($_.FullName)" -ForegroundColor Red }; throw '發佈資料夾含有開發或個人檔案' }

$zip = Join-Path $root "dist\$name-v$Version.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path $out -DestinationPath $zip -CompressionLevel Optimal
$files = (Get-ChildItem $out -Recurse -File).Count
$mb = [math]::Round(((Get-ChildItem $out -Recurse -File | Measure-Object Length -Sum).Sum) / 1MB)
"完成：$zip（$([math]::Round((Get-Item $zip).Length/1MB)) MB，解壓後 $mb MB，$files 個檔案）"
