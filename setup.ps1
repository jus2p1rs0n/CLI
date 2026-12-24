# Cool 一鍵安裝並啟動。兩個入口：
#   setup-cli.bat → -Mode cli：Python（沒有就安裝）→ Python 套件 → 瀏覽器 → 開啟命令列版 cool.py
#   setup-app.bat → -Mode app：同上的環境，再補齊桌面程式的執行環境（第一次會下載、缺 VC++ 執行階段就安裝）→ 開啟 coolqml.exe
# -DryRun：只檢查、列出會做的事，不安裝、不下載、不啟動。
param([ValidateSet('cli', 'app')][string]$Mode = 'cli', [switch]$DryRun)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch {}
$PyUrl = 'https://www.python.org/ftp/python/3.12.10/python-3.12.10-amd64.exe'

function Say($t, $c = 'Gray') { Write-Host $t -ForegroundColor $c }

# 回傳可用的 python.exe 完整路徑（3.10 以上）。Microsoft Store 的假 python 執行不了，會被自然排除。
function Find-Python {
    if ($env:COOL_SETUP_SIMULATE_NO_PYTHON) { return $null }      # 測試用：假裝沒裝
    $cands = @()
    foreach ($n in 'py', 'python', 'python3') {
        $c = Get-Command $n -ErrorAction SilentlyContinue
        if ($c) { $cands += $c.Source }
    }
    $cands += Get-ChildItem "$env:LOCALAPPDATA\Programs\Python\Python3*\python.exe", "$env:ProgramFiles\Python3*\python.exe" -ErrorAction SilentlyContinue | ForEach-Object FullName
    foreach ($exe in $cands) {
        try {
            $old = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
            $out = & $exe -c "import sys; print(sys.executable if sys.version_info >= (3, 10) else '')" 2>$null
            $ErrorActionPreference = $old
            if ($LASTEXITCODE -eq 0 -and $out -and (Test-Path "$out")) { return "$out" }
        } catch { $ErrorActionPreference = 'Stop' }
    }
    return $null
}

