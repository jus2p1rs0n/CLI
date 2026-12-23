import QtQuick
import Cool 1.0
import "../components"

// 上方浮島：左邊品牌與寵物、中間導覽、右邊工具與帳號（最右邊留給視窗按鈕）。空白處可以拖曳視窗。
Item {
    id: bar
    required property var win
    readonly property bool menuOpen: acctMenu.opened
    readonly property int h: 46
    readonly property int y0: 10
    property real capRoom: 0                  // 右上角留給視窗按鈕的寬度（由主視窗設定）
    readonly property var acc: Backend.accounts.length > 0 ? Backend.accounts[Backend.selected] || null : null
    readonly property color stateColor: !acc ? M3.c.outline : acc.cookie === "valid" ? M3.c.success : acc.cookie === "expired" ? M3.c.error : M3.c.warning

    // ── 品牌 ──
    Glass {
        id: brand
        x: 14; y: bar.y0; width: brandRow.width + 30; height: bar.h
        Row {
            id: brandRow
            x: 14; anchors.verticalCenter: parent.verticalCenter; spacing: 8
            PetView {
                id: mascot
                visible: Backend.settings.petEnabled !== false
                width: 40; height: 32; y: -2
                property int hops: 0
                action: hops > 0 ? "happy" : brandHit.containsMouse ? "idle" : "sit"
                Timer { interval: 200; repeat: true; running: mascot.hops > 0 || brandHit.containsMouse; onTriggered: { mascot.frame++; if (mascot.hops > 0) mascot.hops-- } }
            }
            Text { anchors.verticalCenter: parent.verticalCenter; text: "cool"; color: M3.ink; font.family: M3.round; font.weight: Font.Bold; font.pixelSize: 22 }
        }
        MouseArea {
            id: brandHit
            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
            onClicked: { mascot.hops = 8; bar.win.go(0) }
        }
        Component.onCompleted: Shell.addChrome(brand)
    }

    // ── 導覽 ──
    Glass {
        id: nav
        width: tabs.width + 12; height: bar.h
        y: bar.y0
        x: Math.max(brand.x + brand.width + 8, Math.min((bar.width - width) / 2, tools.x - width - 8))
        reachX: Math.max(0, (toast.w - width) / 2) + 6
        reachY: 66
        melt: 20
        property var xs: []
        property var ws: []
        function reg(i, x, w) { var a = xs.slice(), b = ws.slice(); a[i] = x; b[i] = w; xs = a; ws = b }
        Component.onCompleted: Shell.addChrome(nav)

        Droplet {
            to: 6 + (nav.xs[bar.win.page] !== undefined ? nav.xs[bar.win.page] : 0)
            span: nav.ws[bar.win.page] !== undefined ? nav.ws[bar.win.page] : 0
            h: nav.height - 10; cy: nav.height / 2
        }
        Row {
            id: tabs
            x: 6; height: parent.height
            Repeater {
                model: bar.win.nav
                delegate: Item {
                    id: tab
                    required property var modelData
                    required property int index
                    readonly property bool on: bar.win.page === index
                    readonly property bool showText: bar.win.navLabels && (!bar.win.navHoverOnly || on || hit.containsMouse)
                    readonly property bool showIcon: on || !showText
                    width: content.width + (showText ? 30 : 24); height: tabs.height
                    onXChanged: nav.reg(index, x, width)
                    onWidthChanged: nav.reg(index, x, width)
                    Component.onCompleted: nav.reg(index, x, width)
                    Row {
                        id: content
                        anchors.centerIn: parent; spacing: 6
                        transform: Jelly { target: content; pressed: hit.pressed }
                        Icon {
                            visible: tab.showIcon
                            anchors.verticalCenter: parent.verticalCenter
                            name: tab.modelData.icon; size: 20; fill: tab.on ? 1 : 0
                            color: tab.on ? M3.accentInk : hit.containsMouse ? M3.ink : M3.dim
                        }
                        Text {
                            visible: tab.showText
                            anchors.verticalCenter: parent.verticalCenter
                            text: tab.modelData.label
                            color: tab.on ? M3.accentInk : hit.containsMouse ? M3.ink : M3.dim
                            Behavior on color { ColorAnimation { duration: M3.dMed } }
                            font.pixelSize: M3.tBodyLg - 1; font.weight: Font.Bold
                        }
                    }
                    Rectangle {
                        visible: (tab.index === 1 && bar.win.expiredCount > 0) || (tab.index === 4 && bar.win.runningCount > 0)
                        x: parent.width - 13; y: 11; width: 8; height: 8; radius: 4
                        color: tab.index === 1 ? M3.c.error : M3.c.success
                    }
                    MouseArea { id: hit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: bar.win.go(tab.index) }
                    Tip { text: tab.modelData.label; shown: hit.containsMouse && !tab.showText }
                }
            }
        }

        // 訊息：從浮島下緣滴下來
        drop: toast.v > 0.02 ? Qt.rect((width - toast.cw) / 2, toast.cy, toast.cw, toast.ch) : Qt.rect(0, 0, 0, 0)
        dropRadius: toast.ch / 2
        Item {
            id: toast
            property real v: bar.win.toastText !== "" ? 1 : 0
            Behavior on v { NumberAnimation { duration: M3.calm ? 0 : toast.v < 0.5 ? 560 : 320; easing.type: toast.v < 0.5 ? Easing.OutBack : Easing.InCubic; easing.overshoot: 1.3 } }
            readonly property real w: toastRow.width + 40
            readonly property real cw: 60 + (w - 60) * Math.min(1, Math.max(0, v * 1.25 - 0.25))
            readonly property real ch: 28 + 14 * Math.min(1.1, v)
            readonly property real cy: 8 + (nav.height - 3) * v
            width: parent.width; height: parent.height
            Row {
                id: toastRow
                x: (nav.width - width) / 2; y: toast.cy + (toast.ch - height) / 2
                spacing: 9
                opacity: Math.max(0, toast.v * 2.4 - 1.4); visible: opacity > 0.01
                Icon { anchors.verticalCenter: parent.verticalCenter; name: bar.win.toastIcon; size: 20; fill: 1; color: bar.win.toastIcon === "error" ? M3.c.error : M3.accent }
                Text { anchors.verticalCenter: parent.verticalCenter; text: bar.win.toastShown; color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold; textFormat: Text.PlainText; elide: Text.ElideRight; width: Math.min(implicitWidth, bar.width - 260) }
            }
        }
    }

    // ── 工具與帳號 ──
    MouseArea { anchors.fill: parent; enabled: acctMenu.opened; onPressed: acctMenu.close() }
    Glass {
        id: tools
        x: bar.width - width - 14 - (Shell.framed ? bar.capRoom : 0); y: bar.y0
        width: toolRow.width + 12; height: bar.h
        reachY: acctMenu.ph + 40
        reachX: Math.max(40, acctMenu.pw - width + 24)      // 面板比膠囊寬，左邊要留夠
        melt: 24
        tint: M3.alpha(M3.glassTint, M3.glassTint.a + 0.28 * acctMenu.v)
        blur: 11 + 9 * acctMenu.v
        Component.onCompleted: Shell.addChrome(tools)
        Row {
            id: toolRow
            x: 6; anchors.verticalCenter: parent.verticalCenter; spacing: 1
            IconBtn { icon: "search"; tip: "搜尋與快速指令（Ctrl K）"; size: 36; iconSize: 21; color: M3.ink; onClicked: bar.win.launcherOpen = true }
            IconBtn { icon: "terminal"; tip: "終端機（Ctrl `）"; size: 36; iconSize: 21; color: active ? M3.accent : M3.ink; active: bar.win.termOpen; onClicked: bar.win.termOpen = !bar.win.termOpen }
            IconBtn {
                visible: bar.width >= 1180
                icon: M3.dark ? "light_mode" : "dark_mode"; tip: M3.dark ? "換成淺色" : "換成深色"; size: 36; iconSize: 21; color: M3.ink
                onClicked: bar.win.toggleDark()
            }
            Item { width: 5; height: 1 }
            Rectangle {
                id: chip
                anchors.verticalCenter: parent.verticalCenter
                height: 36; width: chipRow.width + 14; radius: 18
                color: acctMenu.opened ? M3.wash : chipHit.containsMouse ? M3.wellHi : M3.well
                transform: Jelly { target: chip; pressed: chipHit.pressed }
                Behavior on color { ColorAnimation { duration: M3.dShort } }
                Row {
                    id: chipRow
                    x: 4; anchors.verticalCenter: parent.verticalCenter; spacing: 8
                    Item {
                        width: 28; height: 28
                        AvatarView { anchors.fill: parent; radius: 14; source: bar.acc ? bar.acc.avatar : ""; name: bar.acc ? bar.acc.name : "?"; tint: M3.c.primaryContainer; onTint: M3.c.onPrimaryContainer }
                        Rectangle { x: 20; y: 19; width: 11; height: 11; radius: 6; color: M3.sheetHi; Rectangle { anchors.centerIn: parent; width: 7; height: 7; radius: 4; color: bar.stateColor } }
                    }
                    Text {
                        visible: bar.width >= 1180
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(implicitWidth, 96); elide: Text.ElideRight
                        text: bar.acc ? bar.acc.name : "連結帳號"; color: M3.ink; font.pixelSize: M3.tLabel; font.weight: Font.Bold
                    }
                    Icon { anchors.verticalCenter: parent.verticalCenter; name: "expand_more"; size: 18; color: M3.dim; rotation: acctMenu.opened ? 180 : 0; Behavior on rotation { NumberAnimation { duration: M3.dMed } } }
                }
                MouseArea { id: chipHit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: acctMenu.opened ? acctMenu.close() : acctMenu.open() }
            }
        }

        // 帳號面板：整片玻璃從工具膠囊流出來
        drop: acctMenu.v > 0.02 ? Qt.rect(tools.width - acctMenu.cw, acctMenu.cy, acctMenu.cw, acctMenu.chh) : Qt.rect(0, 0, 0, 0)
        dropRadius: Math.min(30, acctMenu.chh / 2)
        Item {
            id: acctMenu
            objectName: "acctMenu"
            property bool opened: false
            property real v: opened ? 1 : 0
            Behavior on v { NumberAnimation { duration: M3.calm ? 0 : acctMenu.opened ? 460 : 240; easing.type: acctMenu.opened ? Easing.OutBack : Easing.InCubic; easing.overshoot: 0.9 } }
            function open() { opened = true; forceActiveFocus() }
            function close() { opened = false }
            Keys.onEscapePressed: close()
            readonly property real pw: 336
            readonly property real ph: Math.min(panel.implicitHeight + 24, bar.height - 130)
            readonly property real cw: 90 + (pw - 90) * v
            readonly property real chh: 30 + (ph - 30) * v
            readonly property real cy: 6 + (tools.height + 2) * v
            x: tools.width - pw; y: tools.height + 8
            width: pw; height: ph
            visible: v > 0.4; opacity: Math.max(0, v * 2.2 - 1.2)
            enabled: opened
            Component.onCompleted: Shell.addChrome(acctMenu)
            MouseArea { anchors.fill: parent }
            Flickable {
                anchors.fill: parent; anchors.margins: 12
                contentHeight: panel.implicitHeight; clip: contentHeight > height; interactive: contentHeight > height; boundsBehavior: Flickable.StopAtBounds
                Column {
                    id: panel
                    width: parent.width; spacing: 2
                    Text { visible: Backend.accounts.length === 0; width: parent.width; height: 54; text: "還沒有連結帳號"; color: M3.dim; font.pixelSize: M3.tBody; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    Repeater {
                        model: Backend.accounts
                        delegate: Rectangle {
                            id: row
                            required property var modelData
                            required property int index
                            readonly property bool on: Backend.selected === index
                            width: panel.width; height: 56; radius: 18
                            color: on ? M3.wash : rowHit.containsMouse ? M3.well : "transparent"
                            AvatarView { x: 9; width: 38; height: 38; radius: 19; anchors.verticalCenter: parent.verticalCenter; source: row.modelData.avatar; name: row.modelData.name; tint: M3.c.primaryContainer; onTint: M3.c.onPrimaryContainer }
                            Column {
                                x: 58; width: parent.width - 58 - 74; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                Text { width: parent.width; elide: Text.ElideRight; text: row.modelData.name; color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                                Text { width: parent.width; elide: Text.ElideRight; text: M3.mail(row.modelData.email); color: M3.dim; font.pixelSize: M3.tMicro }
                            }
                            Text {
                                anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter
                                text: row.modelData.cookie === "valid" ? "有效" : row.modelData.cookie === "expired" ? "要重新登入" : "待檢查"
                                color: row.modelData.cookie === "valid" ? M3.c.success : row.modelData.cookie === "expired" ? M3.c.error : M3.c.warning
                                font.pixelSize: M3.tLabel
                            }
                            MouseArea { id: rowHit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { Backend.select(row.index); acctMenu.close() } }
                        }
                    }
                    Item { width: 1; height: 8 }
                    Repeater {
                        model: [
                            { t: "管理與新增帳號", i: "manage_accounts", f: function () { bar.win.go(1) } },
                            { t: "重新讀取帳號與課程", i: "refresh", f: function () { Backend.refresh() } },
                            { t: M3.dark ? "換成淺色" : "換成深色", i: M3.dark ? "light_mode" : "dark_mode", f: function () { bar.win.toggleDark() } },
                            { t: "使用導覽", i: "help", k: "F1", f: function () { bar.win.openTour() } }
                        ]
                        delegate: Rectangle {
                            id: act
                            required property var modelData
                            width: panel.width; height: 40; radius: 16
                            color: actHit.containsMouse ? M3.well : "transparent"
                            Icon { x: 18; anchors.verticalCenter: parent.verticalCenter; name: act.modelData.i; size: 20; color: M3.accent }
                            Text { x: 58; anchors.verticalCenter: parent.verticalCenter; text: act.modelData.t; color: M3.ink; font.pixelSize: M3.tBody }
                            Text { anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter; text: act.modelData.k || ""; color: M3.dim; font.pixelSize: M3.tMicro }
                            MouseArea { id: actHit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { acctMenu.close(); act.modelData.f() } }
                        }
                    }
                }
            }
        }
    }
}
