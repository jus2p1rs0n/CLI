# 打包「給使用者的」發佈資料夾與 zip：只放執行時需要的東西（白名單），開發用的一律不放。
#   用法：powershell -ExecutionPolicy Bypass -File package.ps1 -Version 1.1.0
#   注意：不要拿掉 Qt Quick Controls 的其他樣式（Imagine / Material / Universal / Fusion）——實測拿掉後程式一啟動就結束。
# 不放進去的（開發者才需要）：
#   原始碼、CMake／Ninja 產物（CMakeFiles、build.ninja、*_autogen）、.qt（Qt 部署用的 cmake）、qmltooling（QML 除錯器）、
#   cooltest.exe、各種 .log／.out、xterm/test.html、*.full.ttf（字型來源檔）、PDB、個人資料（accounts.json、cookies、avatars、urls.txt、credentials）。
param([string]$Version = 'dev')
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$root = $PSScriptRoot
$build = Join-Path $root 'build-main'
$name = 'Cool-Desktop-win64'
$out = Join-Path $root "dist\$name"
$app = Join-Path $out 'app'
$verFile = (Select-String -Path (Join-Path $root 'cli\version.py') -Pattern 'VERSION\s*=\s*"([^"]+)"').Matches[0].Groups[1].Value
if ($Version -ne 'dev' -and $verFile -ne $Version) { throw "cli\version.py 是 $verFile，跟要打包的 $Version 不一致，請先改版本號（否則使用者更新後會一直提示有新版）" }
if (-not (Test-Path (Join-Path $build 'coolqml.exe'))) { throw "找不到 build-main\coolqml.exe，請先執行 dev\rebuild.cmd 與 dev\deploy_main.cmd" }
if (Test-Path $out) { Remove-Item $out -Recurse -Force }
New-Item -ItemType Directory -Force $app | Out-Null

# ── app/：執行檔與 Qt 執行階段（白名單）──
$runtimeFiles = 'coolqml.exe', 'QtWebEngineProcess.exe', 'Qt6*.dll', 'd3dcompiler_47.dll', 'dxcompiler.dll', 'dxil.dll', 'opengl32sw.dll', 'vc_redist.x64.exe'
foreach ($pat in $runtimeFiles) { Copy-Item (Join-Path $build $pat) $app -Force }
$runtimeDirs = 'conpty', 'generic', 'iconengines', 'imageformats', 'networkinformation', 'platforms', 'position', 'qml', 'resources', 'styles', 'tls', 'translations'
foreach ($d in $runtimeDirs) { if (Test-Path (Join-Path $build $d)) { Copy-Item (Join-Path $build $d) $app -Recurse -Force } }

# ── app 外：QML、CLI、xterm、字型 ──
# 只複製 git 追蹤中的檔案（白名單）：本機的密碼檔、帳號、Cookie、頭像、設定永遠進不了發行包。
$tracked = git -C $root -c core.quotepath=off ls-files -- qml cli xterm assets
if ($LASTEXITCODE -ne 0 -or -not $tracked) { throw '無法用 git 列出要打包的檔案' }
foreach ($rel in $tracked) {
    if ($rel -like '*.full.ttf' -or $rel -eq 'xterm/test.html') { continue }   # 字型來源檔與測試頁執行時用不到
    $dst = Join-Path $out $rel
    New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null
    Copy-Item -LiteralPath (Join-Path $root $rel) $dst
}
foreach ($f in 'setup-app.bat', 'setup-cli.bat', 'setup.ps1') { Copy-Item (Join-Path $root $f) $out -Force }
Copy-Item (Join-Path $root 'packaging\README-user.txt') (Join-Path $out '使用說明.txt') -Force
if (Test-Path (Join-Path $root 'LICENSE')) { Copy-Item (Join-Path $root 'LICENSE') $out -Force }
if (Test-Path (Join-Path $root 'THIRD_PARTY_NOTICES.md')) { Copy-Item (Join-Path $root 'THIRD_PARTY_NOTICES.md') $out -Force }

# 版本標記：應用程式內更新會用它確認「下載到的更新包」跟 Release 標的是同一版
[IO.File]::WriteAllText((Join-Path $out 'manifest.json'), (@{ version = $Version; qt = (Get-Item (Join-Path $app 'Qt6Core.dll')).VersionInfo.ProductVersion -replace '^(\d+\.\d+\.\d+).*', '$1' } | ConvertTo-Json -Compress), (New-Object Text.UTF8Encoding $false))

# ── 自我檢查：發佈資料夾裡不該出現的東西 ──
$bad = Get-ChildItem $out -Recurse -Force | Where-Object {
    $_.FullName -match '\\(CMakeFiles|\.qt|qmltooling|__pycache__|cookies|avatars|profiles)(\\|$)|_autogen|\\(accounts|credentials|urls|colors|link_kinds|cli_settings|focus_log|reports)\.(json|txt)$|\.cool_passwd$|\.(pdb|ilk|obj|ninja|cmake|log|out|pyc|cpp)$|cooltest|test\.html|build\.ninja|\.full\.ttf$'
}
if ($bad) { $bad | ForEach-Object { Write-Host "不該出現：$($_.FullName)" -ForegroundColor Red }; throw '發佈資料夾含有開發或個人檔案' }

$zip = Join-Path $root "dist\$name-v$Version.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path $out -DestinationPath $zip -CompressionLevel Optimal
# ── 小更新包：只含程式碼（cli、qml、xterm、執行檔），給應用程式內「一鍵更新」用，約幾 MB ──
#   完整包仍照舊提供給第一次安裝；Qt 函式庫有變時（很少）才需要使用者重新下載完整包。
$upStage = Join-Path $root "dist\_update-stage"
if (Test-Path $upStage) { Remove-Item $upStage -Recurse -Force }
New-Item -ItemType Directory -Force (Join-Path $upStage 'app') | Out-Null
foreach ($d in 'cli', 'qml', 'xterm') { Copy-Item (Join-Path $out $d) (Join-Path $upStage $d) -Recurse }
Copy-Item (Join-Path $app 'coolqml.exe') (Join-Path $upStage 'app') -Force
Copy-Item (Join-Path $out 'manifest.json') $upStage -Force
$upZip = Join-Path $root "dist\Cool-Desktop-update-v$Version.zip"
if (Test-Path $upZip) { Remove-Item $upZip -Force }
Compress-Archive -Path (Join-Path $upStage '*') -DestinationPath $upZip -CompressionLevel Optimal
Remove-Item $upStage -Recurse -Force
foreach ($z in $zip, $upZip) { $h = (Get-FileHash $z -Algorithm SHA256).Hash.ToLower(); "$h  $(Split-Path $z -Leaf)" | Set-Content "$z.sha256" -Encoding ascii }
"小更新包：$upZip（$([math]::Round((Get-Item $upZip).Length/1MB, 1)) MB）；兩個 zip 旁邊都附了 .sha256"
$files = (Get-ChildItem $out -Recurse -File).Count
$mb = [math]::Round(((Get-ChildItem $out -Recurse -File | Measure-Object Length -Sum).Sum) / 1MB)
"完成：$zip（$([math]::Round((Get-Item $zip).Length/1MB)) MB，解壓後 $mb MB，$files 個檔案）"
