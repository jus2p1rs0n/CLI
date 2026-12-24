Cool Desktop (Qt / QML) - Windows 桌面工作台
=============================================

【使用方式】
  1. 雙擊「setup-app.bat」開桌面程式；只用命令列就雙擊「setup-cli.bat」。兩者都會自動把環境裝好。
  2. 第一次使用請到「帳號」頁新增帳號；內嵌終端機（右上角按鈕）可直接使用 cool.py。

【更新】
  有新版本時，應用程式（設定、隱私與更新，或寵物面板）和命令列（/update）都會提示，點一下就會下載、驗證、換檔並重新開啟，不用再重新下載解壓縮。
  每一版改了什麼：應用程式看「設定」的「隱私與更新」，命令列輸入 /changelog。
  帳號、密碼、Cookie 與設定不會被動到；更新失敗會自動還原。用 git 抓下來的專案請用 git pull。

【外觀】
  「設定、外觀、介面版本」可以在「水滴」（目前這一版）、「刊物」和「經典」之間切換，帳號、課程和設定都不會動到。
  萬一程式打不開，在這個資料夾按住 Shift 再按右鍵開終端機，執行： app\coolqml.exe --ui classic

【需要的環境】
  - Windows 10 / 11（64 位元）
  - Python 3.10 以上（沒裝的話，啟動腳本會自動安裝）
  - 第一次執行 cool.py 時，程式會檢查並提示安裝 Playwright 與瀏覽器；
    也可以先手動執行：  pip install playwright
  - 電腦需有 Microsoft Edge 或 Google Chrome（登入與開啟課程連結用）
  - 若啟動時提示缺少 VCRUNTIME / MSVCP DLL，請先執行 app\vc_redist.x64.exe

【資料存放位置】
  帳號、Cookie、設定都存在  %APPDATA%\cool
  帳號密碼與 Cookie 以 Windows DPAPI 加密，只有同一個 Windows 使用者能解密。
  這個發行包不含任何個人資料。

【檔案說明】
  app\    程式本體（Qt、WebEngine、ConPTY）
  cli\    cool.py 命令列工具（也可單獨使用：python cli\cool.py）
  qml\    介面原始檔（從磁碟載入，可直接修改）
  xterm\  內嵌終端機頁面
  assets\ 桌面寵物的圖

原始碼與完整說明： https://github.com/jus2p1rs0n/CLI
