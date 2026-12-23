import QtQuick
import QtWebEngine 1.10
import QtWebChannel 1.0
import Cool 1.0
import "../components"

// 內嵌終端機：真正的 ConPTY ＋ xterm.js。每個分頁都是獨立程序，鍵盤輸入原樣送進 PTY。
Item {
    id: t
    objectName: "termDrawer"
    signal close()
    signal resized(real dy)

    readonly property var tabs: Backend.terminalTabs
    property bool menuOpen: false
    property bool active: false
    property var activeChannel: Backend.terminalChannel(Backend.activeTerminalId)      // 每個分頁有自己的橋

    readonly property color termBg: Backend.settings.terminalBg || "#1e1e1e"
    readonly property color termFg: Backend.settings.terminalText || "#d4d4d4"
    readonly property bool side: Backend.settings.terminalDock === "right"
    readonly property real wall: 8

    onActiveChanged: if (active) { menuOpen = false; focusTerm() }
    function focusTerm() { Qt.callLater(function () { termView.forceActiveFocus() }) }

    Milk { anchors.fill: parent; radius: M3.rXl; lift: 30 }
    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: (w) => w.accepted = true }

    // ── 分頁與工具 ──
    Item {
        id: head
        x: t.wall + 6; y: t.wall + 2; width: parent.width - 2 * x; height: 42
        Flickable {
            id: tabBar
            width: parent.width - tools.width - 10; height: parent.height
            contentWidth: tabRow.width; clip: contentWidth > width; boundsBehavior: Flickable.StopAtBounds; flickableDirection: Flickable.HorizontalFlick
            Row {
                id: tabRow
                height: parent.height; spacing: 4
                Repeater {
                    model: t.tabs
                    delegate: Rectangle {
                        id: tab
                        required property var modelData
                        width: Math.min(name.implicitWidth, 150) + 66; height: 36; radius: 18; anchors.verticalCenter: parent.verticalCenter
                        color: modelData.active ? M3.wash : tabHit.containsMouse ? M3.well : "transparent"
                        Behavior on color { ColorAnimation { duration: M3.dShort } }
                        Rectangle { x: 14; anchors.verticalCenter: parent.verticalCenter; width: 9; height: 9; radius: 5; color: tab.modelData.running ? M3.c.success : M3.c.outline }
                        Text { id: name; x: 31; width: Math.min(implicitWidth, 150); anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight; text: tab.modelData.label; color: tab.modelData.active ? M3.accent : M3.ink; font.pixelSize: M3.tLabel; font.weight: Font.Bold }
                        MouseArea { id: tabHit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { Backend.selectTerminalTab(tab.modelData.id); t.focusTerm() } }
                        IconBtn { anchors.right: parent.right; anchors.rightMargin: 4; anchors.verticalCenter: parent.verticalCenter; icon: "close"; size: 28; iconSize: 15; danger: true; onClicked: Backend.closeTerminalTab(tab.modelData.id) }
                    }
                }
                IconBtn { id: plus; anchors.verticalCenter: parent.verticalCenter; icon: "add"; tip: "新增分頁"; size: 36; iconSize: 21; active: t.menuOpen; color: M3.accent; onClicked: t.menuOpen = !t.menuOpen }
            }
            WheelHandler { onWheel: (w) => tabBar.contentX = Math.max(0, Math.min(Math.max(0, tabBar.contentWidth - tabBar.width), tabBar.contentX - w.angleDelta.y)) }
        }
        Row {
            id: tools
            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: 2
            Text { visible: t.width > 760 && Backend.terminalCount > 0; anchors.verticalCenter: parent.verticalCenter; rightPadding: 10; text: Backend.terminalStatus; color: M3.dim; font.pixelSize: M3.tMicro; width: Math.min(implicitWidth, 320); elide: Text.ElideRight }
            IconBtn { icon: "delete_sweep"; tip: "清除畫面（Ctrl Shift K）"; size: 36; iconSize: 20; onClicked: { Backend.clearTerminal(); t.focusTerm() } }
            IconBtn {
                icon: Backend.terminalRunning ? "stop_circle" : "restart_alt"; tip: Backend.terminalRunning ? "停止這個分頁" : "重新啟動這個分頁"; size: 36; iconSize: 21
                onClicked: { if (Backend.terminalRunning) Backend.stopTerminal(); else Backend.restartTerminal(); t.focusTerm() }
            }
            IconBtn { icon: t.side ? "chevron_right" : "keyboard_arrow_down"; tip: "收起（Ctrl `）"; size: 36; iconSize: 22; onClicked: t.close() }
        }
    }

    // ── 終端畫面：網頁元件不能切圓角，所以縮進一塊同色的圓角底裡面 ──
    Rectangle {
        id: screen
        x: t.wall; y: head.y + head.height + 6; width: parent.width - 2 * t.wall; height: parent.height - y - t.wall
        radius: M3.inner(M3.rXl, t.wall); color: t.termBg
        WebEngineView {
            id: termView
            objectName: "terminalView"
            anchors.fill: parent; anchors.leftMargin: 14; anchors.rightMargin: 8; anchors.topMargin: 10; anchors.bottomMargin: 10
            visible: Backend.terminalCount > 0 && t.activeChannel !== null
            url: Qt.resolvedUrl("../../xterm/index.html").toString() + "?sid=" + Backend.activeTerminalId      // <root>/xterm
            webChannel: t.activeChannel
            backgroundColor: t.termBg
            focus: true
        }
        Column {
            visible: Backend.terminalCount === 0
            anchors.centerIn: parent; spacing: 12
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "還沒有終端機分頁"; color: t.termFg; font.pixelSize: M3.tBodyLg; font.weight: Font.Bold }
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "打開後會自動執行 cool.py"; color: t.termFg; opacity: 0.7; font.pixelSize: M3.tLabel }
            Btn { anchors.horizontalCenter: parent.horizontalCenter; text: "開一個終端機"; icon: "terminal"; small: true; onClicked: { Backend.startTerminal(Backend.defaultTerminal); t.focusTerm() } }
        }
    }

    // ── 拖曳邊緣調整大小 ──
    MouseArea {
        id: grip
        width: t.side ? 12 : parent.width - 2 * M3.rXl; height: t.side ? parent.height - 2 * M3.rXl : 12
        x: t.side ? -3 : M3.rXl; y: t.side ? M3.rXl : -3
        hoverEnabled: true; preventStealing: true
        cursorShape: t.side ? Qt.SizeHorCursor : Qt.SizeVerCursor
        property real from: 0
        function at(m) { var q = mapToItem(null, m.x, m.y); return t.side ? q.x : q.y }       // 面板縮放時自己會動，要用視窗座標
        onPressed: (m) => from = at(m)
        onPositionChanged: (m) => { if (pressed) { var p = at(m); t.resized(from - p); from = p } }
        Rectangle {
            anchors.centerIn: parent
            width: t.side ? 5 : (grip.containsMouse || grip.pressed ? 72 : 48); height: t.side ? (grip.containsMouse || grip.pressed ? 72 : 48) : 5; radius: 3
            color: grip.containsMouse || grip.pressed ? M3.accent : M3.alpha(M3.ink, 0.22)
            Behavior on width { NumberAnimation { duration: M3.dShort } }
            Behavior on height { NumberAnimation { duration: M3.dShort } }
            Behavior on color { ColorAnimation { duration: M3.dShort } }
        }
    }

    // ── 新分頁選單 ──
    MouseArea { anchors.fill: parent; visible: t.menuOpen; onClicked: t.menuOpen = false }
    Sheet {
        id: menu
        visible: opacity > 0.01
        opacity: t.menuOpen ? 1 : 0
        scale: t.menuOpen ? 1 : 0.92; transformOrigin: Item.TopLeft
        Behavior on opacity { NumberAnimation { duration: M3.dShort } }
        Behavior on scale { NumberAnimation { duration: M3.dMed; easing.type: Easing.OutBack } }
        x: Math.max(12, Math.min(t.width - width - 12, head.x + plus.x - tabBar.contentX - 6)); y: head.y + head.height + 2
        width: 300; height: Math.min(list.contentHeight + 16, t.height - y - 14); lift: 24; radius: 28
        ListView {
            id: list
            x: 8; y: 8; width: parent.width - 16; height: parent.height - 16
            clip: contentHeight > height; boundsBehavior: Flickable.StopAtBounds
            model: Backend.terminalProfiles
            delegate: Rectangle {
                id: opt
                required property var modelData
                width: list.width; height: 42; radius: 20; color: optHit.containsMouse ? M3.wash : "transparent"
                Icon { x: 14; anchors.verticalCenter: parent.verticalCenter; name: opt.modelData.icon; size: 20; color: M3.accent }
                Text { x: 46; width: parent.width - 58; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight; text: opt.modelData.label; color: M3.ink; font.pixelSize: M3.tBody }
                MouseArea { id: optHit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { t.menuOpen = false; Backend.startTerminal(opt.modelData.id); t.focusTerm() } }
            }
        }
    }
}
