import QtQuick
import QtQuick.Window
import QtQuick.Controls
import Cool 1.0
import "components"
import "pages"

Window {
    id: win
    width: 1440; height: 900; minimumWidth: 1060; minimumHeight: 700
    visible: true
    title: "cool · 學習工作台"
    color: M3.c.surface
    Behavior on color { ColorAnimation { duration: M3.dLong } }

    // 啟動頁面只在啟動時決定一次（不能做成綁定：換頁會寫入 lastPage → 設定變動 → 綁定重算，形成迴圈）
    property int page: 0
    function initialPage() {
        var s = Backend.settings
        if (s.restoreSession !== false && (s.lastPage || 0) > 0)
            return Math.min(6, Math.max(0, s.lastPage))
        return Math.max(0, Math.min(6, s.startPage || 0))
    }
    property string settingsSection: ""
    property bool termOpen: Backend.settings.terminalAutoOpen === true
    property bool launcherOpen: false
    property string toastText: ""
    property string toastIcon: "check_circle"
    property int termHeight: 340
    property int termWidth: 520
    readonly property bool termSide: Backend.settings.terminalDock === "right"

    // 內嵌終端：抽屜打開時若還沒有任何分頁，直接在裡面開一個真正的 shell（並自動執行 cool.py）
    onTermOpenChanged: if (termOpen && Backend.terminalCount === 0) Backend.startTerminal(Backend.defaultTerminal)
    Component.onCompleted: {
        if (Backend.settings.tourSeen !== true) tour.open()          // 第一次使用：自動打開使用導覽
        page = initialPage()
        if (termOpen && Backend.terminalCount === 0) Backend.startTerminal(Backend.defaultTerminal)
    }
    Connections {
        target: Backend
        function onTerminalRequested() { win.termOpen = true }
    }

    // 導覽列在上方。設定頁的「側邊欄」兩個選項沿用：顯示導覽文字、或只在滑過時顯示文字
    readonly property bool navLabels: Backend.settings.showNavLabels !== false
    readonly property bool navHoverOnly: Backend.settings.sidebarMode === "hover"

    onPageChanged: if (Backend.settings.restoreSession !== false) Backend.updateSetting("lastPage", page)

    readonly property var nav: [
        { label: "工作台", icon: "space_dashboard", sub: "今天的學習狀態、12 個月趨勢與最近活動" },
        { label: "帳號", icon: "group", sub: "管理 Cool English 帳號、Cookie 與登入方式" },
        { label: "課程", icon: "menu_book", sub: "整理課程網址，用指定帳號開啟" },
        { label: "報表", icon: "monitoring", sub: "每月學習時間、門檻與匯出" },
        { label: "網路", icon: "lan", sub: "本程式實際發出的請求、事件與原始數據" },
        { label: "瀏覽器", icon: "language", sub: "有頭（/show）開出的瀏覽器視窗，由本程式接管與排版" },
        { label: "設定", icon: "tune", sub: "外觀、終端、工作區、報表、隱私" }
    ]
    readonly property int expiredCount: {
        var n = 0
        for (var i = 0; i < Backend.accounts.length; i++)
            if (Backend.accounts[i].cookie === "expired") n++
        return n
    }
    readonly property int runningCount: {
        var n = 0
        for (var i = 0; i < Backend.sessions.length; i++)
            if (Backend.sessions[i].status === "active") n++
        return n
    }

    onClosing: function (close) {
        Backend.saveWindowGeometry(width, height, x, y)
        if (Backend.settings.closeToTray !== false && Backend.trayAvailable) {
            close.accepted = false
            win.hide()
            win.hiddenToTray()
        } else Backend.quitApp()                     // 桌面寵物也算一個視窗，只關這一個的話程式會留著
    }
    signal hiddenToTray()
    signal wantsAttention()          // 視窗收著，但有東西非看不可（例如開出瀏覽器）

    // 從寵物或系統匣叫出完整視窗
    function showFull() {
        if (visibility === Window.Minimized) showNormal()
        show(); raise(); requestActivate()
    }
    function openTour() { tour.open() }

    // 閒置自動鎖定
    property bool locked: false
    property int lockAfter: 10
    property string unlockError: ""

    function unlockNow() {
        if (Backend.hasUnlockPassword() && !Backend.verifyUnlock(unlockField.text)) {
            win.unlockError = "密碼不正確，請再試一次"
            unlockField.text = ""
            unlockField.forceInput()
            return
        }
        win.locked = false
        win.unlockError = ""
        unlockField.text = ""
        Backend.resetIdle()
        win.toast("已解除鎖定")
    }

    Connections {
        target: Updater
        function onToast(text) { win.toastWith(text, text.indexOf("失敗") >= 0 ? "error" : "check_circle") }
        function onFound(v) { win.toastWith("有新版本 v" + v + "，到「設定 → 隱私與安全」即可更新", "system_update") }
    }

    Connections {
        target: Backend
        function onToast(text) {
            // 圖示依訊息性質：進行中（…）用沙漏、失敗類用警示，其餘才是打勾——避免「還在登入」看起來像「已完成」
            var icon = "check_circle"
            if (text.indexOf("…") >= 0 || text.indexOf("...") >= 0) icon = "hourglass_top"
            else if (/失敗|無法|找不到|錯誤|沒有取得|不可|請先/.test(text)) icon = "error"
            win.toastWith(text, icon)
        }
        function onSessionOpened(sid, live) { if (live) win.go(4) }
        function onLockRequested(minutes) {
            win.lockAfter = minutes
            win.unlockError = ""
            win.locked = true
        }
    }

    function go(i) { page = i; launcherOpen = false }
    function toast(t) { toastText = t; toastTimer.restart() }
    function toastWith(t, icon) { toastIcon = icon; toast(t) }

    FontLoader { source: "../../fonts/MaterialSymbolsRounded.ttf" }
    Shortcut { sequence: "F1"; enabled: !win.locked; onActivated: tour.open() }
    Shortcut { sequence: "Ctrl+K"; onActivated: win.launcherOpen = !win.launcherOpen }
    Shortcut { sequence: "Ctrl+`"; onActivated: win.termOpen = !win.termOpen }
    Shortcut { sequence: "Escape"; enabled: win.launcherOpen; onActivated: { win.launcherOpen = false } }
    Timer { id: toastTimer; interval: 2800; onTriggered: win.toastText = "" }

    // ───────── 上方導覽（刊物刊頭）─────────
    Item {
        id: masthead
        x: 0; y: 0; width: parent.width; height: 64
        z: 3

        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 2; color: M3.ink }

        Text {
            id: brand
            x: 28; anchors.verticalCenter: parent.verticalCenter
            text: "COOL<font color='" + M3.accent + "'>.</font>"; textFormat: Text.StyledText
            color: M3.ink; font.family: "Segoe UI"; font.weight: Font.Black; font.pixelSize: 24
            MouseArea { anchors.fill: parent; anchors.margins: -8; cursorShape: Qt.PointingHandCursor; onClicked: win.launcherOpen = !win.launcherOpen }
        }

        Row {
            id: tabs
            x: brand.x + brand.width + 28
            height: parent.height
            Repeater {
                model: win.nav.length
                delegate: Item {
                    id: tab
                    readonly property bool on: win.page === index
                    readonly property bool showText: win.navLabels && (!win.navHoverOnly || on || tabHit.containsMouse)
                    width: tabRow.width + (win.width < 1240 ? 16 : 28); height: tabs.height
                    Behavior on width { NumberAnimation { duration: M3.dMed; easing.type: Easing.OutExpo } }
                    Row {
                        id: tabRow
                        anchors.centerIn: parent; spacing: 6
                        Icon {
                            visible: !tab.showText || win.width >= 1360
                            anchors.verticalCenter: parent.verticalCenter
                            name: win.nav[index].icon; size: 18; fill: tab.on ? 1 : 0
                            color: tab.on ? M3.ink : M3.dim
                        }
                        Text {
                            visible: tab.showText
                            anchors.verticalCenter: parent.verticalCenter
                            text: win.nav[index].label
                            color: tab.on || tabHit.containsMouse ? M3.ink : M3.dim
                            font.pixelSize: M3.tBody; font.weight: tab.on ? Font.Bold : Font.Normal
                        }
                    }
                    Rectangle {
                        visible: (index === 1 && win.expiredCount > 0) || (index === 4 && win.runningCount > 0)
                        x: parent.width - 10; y: 18; width: 7; height: 7; radius: 4
                        color: index === 1 ? M3.c.error : M3.c.success
                    }
                    Rectangle {
                        anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter
                        height: 4; color: M3.accent
                        width: tab.on ? tabRow.width + 8 : (tabHit.containsMouse ? 16 : 0)
                        Behavior on width { NumberAnimation { duration: M3.dLong; easing.type: Easing.OutExpo } }
                    }
                    MouseArea { id: tabHit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: win.go(index) }
                    ToolTip.visible: tabHit.containsMouse && !tab.showText
                    ToolTip.text: win.nav[index].label
                }
            }
        }

        Row {
            id: tools
            anchors.right: parent.right; anchors.rightMargin: 20
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            Rectangle {
                readonly property bool wide: win.width >= 1380
                width: wide ? 200 : 36; height: 36; color: "transparent"; radius: M3.rXs
                anchors.verticalCenter: parent.verticalCenter
                Rectangle { visible: parent.wide; anchors.bottom: parent.bottom; width: parent.width - 8; height: 1; color: M3.rule }
                Icon { x: 8; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 19; color: M3.ink }
                Text { visible: parent.wide; x: 36; anchors.verticalCenter: parent.verticalCenter; text: "搜尋…"; color: M3.dim; font.pixelSize: M3.tLabel }
                Text { visible: parent.wide; anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter; text: "Ctrl K"; color: M3.dim; font.family: M3.display; font.pixelSize: 11 }
                StateLayer { anchors.fill: parent; radius: M3.rXs; onClicked: win.launcherOpen = true }
            }
            IconBtn { icon: "help"; tip: "使用導覽（F1）"; size: 36; onClicked: tour.open() }
            IconBtn { icon: "refresh"; tip: "重新讀取 accounts.json"; size: 36; onClicked: Backend.refresh() }
            IconBtn {
                icon: "notifications"; tip: win.expiredCount > 0 ? win.expiredCount + " 個帳號需要重新登入" : "沒有通知"
                size: 36; active: win.expiredCount > 0; danger: win.expiredCount > 0
                onClicked: { win.go(1); if (win.expiredCount > 0) win.toast(win.expiredCount + " 個帳號的 Cookie 已過期") }
            }
            IconBtn { icon: "terminal"; tip: "終端機（Ctrl `）"; size: 36; active: win.termOpen; onClicked: win.termOpen = !win.termOpen }
            IconBtn { icon: Backend.dark ? "dark_mode" : "light_mode"; tip: "切換深淺色"; size: 36; onClicked: Backend.setScheme(Backend.seed, Backend.variant, !Backend.dark, Backend.contrast) }
            Item { width: 8; height: 1 }
            Rectangle {
                id: acctChip
                anchors.verticalCenter: parent.verticalCenter
                width: win.width >= 1240 ? 160 : 58; height: 38; color: "transparent"; radius: M3.rXs
                border.width: 1.5; border.color: M3.ink
                Row {
                    anchors.centerIn: parent; spacing: 8
                    AvatarView {
                        width: 24; height: 24; radius: 12
                        source: Backend.accounts.length > 0 && Backend.accounts[Backend.selected]
                                ? Backend.accounts[Backend.selected].avatar : ""
                        name: Backend.accounts.length > 0 && Backend.accounts[Backend.selected]
                              ? Backend.accounts[Backend.selected].name : "?"
                        tint: M3.c.secondaryContainer
                        onTint: M3.c.onSecondaryContainer
                    }
                    Text {
                        visible: acctChip.width > 100
                        anchors.verticalCenter: parent.verticalCenter
                        text: Backend.accounts.length > 0 && Backend.accounts[Backend.selected] ? Backend.accounts[Backend.selected].name : "未選擇"
                        color: M3.ink; font.pixelSize: M3.tLabel; font.weight: Font.Medium
                        width: 80; elide: Text.ElideRight
                    }
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: acctMenu.opened ? "expand_less" : "expand_more"; size: 16; color: M3.ink
                    }
                }
                StateLayer { anchors.fill: parent; radius: M3.rXs; onClicked: { if (acctMenu.opened) acctMenu.close(); else acctMenu.open() } }

                    // 帳號切換選單：不用特地跑到帳號頁
                    Popup {
                        id: acctMenu
                        objectName: "acctMenu"
                        parent: acctChip
                        x: acctChip.width - width
                        y: acctChip.height + 8
                        width: 320
                        padding: 8
                        modal: false
                        focus: true
                        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
                        enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: M3.dShort } }
                        background: Rectangle {
                            color: M3.paper
                            border.width: 2; border.color: M3.ink
                        }
                        contentItem: Column {
                            spacing: 2
                            Text {
                                x: 8; width: parent.width - 16; height: 24
                                text: "切換帳號"; color: M3.c.onSurfaceVariant
                                font.pixelSize: 10; font.weight: Font.Bold; font.letterSpacing: 1
                                verticalAlignment: Text.AlignVCenter
                            }
                            Text {
                                visible: Backend.accounts.length === 0
                                x: 8; width: parent.width - 16; height: 44
                                text: "尚未連結帳號"; color: M3.c.onSurfaceVariant; font.pixelSize: M3.tLabel
                                verticalAlignment: Text.AlignVCenter
                            }
                            Repeater {
                                model: Backend.accounts
                                delegate: Rectangle {
                                    width: parent.width; height: 52; radius: M3.rXs
                                    color: Backend.selected === index ? M3.c.secondaryContainer
                                         : (rowArea.containsMouse ? M3.c.surfaceContainerHighest : "transparent")
                                    AvatarView {
                                        x: 8; width: 34; height: 34; radius: 17
                                        anchors.verticalCenter: parent.verticalCenter
                                        source: modelData.avatar; name: modelData.name
                                        tint: M3.c.surfaceContainerHighest; onTint: M3.c.onSurfaceVariant
                                    }
                                    Column {
                                        x: 52; anchors.verticalCenter: parent.verticalCenter
                                        width: parent.width - 52 - 52; spacing: 1
                                        Text {
                                            text: modelData.name; width: parent.width; elide: Text.ElideRight
                                            color: Backend.selected === index ? M3.c.onSecondaryContainer : M3.c.onSurface
                                            font.pixelSize: M3.tBody; font.weight: Font.Medium
                                        }
                                        Text {
                                            text: modelData.email; width: parent.width; elide: Text.ElideRight
                                            color: M3.c.onSurfaceVariant; font.pixelSize: M3.tMicro
                                        }
                                    }
                                    Rectangle {
                                        anchors.right: parent.right; anchors.rightMargin: 38
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 8; height: 8; radius: 4
                                        color: modelData.cookie === "valid" ? M3.c.success : modelData.cookie === "expired" ? M3.c.error : M3.c.warning
                                    }
                                    Icon {
                                        visible: Backend.selected === index
                                        anchors.right: parent.right; anchors.rightMargin: 10
                                        anchors.verticalCenter: parent.verticalCenter
                                        name: "check"; size: 18; color: M3.c.onSecondaryContainer
                                    }
                                    MouseArea {
                                        id: rowArea
                                        anchors.fill: parent; hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: { Backend.select(index); acctMenu.close() }
                                    }
                                }
                            }
                            Rectangle { width: parent.width; height: 1; color: M3.alpha(M3.c.outlineVariant, 0.5) }
                            Rectangle {
                                width: parent.width; height: 40; radius: M3.rXs
                                color: manageArea.containsMouse ? M3.c.surfaceContainerHighest : "transparent"
                                Row {
                                    x: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 10
                                    Icon { name: "manage_accounts"; size: 18; color: M3.c.primary; anchors.verticalCenter: parent.verticalCenter }
                                    Text { text: "管理帳號／新增帳號"; color: M3.c.primary; font.pixelSize: M3.tLabel; font.weight: Font.Medium; anchors.verticalCenter: parent.verticalCenter }
                                }
                                MouseArea {
                                    id: manageArea
                                    anchors.fill: parent; hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: { acctMenu.close(); win.go(1) }
                                }
                            }
                        }
                    }
                }
        }
    }

    // ───────── 內容「版面」─────────
    Item {
        id: screen
        x: 0; y: masthead.height; width: parent.width; height: parent.height - masthead.height
        clip: true

        // 內頁的大標題；首頁自己有大字版面，不重複
        Item {
            id: top
            x: 28; width: parent.width - 56
            height: win.page === 0 ? 0 : 76
            visible: win.page !== 0
            Text {
                id: pageTitle
                anchors.verticalCenter: parent.verticalCenter
                text: win.nav[win.page].label; color: M3.ink
                font.pixelSize: 40; font.weight: Font.Black
                transform: Translate { id: titleShift }
                NumberAnimation { id: titleIn; target: titleShift; property: "x"; from: -18; to: 0; duration: M3.dLong; easing.type: Easing.OutExpo }
                onTextChanged: titleIn.restart()
            }
            Text {
                anchors.left: pageTitle.right; anchors.leftMargin: 18
                anchors.baseline: pageTitle.baseline
                text: win.nav[win.page].sub; color: M3.dim; font.pixelSize: M3.tLabel
            }
            Rectangle {
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                visible: win.page === 4 && win.runningCount > 0
                height: 24; width: runLbl.implicitWidth + 16; radius: M3.rXs
                color: M3.accent
                Text { id: runLbl; anchors.centerIn: parent; text: win.runningCount + " 執行中"; color: M3.onAccent; font.pixelSize: M3.tMicro; font.weight: Font.Bold }
            }
        }

        // 頁面舞台
        Item {
            id: stage
            x: 0; y: top.height
            width: parent.width - (win.termSide && win.termOpen ? drawer.width + 12 : 0)
            Behavior on width { NumberAnimation { duration: M3.dMed; easing.type: Easing.BezierSpline; easing.bezierCurve: M3.standard } }
            height: parent.height - top.height - (Backend.settings.showStatusBar !== false ? 30 : 0)
            Repeater {
                model: ["pages/Dash.qml", "pages/Accounts.qml", "pages/Courses.qml", "pages/Reports.qml", "pages/Network.qml", "pages/Browser.qml", "pages/Settings.qml"]
                delegate: Loader {
                    property bool seen: false
                    readonly property bool current: win.page === index
                    onCurrentChanged: if (current) seen = true
                    onLoaded: {
                        if (item.navigate) item.navigate.connect(win.go)
                        if (item.notify) item.notify.connect(win.toast)
                        if (item.toastWith) item.toastWith.connect(win.toastWith)
                        if (item.openTerminal) item.openTerminal.connect(function () { win.termOpen = true })
                        if (item.host !== undefined) item.host = winHost
                    }
                    Component.onCompleted: if (current) seen = true
                    source: seen ? modelData : ""
                    width: stage.width; height: stage.height
                    opacity: current ? 1 : 0
                    visible: opacity > 0.01
                    y: current ? 0 : 22
                    Behavior on opacity { NumberAnimation { duration: M3.dMed; easing.type: Easing.BezierSpline; easing.bezierCurve: M3.standard } }
                    Behavior on y { NumberAnimation { duration: M3.dLong; easing.type: Easing.BezierSpline; easing.bezierCurve: M3.emphasized } }
                }
            }
        }

        // 底部狀態列
        Rectangle {
            id: status
            x: 0; width: parent.width
            height: 30
            anchors.bottom: parent.bottom
            visible: Backend.settings.showStatusBar !== false
            color: M3.paper
            Rectangle { width: parent.width; height: 1; color: M3.ink }
            Row {
                anchors.left: parent.left; anchors.leftMargin: 28
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                Rectangle {
                    width: 7; height: 7; radius: 4
                    anchors.verticalCenter: parent.verticalCenter
                    color: Backend.accounts.length > 0 && Backend.accounts[Backend.selected] && Backend.accounts[Backend.selected].cookie === "valid" ? M3.c.success
                         : Backend.accounts.length > 0 && Backend.accounts[Backend.selected] && Backend.accounts[Backend.selected].cookie === "expired" ? M3.c.error : M3.c.warning
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: Backend.accounts.length > 0 && Backend.accounts[Backend.selected]
                          ? Backend.accounts[Backend.selected].name + " · " + Backend.accounts[Backend.selected].email : "尚未連結帳號"
                    color: M3.c.onSurfaceVariant; font.pixelSize: M3.tMicro
                }
                Rectangle { width: 1; height: 12; color: M3.c.outlineVariant; anchors.verticalCenter: parent.verticalCenter }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: Backend.accounts.length + " 個帳號 · " + Backend.courses.length + " 個課程網址"
                    color: M3.c.onSurfaceVariant; font.pixelSize: M3.tMicro
                }
                Rectangle { width: 1; height: 12; color: M3.c.outlineVariant; anchors.verticalCenter: parent.verticalCenter }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: win.termOpen ? "終端機已開啟 · Ctrl ` 關閉" : "cool.py CLI · accounts.json 同步"
                    color: M3.c.onSurfaceVariant; font.pixelSize: M3.tMicro
                }
            }
            Row {
                anchors.right: parent.right; anchors.rightMargin: 28
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                Icon { anchors.verticalCenter: parent.verticalCenter; name: "palette"; size: 13; color: M3.c.onSurfaceVariant }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: Backend.settings.themeId + " · " + Backend.variant
                    color: M3.c.onSurfaceVariant; font.pixelSize: M3.tMicro
                }
                Rectangle { width: 1; height: 12; color: M3.c.outlineVariant; anchors.verticalCenter: parent.verticalCenter }
                Text {
                    id: clockText
                    anchors.verticalCenter: parent.verticalCenter
                    text: Qt.formatTime(new Date(), "hh:mm")
                    color: M3.c.onSurfaceVariant; font.pixelSize: M3.tMicro; font.weight: Font.DemiBold
                    Timer { interval: 15000; running: true; repeat: true; onTriggered: clockText.text = Qt.formatTime(new Date(), "hh:mm") }
                }
            }
        }

        // 內嵌瀏覽器：有頭（/show）開出的 Edge/Chrome 視窗由這裡接管並排版（顯示在「瀏覽器」頁面的視窗區）。
        // 這個元件一直存在（不隨頁面載入），所以視窗一開出來就會被接管；不在瀏覽器頁、被遮罩蓋住時會先隱藏。
        WindowHost {
            id: winHost
            objectName: "winHost"
            readonly property int browserPage: 5
            x: stage.x + 16
            y: stage.y + 76
            width: stage.width - 32
            height: stage.height - 76 - 12 - (win.termOpen && !win.termSide ? drawer.height + 8 : 0)
            active: win.page === browserPage && !win.launcherOpen && !win.locked && !tour.shown
            property int lastCount: 0
            onCountChanged: {
                const added = count > lastCount
                lastCount = count
                if (count > 0) { win.go(browserPage); win.toast("瀏覽器已嵌入「瀏覽器」頁面") }
                if (added && !win.visible) win.wantsAttention()
            }
        }

        // 終端抽屜
        Rectangle {
            id: drawer
            width: win.termSide ? Math.max(360, Math.min(win.termWidth, parent.width * 0.7)) : parent.width - 40
            height: win.termSide ? parent.height - stage.y - 48 : Math.max(280, Math.min(win.termHeight, parent.height * 0.7))
            radius: M3.rSm
            x: win.termSide ? (win.termOpen ? parent.width - width - 16 : parent.width + 24) : 20
            y: win.termSide ? stage.y : (win.termOpen ? parent.height - height - 48 : parent.height + 24)
            visible: win.termSide ? x < parent.width : y < parent.height
            Behavior on x { NumberAnimation { duration: M3.dLong; easing.type: Easing.BezierSpline; easing.bezierCurve: M3.spring } }
            color: M3.paper
            border.width: 2; border.color: M3.ink
            Behavior on y { NumberAnimation { duration: M3.dLong; easing.type: Easing.BezierSpline; easing.bezierCurve: M3.spring } }
            // 終端抽屜（含 Chromium/xterm）只在需要時才建立：開啟過終端或仍有 shell 在跑才載入，
            // 沒有任何終端時整個 WebEngine 會被釋放，閒置記憶體明顯較低。
            // 不用 asynchronous / source 網址：實測那樣會把載入 QtWebEngine 模組的約 1.3 秒凍結挪到「第一次開啟終端機」，
            // 反而比較糟；維持以型別載入，開啟當下只有約 0.15 秒。
            Loader {
                anchors.fill: parent
                active: win.termOpen || Backend.terminalCount > 0
                sourceComponent: TermDrawer {
                    active: win.termOpen
                    onClose: win.termOpen = false
                    onResized: function (dy) {
                        if (win.termSide) win.termWidth = Math.max(360, Math.min(win.width * 0.7, win.termWidth + dy))
                        else win.termHeight = Math.max(280, Math.min(screen.height - 120, win.termHeight + dy))
                    }
                }
            }
        }
    }

    // ───────── 指令面板 ─────────
    Rectangle {
        anchors.fill: parent; color: M3.c.scrim; opacity: win.launcherOpen ? 0.5 : 0; visible: opacity > 0.01
        Behavior on opacity { NumberAnimation { duration: M3.dMed } }
        MouseArea { anchors.fill: parent; onClicked: win.launcherOpen = false }
    }
    Launcher {
        id: launcher
        x: (parent.width - width) / 2
        y: win.launcherOpen ? 84 : 60
        opacity: win.launcherOpen ? 1 : 0; visible: opacity > 0.01
        scale: win.launcherOpen ? 1 : 0.94
        Behavior on y { NumberAnimation { duration: M3.dLong; easing.type: Easing.BezierSpline; easing.bezierCurve: M3.spring } }
        Behavior on opacity { NumberAnimation { duration: M3.dMed } }
        Behavior on scale { NumberAnimation { duration: M3.dLong; easing.type: Easing.BezierSpline; easing.bezierCurve: M3.spring } }
        onChosen: function (item) {
            win.launcherOpen = false
            if (item.kind === "page") win.go(item.value)
            else if (item.kind === "account") { Backend.select(item.value); win.go(1) }
            else if (item.kind === "course") { Backend.openUrl(item.value); win.go(2) }
            else if (item.kind === "action") {
                if (item.value === "theme") Backend.setScheme(Backend.seed, Backend.variant, !Backend.dark, Backend.contrast)
                else if (item.value === "terminal") win.termOpen = !win.termOpen
                else if (item.value === "export") { win.go(3); Backend.exportReport("txt") }
            }
        }
        Connections { target: win; function onLauncherOpenChanged() { if (win.launcherOpen) launcher.reset() } }
    }

    // ───────── Snackbar ─────────
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: win.toastText !== "" ? parent.height - 84 : parent.height + 20
        height: 46; width: toastRow.width + 32; radius: M3.rXs; color: M3.ink
        Behavior on y { NumberAnimation { duration: M3.dLong; easing.type: Easing.BezierSpline; easing.bezierCurve: M3.spring } }
        Row {
            id: toastRow
            anchors.centerIn: parent
            spacing: 10
            Icon { anchors.verticalCenter: parent.verticalCenter; name: win.toastIcon; size: 18; fill: 1; color: M3.paper }
            Text { id: toastLabel; anchors.verticalCenter: parent.verticalCenter; text: win.toastText; color: M3.paper; font.pixelSize: M3.tBody }
        }
    }

    // ───────── 自動鎖定遮罩 ─────────
    // 使用導覽（蓋住整個視窗，但在鎖定畫面之下）
    Tour {
        id: tour
        anchors.fill: parent
        z: 200
        onFinished: Backend.updateSetting("tourSeen", true)
        onGoPage: function (p) { win.go(p) }
    }

    Rectangle {
        anchors.fill: parent
        z: 300
        visible: win.locked
        color: M3.c.surface

        Rectangle { width: parent.width; height: 6; color: M3.ink }

        Column {
            anchors.centerIn: parent
            spacing: 14

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 72; height: 72; radius: M3.rSm
                color: M3.ink
                Icon { anchors.centerIn: parent; name: "lock"; fill: 1; size: 34; color: M3.paper }
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "已自動鎖定"
                color: M3.c.onSurface; font.pixelSize: M3.tTitle
                font.weight: Font.DemiBold
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "閒置超過 " + win.lockAfter + " 分鐘，介面已鎖定。"
                color: M3.c.onSurfaceVariant; font.pixelSize: M3.tLabel
            }
            Field {
                id: unlockField
                width: 300
                label: "輸入帳號密碼解鎖"
                password: true
                visible: Backend.hasUnlockPassword()
                onAccepted: win.unlockNow()
                Component.onCompleted: if (visible) forceInput()
            }
            Text {
                visible: win.unlockError !== ""
                anchors.horizontalCenter: parent.horizontalCenter
                text: win.unlockError
                color: M3.c.error; font.pixelSize: M3.tLabel
            }
            Btn {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "解鎖"; icon: "lock_open"; kind: "filled"
                onClicked: win.unlockNow()
            }
        }
    }
}


