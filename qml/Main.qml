import QtQuick
import QtQuick.Window
import Cool 1.0
import "components"
import "pages"
import "chrome"

Window {
    id: win
    width: 1366; height: 860; minimumWidth: 1060; minimumHeight: 640
    title: "cool · 學習工作台"
    color: M3.ground

    // ───────── 狀態 ─────────
    property int page: initialPage()                 // 一開始就是要看的那一頁，不會先建首頁再換過去
    property int lastPage: page
    property string settingsSection: ""
    property bool termOpen: false
    property bool launcherOpen: false
    property string toastText: ""
    property string toastShown: ""                   // 收起動畫期間仍要看得到剛才的字
    property string toastIcon: "check_circle"
    property int termHeight: 320
    property int termWidth: 520
    property bool locked: false
    property int lockAfter: 10
    property string unlockError: ""
    readonly property bool termSide: Backend.settings.terminalDock === "right"
    readonly property bool navLabels: Backend.settings.showNavLabels !== false
    readonly property bool navHoverOnly: Backend.settings.sidebarMode === "hover"
    readonly property bool statusOn: Backend.settings.showStatusBar !== false
    readonly property var nav: [
        { label: "工作台", icon: "space_dashboard" }, { label: "帳號", icon: "group" }, { label: "課程", icon: "menu_book" },
        { label: "報表", icon: "monitoring" }, { label: "網路", icon: "lan" }, { label: "瀏覽器", icon: "language" }, { label: "設定", icon: "tune" }
    ]
    readonly property int expiredCount: Backend.accounts.filter(function (a) { return a.cookie === "expired" }).length
    readonly property int runningCount: Backend.sessions.filter(function (s) { return s.status === "active" }).length
    readonly property string themeName: {
        for (var i = 0; i < Backend.themes.length; i++) if (Backend.themes[i].id === Backend.settings.themeId) return Backend.themes[i].name || Backend.themes[i].label || Backend.themes[i].id
        return "自訂配色"
    }
    property string clock: ""
    function readClock() { clock = Backend.settings.hour24 === false ? Qt.formatTime(new Date(), "hh:mm AP") : Qt.formatTime(new Date(), "hh:mm") }
    Timer { interval: 5000; running: true; repeat: true; triggeredOnStart: true; onTriggered: win.readClock() }
    Connections { target: Backend; function onSettingsChanged() { win.readClock() } }

    signal hiddenToTray()
    signal wantsAttention()                          // 視窗收著，但有東西非看不可（例如開出瀏覽器）

    // ───────── 動作 ─────────
    function go(i) { page = i; launcherOpen = false }
    function ask(i, what) {                          // 到某一頁並直接做一件事，例如打開新增表單
        go(i)
        var it = slots.itemAt(i).item
        if (it && it.act) it.act(what)
    }
    function toastWith(t, icon) { toastIcon = icon; toastText = t; toastShown = t; toastTimer.restart() }
    function toast(t) { toastWith(t, iconFor(t)) }
    // 圖示依訊息性質：出問題用警示、還在做用沙漏、要你先做別的用說明，真的做完才打勾
    function iconFor(t) {
        if (/失敗|失效|無法|找不到|不存在|錯誤|拒絕/.test(t)) return "error"
        if (/正在|請稍候|…$/.test(t)) return "hourglass_top"
        if (/成功/.test(t)) return "check_circle"
        return !/請|沒有|不|已經|已被/.test(t) && /已|完成$|有效$/.test(t) ? "check_circle" : "info"
    }
    function toggleDark() { Backend.setScheme(Backend.seed, Backend.variant, !Backend.dark, Backend.contrast) }
    function openTour() { tour.open() }
    property bool big: false                         // 收起來之前是不是放大的；show() 會把放大的視窗變回小的，所以自己記
    onVisibilityChanged: (now) => { if (now === Window.Maximized || now === Window.Windowed) big = now === Window.Maximized }
    function showFull() {                            // 從寵物或系統匣叫出完整視窗
        if (visibility === Window.Hidden || visibility === Window.Minimized) { if (big) showMaximized(); else showNormal() }
        raise(); requestActivate()
    }
    function unlockWith(text) {
        if (Backend.hasUnlockPassword() && !Backend.verifyUnlock(text)) { unlockError = "密碼不正確，請再試一次"; return false }
        locked = false; unlockError = ""
        Backend.resetIdle()
        toastWith("已解除鎖定", "lock_open")
        return true
    }
    function initialPage() {
        var s = Backend.settings
        if (s.restoreSession !== false && (s.lastPage || 0) > 0) return Math.min(6, Math.max(0, s.lastPage))
        return Math.max(0, Math.min(6, s.startPage || 0))
    }

    // ───────── 視窗大小：記得上次的位置；螢幕不夠高就直接放到最大 ─────────
    function place() {
        var s = Backend.settings, a = Shell.workArea(win)
        var keep = s.rememberWindow !== false && s.windowWidth > 0
        var w = Math.min(keep ? s.windowWidth : 1440, a.width - 24), h = Math.min(keep ? s.windowHeight : 900, a.height - 24)
        width = Math.max(minimumWidth, w); height = Math.max(minimumHeight, h)
        x = keep ? Math.max(a.x, Math.min(a.x + a.width - width, s.windowX)) : a.x + (a.width - width) / 2
        y = keep ? Math.max(a.y, Math.min(a.y + a.height - height, s.windowY)) : a.y + (a.height - height) / 2
        if (keep && s.windowMaximized !== undefined ? s.windowMaximized === true : a.height < 820) showMaximized()
        else show()
    }
    function keepPlace() {
        if (visibility === Window.Hidden || visibility === Window.Minimized) return
        Backend.updateSetting("windowMaximized", visibility === Window.Maximized)
        if (visibility === Window.Windowed) Backend.saveWindowGeometry(width, height, x, y)
    }

    Component.onCompleted: {
        M3.backdrop = back
        M3.overlay = overlay
        Shell.adopt(win, 62)
        page = page; lastPage = page                 // 之後只由導覽改變，不再跟著設定跑
        place()
        termOpen = Backend.settings.terminalAutoOpen === true
        if (Backend.settings.tourSeen !== true) tour.open()          // 第一次使用：自動打開使用導覽
    }
    onClosing: function (close) {
        keepPlace()
        if (Backend.settings.closeToTray !== false && Backend.trayAvailable) {
            close.accepted = false
            win.hide()
            win.hiddenToTray()
        } else Backend.quitApp()                     // 桌面寵物也算一個視窗，只關這一個的話程式會留著
    }
    readonly property color edgeColor: M3.mix(M3.ground, M3.ink, M3.dark ? 0.22 : 0.16)
    onEdgeColorChanged: Shell.tint(edgeColor, M3.dark)
    Connections { target: Shell; function onFramedChanged() { Shell.tint(win.edgeColor, M3.dark) } }

    // 內嵌終端：打開時若還沒有任何分頁，直接開一個真正的 shell（並自動執行 cool.py）
    onTermOpenChanged: if (termOpen && Backend.terminalCount === 0) Backend.startTerminal(Backend.defaultTerminal)
    function keepPage() { if (Backend.settings.restoreSession !== false && Backend.settings.lastPage !== page) Backend.updateSetting("lastPage", page) }
    Timer { id: pageTimer; interval: 900; onTriggered: win.keepPage() }          // 等換頁動畫跑完再寫檔
    Connections { target: Application; function onAboutToQuit() { win.keepPage(); win.keepPlace() } }      // 從系統匣結束時不會經過 onClosing
    onPageChanged: {
        pageTimer.restart()
        pool.shift = (page % 2) + page / 12
        Qt.callLater(function () { win.lastPage = win.page })
    }

    Connections {
        target: Updater
        function onToast(text) { win.toast(text) }
        function onUpdated(from, to) { news.show(to) }
        function onFound(v) { win.toastWith("有新版本 v" + v + "，到「設定、隱私與更新」就能更新", "system_update") }
    }
    Connections {
        target: Backend
        function onTerminalRequested() { win.termOpen = true }
        function onToast(text) { win.toast(text) }
        function onSessionOpened(sid, live) { if (live) win.go(4) }
        function onLockRequested(minutes) { win.lockAfter = minutes; win.unlockError = ""; win.locked = true }
    }

    Binding { target: M3; property: "dock"; value: win.termOpen && !win.termSide ? drawer.height + 8 : 0 }
    Shortcut { sequence: "F1"; enabled: !win.locked; onActivated: tour.open() }
    Shortcut { sequence: "Ctrl+K"; enabled: !win.locked; onActivated: win.launcherOpen = !win.launcherOpen }
    Shortcut { sequence: "Ctrl+`"; enabled: !win.locked; onActivated: win.termOpen = !win.termOpen }
    Shortcut { sequence: "Escape"; enabled: win.launcherOpen; onActivated: win.launcherOpen = false }
    Timer { id: toastTimer; interval: 2800; onTriggered: win.toastText = "" }
    // 程式開好之後在背景先編譯這些頁面，第一次點過去才不會頓一下（main.cpp 會讀）
    readonly property list<string> preload: ["pages/Dash.qml", "pages/Accounts.qml", "pages/Courses.qml", "pages/Reports.qml", "pages/Network.qml", "pages/Browser.qml", "pages/Settings.qml", "pages/settings/Appearance.qml"]

    // ───────── 內容層（玻璃會模糊這一層）─────────
    Item {
        id: back
        anchors.fill: parent
        GraphicsInfo.onApiChanged: M3.gpu = GraphicsInfo.api !== GraphicsInfo.Software && GraphicsInfo.api !== GraphicsInfo.OpenGL && GraphicsInfo.api !== GraphicsInfo.Vulkan
        Pool { id: pool; anchors.fill: parent; Behavior on shift { NumberAnimation { duration: M3.calm ? 0 : 900; easing.type: Easing.OutCubic } } }
        Item {
            id: stage
            width: parent.width - (win.termSide && win.termOpen ? drawer.width + 6 : 0); height: parent.height
            Behavior on width { NumberAnimation { duration: M3.dMed; easing.type: Easing.OutCubic } }
            Repeater {
                id: slots
                model: ["Dash", "Accounts", "Courses", "Reports", "Network", "Browser", "Settings"]
                delegate: Loader {
                    id: slot
                    required property var modelData
                    required property int index
                    property bool seen: false
                    readonly property bool current: win.page === index
                    property real enter: current ? 1 : 0
                    onCurrentChanged: if (current) { seen = true; from = index >= win.lastPage ? 1 : -1 }
                    property int from: 1
                    onLoaded: {
                        if (item.navigate) item.navigate.connect(win.go)
                        if (item.ask) item.ask.connect(win.ask)
                        if (item.notify) item.notify.connect(win.toast)
                        if (item.toastWith) item.toastWith.connect(win.toastWith)
                        if (item.openTerminal) item.openTerminal.connect(function () { win.termOpen = true })
                        if (item.host !== undefined) item.host = winHost
                    }
                    Component.onCompleted: if (current) seen = true
                    source: seen ? "pages/" + modelData + ".qml" : ""
                    width: stage.width; height: stage.height
                    // 進場：從導覽移動的方向滑進來；離開的頁面立刻淡掉，不會兩頁疊在一起
                    Behavior on enter { NumberAnimation { duration: slot.current ? M3.dLong : M3.dShort * 0.8; easing.type: Easing.OutCubic } }
                    opacity: enter
                    visible: enter > 0.01
                    x: current ? (1 - enter) * 46 * from : 0
                }
            }
        }
    }

    // 內嵌瀏覽器：有頭（/show）開出的 Edge / Chrome 視窗由這裡接管並排版，顯示在「瀏覽器」頁。
    // 這個元件一直存在，所以視窗一開出來就會被接管；不在瀏覽器頁、被遮罩蓋住時會先隱藏。
    WindowHost {
        id: winHost
        objectName: "winHost"
        managed: true                                // 排版、圓角與動畫在 pages/BrowserStage.qml
        readonly property int browserPage: 5
        x: M3.edge; y: M3.top + 50 + M3.gap
        width: stage.width - 2 * M3.edge
        height: win.height - y - M3.bottom
        active: win.page === browserPage && !launcher.visible && !news.visible && !win.locked && !tour.shown && !topBar.menuOpen
        property int lastCount: 0
        onCountChanged: {
            const added = count > lastCount
            lastCount = count
            if (added && win.page !== browserPage) { win.go(browserPage); win.toast("瀏覽器已放進「瀏覽器」頁") }
            if (added && !win.visible) win.wantsAttention()
        }
    }

    // ───────── 終端機面板 ─────────
    Item {
        id: drawer
        objectName: "termDrawer"
        width: win.termSide ? Math.max(360, Math.min(win.termWidth, parent.width - 700)) : parent.width - 28
        height: win.termSide ? parent.height - M3.top - 14 - (win.statusOn ? 36 : 0) : Math.max(260, Math.min(win.termHeight, parent.height * 0.72))
        property real v: win.termOpen ? 1 : 0
        Behavior on v { NumberAnimation { duration: win.termOpen ? M3.dLong : M3.dMed; easing.type: win.termOpen ? Easing.OutBack : Easing.InCubic; easing.overshoot: 0.6 } }
        x: win.termSide ? parent.width - (width + 14) * v + 40 * (1 - v) : 14
        y: win.termSide ? M3.top : parent.height - (height + (win.statusOn ? 48 : 14)) * v + 40 * (1 - v)
        visible: v > 0.001
        // 只在需要時才建立（含 Chromium / xterm）；沒有任何終端機時整個釋放，閒置記憶體明顯較低。
        // 以型別載入：用 asynchronous 或網址載入，會把約 1.3 秒的模組載入凍結挪到第一次打開終端機的那一刻。
        Loader {
            anchors.fill: parent
            active: win.termOpen || Backend.terminalCount > 0
            sourceComponent: TermDrawer {
                active: win.termOpen
                onClose: win.termOpen = false
                onResized: function (dy) {
                    if (win.termSide) win.termWidth = Math.max(360, Math.min(win.width - 700, win.termWidth + dy))
                    else win.termHeight = Math.max(260, Math.min(win.height - 190, win.termHeight + dy))
                }
            }
        }
    }

    // ───────── 浮在上面的外殼 ─────────
    StatusPill { win: win; visible: win.statusOn; x: Math.round((parent.width - width) / 2); y: parent.height - height - 9 }
    TopBar { id: topBar; win: win; anchors.fill: parent; capRoom: caption.width + 8 }

    // 對話框與指令面板都放在這一層
    Item { id: overlay; anchors.fill: parent; z: 100 }
    // 更新後第一次打開：列出這次改了什麼
    Dialog {
        id: news
        property var entry: ({})
        function show(v) {
            const e = Updater.log.find(function (x) { return x.version === v })
            if (!e) { win.toast("已更新到 v" + v); return }
            entry = e
            open()
        }
        parent: overlay
        title: "已更新到 v" + (entry.version || ""); subtitle: entry.title || ""; icon: "system_update"; preferredWidth: 640
        Flickable {
            width: parent.width; height: Math.min(contentHeight, win.height - 300); contentHeight: newsBody.height; clip: true
            boundsBehavior: Flickable.StopAtBounds
            Changes { id: newsBody; entry: news.entry }
        }
        Row {
            width: parent.width; spacing: 8
            Btn { text: "看以前的紀錄"; kind: "text"; onClicked: { news.close(); win.ask(6, "privacy") } }
            FillSpacer {}
            Btn { text: "知道了"; onClicked: news.close() }
        }
    }
    Launcher {
        id: launcher
        z: 150
        parent: win.contentItem
        shown: win.launcherOpen
        anchors.fill: parent
        onDismissed: win.launcherOpen = false
        onChosen: function (item) {
            win.launcherOpen = false
            if (item.kind === "page") win.go(item.value)
            else if (item.kind === "account") { Backend.select(item.value); win.go(1) }
            else if (item.kind === "course") { Backend.openUrl(item.value); win.go(2) }
            else if (item.kind === "setting") win.ask(6, item.value)
            else if (item.kind === "action") {
                if (item.value === "theme") win.toggleDark()
                else if (item.value === "terminal") win.termOpen = !win.termOpen
                else if (item.value === "export") { win.go(3); Backend.exportReport("txt") }
                else if (item.value === "refresh") { win.go(3); Backend.refreshReports() }
                else if (item.value === "addAccount") win.ask(1, "add")
                else if (item.value === "addCourse") win.ask(2, "add")
            }
        }
    }
    Tour {
        id: tour
        anchors.fill: parent
        z: 200
        onFinished: Backend.updateSetting("tourSeen", true)
        onGoPage: function (p) { win.go(p) }
    }
    LockScreen { win: win; anchors.fill: parent; z: 300 }
    Caption { id: caption; win: win; z: 400 }
}
