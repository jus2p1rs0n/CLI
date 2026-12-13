Cool Desktop (Qt / QML) - Windows 桌面工作台
=============================================

【使用方式】
  1. 雙擊「Start Cool Desktop.bat」（或直接執行 app\coolqml.exe）。
  2. 第一次使用請到「帳號」頁新增帳號；內嵌終端機（左下角按鈕）可直接使用 cool.py。

【需要的環境】
  - Windows 10 / 11（64 位元）
  - Python 3.10 以上，且加入 PATH（https://www.python.org/downloads/）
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
  assets\ 圖示字型

原始碼與完整說明： https://github.com/b0933223169-coder/CLI