# 桌面程式（app\coolqml.exe）、介面和命令列都在這份下載裡，永遠是最新的。
# 只有 Qt 執行環境太大放不進來（單檔超過 GitHub 的 100 MB 上限），第一次從 v1.0.0 發行版補進 app\；已經有的檔案不會被蓋掉。
$RuntimeUrl = 'https://github.com/jus2p1rs0n/CLI/releases/download/v1.0.0/Cool-Desktop-win64-v1.0.0.zip'
$RuntimeSha = '0C077C4D564DC90B98DACC112BF0793743CE8287B1E7E7E5D3329CEF20600B7C'
function Test-Runtime($dir) { (Test-Path (Join-Path $dir 'Qt6Core.dll')) -and (Test-Path (Join-Path $dir 'Qt6WebEngineCore.dll')) }
function Copy-Runtime($from, $to) {
    # /XC /XN /XO：目的地已經有的檔案一律保留。Qt6Core.dll 最後才放，中途斷掉的話下次會重來
    robocopy $from $to /E /XC /XN /XO /XF coolqml.exe Qt6Core.dll /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8) { throw "複製執行環境失敗（robocopy $LASTEXITCODE），請確認磁碟空間後再執行一次。" }
    Copy-Item (Join-Path $from 'Qt6Core.dll') $to -Force
}
function Get-Runtime($app) {
    $old = Join-Path $root 'desktop\app'                       # 之前的安裝方式留下的，直接拿來用，不必重新下載
    if (Test-Runtime $old) { Say '沿用之前下載的執行環境…' Cyan; Copy-Runtime $old $app; return }
    $zip = $env:COOL_SETUP_APP_ZIP                             # 測試用：改用本機的發行 zip
    $tmp = Join-Path $env:TEMP ('cool-app-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Force $tmp | Out-Null
    try {
        if (-not $zip) {
            [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
            $ProgressPreference = 'SilentlyContinue'
            Say '第一次使用，下載執行環境（約 168 MB，只需要一次），請稍候…' Cyan
            $zip = Join-Path $tmp 'runtime.zip'
            Invoke-WebRequest -Uri $RuntimeUrl -OutFile $zip -UseBasicParsing
        }
        $fs = [IO.File]::OpenRead($zip)                          # 不用 Get-FileHash：從 PowerShell 7 呼叫時會找不到
        try { $sha = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash($fs)) -replace '-' } finally { $fs.Dispose() }
        if ($sha -ne $RuntimeSha) { throw '下載的檔案雜湊值不符，請再執行一次。' }
        Say '解壓縮中…' Cyan
        Add-Type -AssemblyName System.IO.Compression.FileSystem      # 不用 Expand-Archive：從 PowerShell 7 呼叫時會載到不相容的模組
        [IO.Compression.ZipFile]::ExtractToDirectory($zip, (Join-Path $tmp 'x'))
        $core = Get-ChildItem (Join-Path $tmp 'x') -Recurse -Filter Qt6Core.dll | Select-Object -First 1
        if (-not $core) { throw 'zip 裡找不到執行環境。' }
        Copy-Runtime $core.Directory.FullName $app
    } finally { Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue }
}

# exe 需要 Microsoft Visual C++ 執行階段（14.3x 以上）
function Install-VcRuntime($appDir) {
    $k = Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64' -ErrorAction SilentlyContinue
    if ($k -and $k.Installed -eq 1 -and $k.Major -ge 14 -and $k.Minor -ge 30 -and -not $env:COOL_SETUP_SIMULATE_NO_VC) { Say 'VC++ 執行階段：已安裝' Green; return }
    $redist = Join-Path $appDir 'vc_redist.x64.exe'
    if ($DryRun) { Say "[DryRun] 會安裝 VC++ 執行階段：$redist" Yellow; return }
    if (-not (Test-Path $redist)) { Say '缺少 VC++ 執行階段，請到 https://aka.ms/vs/17/release/vc_redist.x64.exe 安裝。' Yellow; return }
    Say '安裝 VC++ 執行階段（Windows 會跳出確認視窗，請按「是」）…' Cyan
    $p = Start-Process $redist -ArgumentList '/install', '/passive', '/norestart' -Verb RunAs -Wait -PassThru
    if ($p.ExitCode -notin 0, 1638, 3010) { throw "VC++ 執行階段安裝失敗（代碼 $($p.ExitCode)）。" }
}

function Install-Python {
    if ($DryRun) { Say "[DryRun] 會安裝 Python（先試 winget，失敗再從 python.org 下載 $PyUrl）" Yellow; return }
    if (Get-Command winget -ErrorAction SilentlyContinue) {
        Say '用 winget 安裝 Python 3.12（只裝給目前使用者）…' Cyan
        winget install --id Python.Python.3.12 -e --scope user --silent --accept-package-agreements --accept-source-agreements
        if (Find-Python) { return }
        Say 'winget 沒有裝成功，改從 python.org 下載。' Yellow
    }
    $exe = Join-Path $env:TEMP 'python-3.12.10-amd64.exe'
    Say '從 python.org 下載 Python 安裝程式（約 26 MB）…' Cyan
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $ProgressPreference = 'SilentlyContinue'
    Invoke-WebRequest -Uri $PyUrl -OutFile $exe -UseBasicParsing
    $sig = Get-AuthenticodeSignature $exe
    if ($sig.Status -ne 'Valid' -or $sig.SignerCertificate.Subject -notmatch 'Python Software Foundation') {
        Remove-Item $exe -Force; throw '下載到的安裝程式簽章不對，已刪除。請手動到 https://www.python.org/downloads/ 安裝。'
    }
    Say '安裝中，請稍候…' Cyan
    Start-Process $exe -ArgumentList '/quiet', 'InstallAllUsers=0', 'PrependPath=1', 'Include_launcher=1' -Wait
    Remove-Item $exe -Force -ErrorAction SilentlyContinue
}

try {
    Say '=== Cool 環境檢查 ===' White
    $py = Find-Python
    if (-not $py) {
        Say '沒有找到 Python 3.10 以上，現在安裝。' Yellow
        Install-Python
        $py = Find-Python
        if (-not $py -and -not $DryRun) { throw 'Python 安裝後仍找不到。請重新開機後再執行一次，或手動到 https://www.python.org/downloads/ 安裝（勾選 Add to PATH）。' }
    }
    if ($py) {
        Say "Python：$py" Green
        # 剛裝好時目前視窗的 PATH 還是舊的，這裡補上，等一下開的程式才找得到
        $dir = Split-Path $py
        $env:Path = "$dir;$dir\Scripts;$env:Path"
    }

    $req = Join-Path $root 'cli\requirements.txt'
    if (-not (Test-Path $req)) { throw "找不到 $req，請把整個壓縮檔解開後再執行。" }
    $have = $false
    if ($py) { $old = $ErrorActionPreference; $ErrorActionPreference = 'Continue'; & $py -c "import playwright" 2>$null; $have = $LASTEXITCODE -eq 0; $ErrorActionPreference = $old }
    if ($have) { Say 'Python 套件：已安裝' Green }
    elseif ($DryRun) { Say '[DryRun] 會執行 pip install -r cli\requirements.txt' Yellow }
    else {
        Say '安裝 Python 套件（playwright）…' Cyan
        & $py -m pip install --disable-pip-version-check -r $req
        if ($LASTEXITCODE -ne 0) { throw '套件安裝失敗，請確認網路連線後再執行一次。' }
    }

    $browsers = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe",
                "$env:ProgramFiles\Google\Chrome\Application\chrome.exe", "${env:ProgramFiles(x86)}\Google\Chrome\Application\chrome.exe", "$env:LOCALAPPDATA\Google\Chrome\Application\chrome.exe"
    if ($browsers | Where-Object { Test-Path $_ }) { Say '瀏覽器：已安裝（Edge 或 Chrome）' Green }
    else { Say '找不到 Edge 或 Chrome，登入功能需要其中一個：https://www.google.com/chrome/' Yellow }

    if ($Mode -eq 'cli') {
        if ($DryRun) {
            if (-not (Test-Path (Join-Path $root 'cli\.story_seen'))) { Say '[DryRun] 第一次使用：會先播放 cool.py /story' Yellow }
            Say '[DryRun] 會開啟：cli\cool.py（命令列版）' Yellow; exit 0
        }
        Set-Location (Join-Path $root 'cli')
        $seen = Join-Path $root 'cli\.story_seen'
        if (-not (Test-Path $seen)) {                          # 第一次使用：先播 /story 認識一下
            Say '第一次使用，先帶你看一遍介紹（/story）。左右鍵翻頁，按 Q 離開就進入命令列。' Cyan
            Start-Sleep 3
            & $py cool.py /story
            if ($LASTEXITCODE -eq 0) { Set-Content $seen (Get-Date -Format s) }
        }
        & $py cool.py
        exit 0
    }

    $dev = Join-Path $root 'build-main\coolqml.exe'            # 開發者自己編譯的
    $app = if (Test-Path $dev) { $dev } else { Join-Path $root 'app\coolqml.exe' }
    if (-not (Test-Path $app)) { throw "找不到 $app，請重新下載並把整個壓縮檔解開後再執行。" }
    if (-not (Test-Runtime (Split-Path $app))) {
        if ($DryRun) { Say '[DryRun] 會下載執行環境到 app\' Yellow }
        else { Get-Runtime (Split-Path $app) }
    }
    Install-VcRuntime (Split-Path $app)
    if ($DryRun) { Say "[DryRun] 會開啟：$app" Yellow; exit 0 }
    Say '開啟 Cool Desktop…' Cyan
    Start-Process $app -WorkingDirectory (Split-Path $app)
    Start-Sleep 2
} catch {
    Say "失敗：$($_.Exception.Message)" Red
    exit 1
}
