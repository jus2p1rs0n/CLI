# Cool 一鍵安裝並啟動：檢查 Python → 沒有就安裝 → 裝 Python 套件 → 檢查瀏覽器 → 開啟程式。
# 由 setup.bat（原始碼下載）或 Start Cool Desktop.bat（發行版）呼叫。-DryRun：只檢查、列出會做的事，不安裝不啟動。
param([switch]$DryRun)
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

    $app = @((Join-Path $root 'app\coolqml.exe'), (Join-Path $root 'build-main\coolqml.exe')) | Where-Object { Test-Path $_ } | Select-Object -First 1
    if ($DryRun) { Say "[DryRun] 會開啟：$(if ($app) { $app } else { 'cli\cool.py（命令列版）' })" Yellow; exit 0 }
    if ($app) {
        Say '開啟 Cool Desktop…' Cyan
        Start-Process $app -WorkingDirectory (Split-Path $app)
        Start-Sleep 2
    } else {
        Say '這份是原始碼，沒有桌面程式的執行檔。先開命令列版；要桌面版請到' Yellow
        Say 'https://github.com/jus2p1rs0n/CLI/releases/latest 下載 zip。' Yellow
        Set-Location (Join-Path $root 'cli')
        & $py cool.py
    }
} catch {
    Say "失敗：$($_.Exception.Message)" Red
    exit 1
}
