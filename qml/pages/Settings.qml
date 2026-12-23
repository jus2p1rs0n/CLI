import QtQuick
import QtQuick.Window
import Cool 1.0
import "../components"
import "SettingsIndex.js" as Index

// 設定：左邊選分類或搜尋，右邊是內容
Item {
    id: root
    readonly property bool slim: width < 900        // 終端機開在右邊時：分類變成一排膠囊放在上面
    signal navigate(int page)
    signal notify(string text)
    property string section: cats.some(function (c) { return c.id === Backend.debugSection }) ? Backend.debugSection : "appearance"

    readonly property var cats: [
        { id: "appearance", name: "外觀", icon: "palette", desc: "介面版本、主題和字體", file: "Appearance" },
        { id: "terminal", name: "終端機", icon: "terminal", desc: "字型、位置和配色", file: "Terminal" },
        { id: "workspace", name: "工作區", icon: "space_dashboard", desc: "導覽、啟動、視窗", file: "Workspace" },
        { id: "pet", name: "寵物", icon: "pets", desc: "名字、造型和提醒", file: "Pet" },
        { id: "reports", name: "報表", icon: "monitoring", desc: "門檻、自動更新、匯出", file: "ReportSettings" },
        { id: "cli", name: "命令列配色", icon: "format_color_text", desc: "cool -t 印出來的顏色", file: "CliColors" },
        { id: "network", name: "網路紀錄", icon: "lan", desc: "留多久、記什麼", file: "NetworkHistory" },
        { id: "privacy", name: "隱私與更新", icon: "shield", desc: "鎖定、資料和新版本", file: "Privacy" }
    ]
    readonly property var cat: cats.filter(function (c) { return c.id === root.section })[0] || cats[0]

    // 分類順序：照設定裡記的；新加的分類排在它原本的前一個後面
    property var order: fullOrder(Backend.settings.settingsOrder || [])
    function fullOrder(saved) {
        var ids = cats.map(function (c) { return c.id }), out = saved.filter(function (id, i) { return ids.indexOf(id) >= 0 && saved.indexOf(id) === i })
        ids.forEach(function (id, i) { if (out.indexOf(id) < 0) out.splice(i > 0 ? out.indexOf(ids[i - 1]) + 1 : 0, 0, id) })
        return out
    }
    function moveTo(id, to) {
        var next = order.filter(function (x) { return x !== id })
        next.splice(to, 0, id)
        order = next
    }

    // 從別處指定要開哪個分類（寵物選單、更新通知、搜尋）
    readonly property var win: Window.window
    function follow() { if (win && win.settingsSection) { open(win.settingsSection); win.settingsSection = "" } }
    onWinChanged: follow()
    Connections { target: root.win; ignoreUnknownSignals: true; function onSettingsSectionChanged() { root.follow() } }
    function act(what) { reveal(what) }

    property string wanted: ""                // 內容載入後要捲過去的設定項目
    function open(id) { if (section !== id) { section = id; pane.contentY = -pane.topMargin } }
    function reveal(key) {                    // key = 分類 id，或「分類/項目名稱」
        var cut = key.indexOf("/")
        open(cut < 0 ? key : key.substring(0, cut))
        wanted = cut < 0 ? "" : key.substring(cut + 1)
        Qt.callLater(seek)
    }
    function find(item, title) {
        if (item.title === title && item.visible) return item
        for (var i = 0; i < item.children.length; i++) { var hit = find(item.children[i], title); if (hit) return hit }
        return null
    }
    function seek() {
        if (wanted === "" || !sub.item) return
        var it = find(sub.item, wanted)
        wanted = ""
        if (!it) return
        var low = -pane.topMargin, high = Math.max(low, pane.contentHeight + pane.bottomMargin - pane.height)
        glide.to = Math.max(low, Math.min(high, it.mapToItem(pane.contentItem, 0, 0).y - pane.headRoom - 90))
        glide.restart()
        if (it.flash) it.flash()
    }
    NumberAnimation { id: glide; target: pane; property: "contentY"; duration: M3.calm ? 0 : 420; easing.type: Easing.OutCubic }

    // ── 左邊 ──
    Column {
        id: side
        x: M3.edge; y: M3.top; z: 1; width: root.slim ? root.width - 2 * M3.edge : Math.max(230, Math.min(280, root.width * 0.21)); spacing: M3.gap
        PageHead { title: "設定"; visible: !root.slim }
        Search { id: q; width: parent.width; hint: "搜尋設定" }
        Choice {
            visible: root.slim && q.text.trim() === ""; width: parent.width
            model: root.order.map(function (id) { var c = root.cats.filter(function (o) { return o.id === id })[0]; return { t: c.name, v: c.id, icon: c.icon } })
            current: root.section
            onPicked: (id) => root.open(id)
        }
        Sheet {
            id: list
            visible: !root.slim || q.text.trim() !== ""
            width: parent.width; height: q.text.trim() === "" ? root.cats.length * list.row + 16 : results.height + 16
            readonly property int row: Math.max(50, Math.min(60, (root.height - M3.top - M3.bottom - 170) / root.cats.length))
            Item {
                visible: q.text.trim() === ""
                x: 8; y: 8; width: parent.width - 16; height: parent.height - 16
                // 選取的水滴：上下移動時前緣先到、後緣再跟上
                Item {
                    readonly property real to: root.order.indexOf(root.section) * list.row + 2
                    property real a: to
                    property real b: to + list.row - 4
                    property bool down: true
                    property bool ready: false
                    onToChanged: down = to >= a
                    Component.onCompleted: ready = true
                    Behavior on a { enabled: !M3.calm; NumberAnimation { duration: parent.down ? 420 : 220; easing.type: Easing.OutCubic } }
                    Behavior on b { enabled: !M3.calm; NumberAnimation { duration: parent.down ? 220 : 420; easing.type: Easing.OutCubic } }
                    y: a; height: b - a
                    width: parent.width - Math.min(60, Math.max(0, height - list.row + 4) * 0.16); x: (parent.width - width) / 2
                    Milk { anchors.fill: parent; radius: Math.min(height / 2, M3.inner(M3.rXl, 6)); fill: M3.dropA; fill2: M3.dropB; lift: 7; rim: 0.75 }
                }
                Repeater {
                    model: root.cats
                    delegate: Item {
                        id: cell
                        required property var modelData
                        readonly property int slot: root.order.indexOf(modelData.id)
                        readonly property bool on: root.section === modelData.id
                        property bool held: false
                        property real dragY: 0
                        width: parent.width; height: list.row; z: held ? 2 : 1
                        y: held ? Math.max(0, Math.min((root.cats.length - 1) * list.row, dragY)) : slot * list.row
                        Behavior on y { enabled: !cell.held; NumberAnimation { duration: M3.dMed; easing.type: Easing.OutCubic } }
                        Milk { visible: cell.held && !cell.on; anchors.fill: parent; anchors.margins: 2; radius: M3.inner(M3.rXl, 8); lift: 12 }
                        Rectangle { visible: !cell.on && !cell.held; anchors.fill: parent; anchors.margins: 2; radius: M3.inner(M3.rXl, 8); color: grab.containsMouse ? M3.well : "transparent" }
                        Icon { x: 18; anchors.verticalCenter: parent.verticalCenter; name: cell.modelData.icon; size: 23; fill: cell.on ? 1 : 0; color: cell.on ? M3.accentInk : M3.dim }
                        Column {
                            x: 54; width: parent.width - 66; anchors.verticalCenter: parent.verticalCenter; spacing: 1
                            Text { width: parent.width; elide: Text.ElideRight; text: cell.modelData.name; color: cell.on ? M3.accentInk : M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                            Text { width: parent.width; elide: Text.ElideRight; text: cell.modelData.desc; color: cell.on ? M3.alpha(M3.accentInk, 0.82) : M3.dim; font.pixelSize: M3.tMicro }
                        }
                        MouseArea {
                            id: grab
                            property real grip: 0
                            anchors.fill: parent; hoverEnabled: true; preventStealing: true
                            cursorShape: cell.held ? Qt.ClosedHandCursor : Qt.PointingHandCursor
                            onPressed: (m) => grip = m.y
                            onPositionChanged: (m) => {
                                if (!pressed || (!cell.held && Math.abs(m.y - grip) < 8)) return
                                var at = mapToItem(cell.parent, 0, m.y).y - grip
                                cell.dragY = at; cell.held = true
                                var to = Math.max(0, Math.min(root.cats.length - 1, Math.round(at / list.row)))
                                if (to !== cell.slot) root.moveTo(cell.modelData.id, to)
                            }
                            onReleased: { if (cell.held) { cell.held = false; Backend.updateSetting("settingsOrder", root.order) } else root.open(cell.modelData.id) }
                            onCanceled: cell.held = false
                        }
                    }
                }
            }
            // 搜尋結果
            Column {
                id: results
                visible: q.text.trim() !== ""
                x: 8; y: 8; width: parent.width - 16
                readonly property var hits: {
                    var k = q.text.trim().toLowerCase()
                    return k === "" ? [] : Index.all.filter(function (o) { return (o.t + o.d).toLowerCase().indexOf(k) >= 0 }).slice(0, 8)
                }
                Repeater {
                    model: results.hits
                    delegate: Item {
                        id: hit
                        required property var modelData
                        width: results.width; height: 52
                        Icon { x: 14; anchors.verticalCenter: parent.verticalCenter; name: hit.modelData.i; size: 21; color: M3.accent }
                        Column {
                            x: 48; width: parent.width - 58; anchors.verticalCenter: parent.verticalCenter; spacing: 1
                            Text { width: parent.width; elide: Text.ElideRight; text: hit.modelData.t; color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                            Text { width: parent.width; elide: Text.ElideRight; text: root.cats.filter(function (c) { return c.id === hit.modelData.s })[0].name; color: M3.dim; font.pixelSize: M3.tMicro }
                        }
                        StateLayer { anchors.fill: parent; radius: M3.inner(M3.rXl, 8); onClicked: root.reveal(hit.modelData.s + "/" + hit.modelData.t) }
                    }
                }
                Text { visible: results.hits.length === 0; width: parent.width; topPadding: 16; bottomPadding: 16; horizontalAlignment: Text.AlignHCenter; text: "找不到相關設定"; color: M3.dim; font.pixelSize: M3.tBody }
            }
        }
        Text { visible: !root.slim; width: parent.width; leftPadding: 12; rightPadding: 12; wrapMode: Text.WordWrap; text: "改了馬上生效。分類可以上下拖曳換順序。"; color: M3.dim; font.pixelSize: M3.tMicro; lineHeight: 1.25 }
    }

    // ── 右邊 ──
    Page {
        id: pane
        objectName: "pageScroll"
        x: root.slim ? 0 : side.width + M3.gapLg; y: root.slim ? side.y + side.height + 4 : 0; width: root.width - x; height: root.height - y
        headRoom: root.slim ? 8 : M3.top; clip: root.slim
        onHeadRoomChanged: Qt.callLater(function () { pane.contentY = -pane.topMargin })
        title: root.cat.name
        Loader {
            id: sub
            width: parent.width
            source: "settings/" + root.cat.file + ".qml"
            onLoaded: { if (item.notify) item.notify.connect(root.notify); fadeIn.restart(); Qt.callLater(root.seek) }
            NumberAnimation { id: fadeIn; target: sub; property: "opacity"; from: 0; to: 1; duration: M3.dMed }
        }
    }
}
