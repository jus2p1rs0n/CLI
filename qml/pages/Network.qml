import QtQuick
import Cool 1.0
import "../components"

// 網路：左邊是每一次登入、開課、更新報表的紀錄，右邊是選到那一筆的內容
Item {
    id: root
    readonly property bool slim: width < 900        // 終端機開在右邊時：清單在上、內容在下
    objectName: "networkPage"
    signal navigate(int page)
    signal notify(string text)

    property int view: 1              // 0 執行中 / 1 歷史
    property string mode: "all"       // all | headed | headless | direct
    property string openId: ""
    property int detailTab: 0         // 0 排版 / 1 原始 / 2 CLI 畫面
    property var selected: []
    property string pendingStop: ""
    property string pendingDelete: ""
    property var detailEvents: []
    property string rawCache: ""

    readonly property var sessions: Backend.sessions
    readonly property var modes: [{ k: "all", n: "全部" }, { k: "headed", n: "有頭" }, { k: "headless", n: "無頭" }, { k: "direct", n: "直接請求" }]
    function inView(s) { return (view === 0) === (s.status === "active") }
    function countMode(k) { return sessions.filter(function (s) { return root.inView(s) && (k === "all" || s.mode === k) }).length }
    readonly property var shown: sessions.filter(function (s) { return root.inView(s) && (root.mode === "all" || s.mode === root.mode) })
    readonly property int running: sessions.filter(function (s) { return s.status === "active" }).length
    readonly property int history: sessions.length - running
    readonly property int totalEvents: sessions.reduce(function (n, s) { return n + s.events_n }, 0)
    readonly property var open: sessions.filter(function (s) { return s.id === root.openId })[0] || null
    // 右邊隨時有東西可看：選到的那筆不在清單裡就換成第一筆
    onShownChanged: {
        if (!shown.some(function (s) { return s.id === root.openId })) openId = shown.length > 0 ? shown[0].id : ""
        selected = selected.filter(function (id) { return root.shown.some(function (s) { return s.id === id }) })
    }
    onOpenIdChanged: loadDetail()
    onDetailTabChanged: if (detailTab === 1 && openId !== "") rawCache = Backend.sessionRaw(openId, 300000)
    function loadDetail() {
        detailEvents = openId === "" ? [] : Backend.sessionEvents(openId, 0, 400)
        rawCache = openId === "" ? "" : detailTab === 1 ? Backend.sessionRaw(openId, 300000) : rawCache
    }
    function follow(s) { view = 0; mode = "all"; openId = s.id; detailTab = s.lines !== "" ? 2 : 0 }
    Connections {
        target: Backend
        function onSessionsChanged() { if (root.openId !== "") root.loadDetail() }
        function onSessionOpened(sid, live) { if (live) { root.view = 0; root.mode = "all"; root.openId = sid; root.detailTab = 2 } root.navigate(4) }
    }
    Component.onCompleted: {
        var live = sessions.filter(function (s) { return s.status === "active" })[0]
        if (live) follow(live)
        else if (shown.length > 0) openId = shown[0].id
    }

    function modeName(m) { return m === "headed" ? "有頭" : m === "headless" ? "無頭" : "直接請求" }
    function modeIcon(m) { return m === "headed" ? "open_in_new" : m === "headless" ? "visibility_off" : "bolt" }
    function stateName(s) { return s === "active" ? "執行中" : s === "completed" ? "完成" : s === "stopped" ? "已停止" : "失敗" }
    function stateColor(s) { return s === "active" ? M3.accent : s === "completed" ? M3.c.success : s === "stopped" ? M3.c.warning : M3.c.error }
    function isSelected(id) { return selected.indexOf(id) >= 0 }
    function toggle(id) { selected = isSelected(id) ? selected.filter(function (x) { return x !== id }) : selected.concat([id]) }
    function selectAll() { selected = selected.length === shown.length ? [] : shown.map(function (s) { return s.id }) }
    function askDelete(id) { if (Backend.settings.confirmDestructive === false) Backend.deleteSession(id); else { pendingDelete = id; deleteDlg.open() } }

    PageHead {
        id: head
        x: M3.edge; y: M3.top; width: parent.width - 2 * M3.edge
        title: "網路"
        note: root.totalEvents + " 個事件，共 " + Backend.networkSize
        actions: [
            Btn {
                visible: root.selected.length > 0
                text: "刪除 " + root.selected.length + " 筆"; icon: "delete"; kind: "tonal"; danger: true
                onClicked: { if (Backend.settings.confirmDestructive === false) { Backend.deleteSessions(root.selected); root.selected = [] } else bulkDlg.open() }
            },
            Btn {
                visible: root.view === 1 && root.shown.length > 0
                text: root.selected.length === root.shown.length ? "取消全選" : "全選"; icon: root.selected.length === root.shown.length ? "deselect" : "select_all"; kind: "outlined"
                onClicked: root.selectAll()
            },
            Btn { text: "匯出全部"; icon: "download"; kind: "tonal"; enabled: root.sessions.length > 0; onClicked: Backend.exportSessions() }
        ]
    }

    // ── 清單 ──
    Sheet {
        id: left
        x: M3.edge; y: head.y + head.height + M3.gap
        readonly property real room: root.height - y - M3.bottom - 4
        width: root.slim ? root.width - 2 * M3.edge : Math.max(380, Math.min(460, root.width * 0.34)); height: root.slim ? Math.max(214, Math.round(room * 0.4)) : room
        Seg {
            id: viewSeg
            x: 14; y: 14
            model: ["歷史紀錄 " + root.history, "正在運行 " + root.running]
            currentIndex: root.view === 0 ? 1 : 0
            onPicked: (i) => { root.view = i === 1 ? 0 : 1; root.selected = [] }
        }
        Row {
            id: modeRow
            x: root.slim ? viewSeg.x + viewSeg.width + 14 : 16; y: root.slim ? 18 : 66; spacing: 4
            Repeater {
                model: root.modes
                delegate: Rectangle {
                    id: mc
                    required property var modelData
                    readonly property bool on: root.mode === modelData.k
                    width: mt.implicitWidth + 24; height: 32; radius: 16; color: on ? M3.wash : "transparent"
                    Text { id: mt; anchors.centerIn: parent; text: mc.modelData.n + " " + root.countMode(mc.modelData.k); color: mc.on ? M3.accent : M3.dim; font.pixelSize: M3.tLabel; font.weight: Font.Bold }
                    StateLayer { anchors.fill: parent; radius: 16; onClicked: root.mode = mc.modelData.k }
                }
            }
        }
        ListView {
            id: list
            x: 8; y: root.slim ? 66 : 106; width: parent.width - 16; height: parent.height - y - 8
            clip: true; spacing: 2; boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
            model: root.shown.length
            ScrollThumb { parent: list; target: list }
            delegate: Rectangle {
                id: row
                required property int index
                readonly property var s: root.shown[index] || ({ id: "", label: "", mode: "", status: "", time: "", events_n: 0, size: "" })
                readonly property bool on: root.openId === s.id
                width: list.width; height: 66; radius: M3.inner(M3.rXl, 8)
                color: on ? M3.wash : hit.containsMouse || pick.hovered ? M3.well : "transparent"
                MouseArea { id: hit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.openId = row.s.id }
                Item {
                    x: 8; width: 38; height: parent.height
                    HoverHandler { id: pick }
                    readonly property bool boxed: root.view === 1 && (hit.containsMouse || pick.hovered || root.selected.length > 0)
                    Check { visible: parent.boxed; anchors.centerIn: parent; checked: root.isSelected(row.s.id); onToggled: root.toggle(row.s.id) }
                    Rectangle { visible: !parent.boxed; anchors.centerIn: parent; width: 11; height: 11; radius: 6; color: root.stateColor(row.s.status) }
                }
                Column {
                    x: 52; width: parent.width - 52 - side.width - 26; anchors.verticalCenter: parent.verticalCenter; spacing: 3
                    Text { width: parent.width; elide: Text.ElideRight; text: row.s.label; color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                    Text { width: parent.width; elide: Text.ElideRight; text: root.modeName(row.s.mode) + "，" + root.stateName(row.s.status); color: row.s.status === "failed" ? M3.c.error : M3.dim; font.pixelSize: M3.tMicro }
                }
                Column {
                    id: side
                    anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter; spacing: 3
                    Text { anchors.right: parent.right; text: row.s.time; color: M3.dim; font.pixelSize: M3.tMicro }
                    Text { anchors.right: parent.right; text: row.s.events_n + " 個事件　" + row.s.size; color: M3.dim; font.pixelSize: M3.tMicro }
                }
            }
        }
        EmptyState {
            visible: root.shown.length === 0
            anchors.verticalCenter: parent.verticalCenter; anchors.verticalCenterOffset: 40
            title: root.view === 0 ? "現在沒有在跑的工作" : "還沒有紀錄"
            desc: root.view === 0 ? "開課程、登入或更新報表的時候會出現在這裡。" : "登入、開課程、更新報表時，實際發出的請求都會記下來。"
            actionText: root.view === 0 ? "看歷史紀錄" : root.mode !== "all" ? "看全部" : ""
            onAction: { if (root.view === 0) root.view = 1; else root.mode = "all" }
        }
    }

    // ── 內容 ──
    Sheet {
        id: right
        x: root.slim ? M3.edge : left.x + left.width + M3.gapLg; width: root.width - x - M3.edge
        y: root.slim ? left.y + left.height + M3.gap : left.y; height: left.y + left.room - y
        EmptyState { visible: root.open === null; anchors.verticalCenter: parent.verticalCenter; title: "選一筆紀錄"; desc: "左邊點一下，就能看到請求明細、原始資料和命令列畫面。"; mood: "sleep" }
        Item {
            id: pane
            visible: root.open !== null
            anchors.fill: parent
            readonly property var s: root.open || ({ label: "", mode: "", status: "", time: "", account: "", lines: "", events_n: 0, size: "", note: "" })
            Column {
                x: 28; y: 20; width: parent.width - 28 - ops.width - 28; spacing: 4
                Text { width: parent.width; elide: Text.ElideRight; text: pane.s.label; color: M3.ink; font.pixelSize: M3.tTitle; font.weight: Font.Bold }
                Row {
                    spacing: 14
                    Row { spacing: 6; Icon { name: root.modeIcon(pane.s.mode); size: 17; color: M3.dim } Text { anchors.verticalCenter: parent.verticalCenter; text: root.modeName(pane.s.mode); color: M3.dim; font.pixelSize: M3.tLabel } }
                    Row { spacing: 6; anchors.verticalCenter: parent.verticalCenter; Rectangle { width: 9; height: 9; radius: 5; anchors.verticalCenter: parent.verticalCenter; color: root.stateColor(pane.s.status) } Text { text: root.stateName(pane.s.status); color: root.stateColor(pane.s.status); font.pixelSize: M3.tLabel; font.weight: Font.Bold } }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: pane.s.time; color: M3.dim; font.pixelSize: M3.tLabel }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: M3.mail(pane.s.account); color: M3.dim; font.pixelSize: M3.tLabel }
                }
            }
            Row {
                id: ops
                anchors.right: parent.right; anchors.rightMargin: 16; y: 20; spacing: 2
                Btn { visible: pane.s.status === "active" && pane.s.label.indexOf("登入") !== 0; text: "終止"; icon: "stop_circle"; kind: "tonal"; danger: true; onClicked: { root.pendingStop = root.openId; stopDlg.open() } }
                IconBtn { visible: root.detailTab === 1; icon: "refresh"; tip: "重新讀取"; onClicked: { root.loadDetail(); root.rawCache = Backend.sessionRaw(root.openId, 300000); root.notify("已重新讀取") } }
                IconBtn { icon: "content_copy"; tip: "複製這筆紀錄"; onClicked: Backend.copyText(JSON.stringify(root.open || {}, null, 2)) }
                IconBtn { icon: "download"; tip: "匯出 JSON"; onClicked: Backend.exportSession(root.openId) }
                IconBtn { visible: pane.s.status !== "active"; icon: "delete"; tip: "刪除紀錄"; danger: true; onClicked: root.askDelete(root.openId) }
            }
            Seg { x: 24; y: 82; small: true; model: ["排版檢視", "原始 JSONL", "CLI 畫面"]; currentIndex: root.detailTab; onPicked: (i) => root.detailTab = i }

            // 排版檢視
            Item {
                id: sheetView
                visible: root.detailTab === 0
                x: 20; y: 126; width: parent.width - 40; height: parent.height - 126 - 14
                readonly property var at: [0.012, 0.115, 0.19, 0.275, 0.74, 0.815, 0.91]
                Repeater {
                    model: ["時間", "類型", "方法", "路徑", "狀態", "耗時", "大小"]
                    delegate: Text { required property var modelData; required property int index; visible: root.detailEvents.length > 0; x: sheetView.width * sheetView.at[index]; y: 4; text: modelData; color: M3.dim; font.pixelSize: M3.tMicro }
                }
                ListView {
                    id: evs
                    y: 26; width: parent.width; height: parent.height - 26 - 24
                    clip: true; boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
                    model: root.detailEvents.length
                    ScrollThumb { parent: evs; target: evs }
                    delegate: Rectangle {
                        id: ev
                        required property int index
                        readonly property var e: root.detailEvents[index] || ({ time: "", kind: "", method: "", path: "", status: 0, ms: 0, size: "" })
                        width: evs.width; height: 32; radius: 14; color: evOver.hovered ? M3.well : "transparent"
                        HoverHandler { id: evOver }
                        Text { x: ev.width * sheetView.at[0]; anchors.verticalCenter: parent.verticalCenter; text: ev.e.time; color: M3.dim; font.pixelSize: M3.tMicro; font.family: M3.mono }
                        Text { x: ev.width * sheetView.at[1]; anchors.verticalCenter: parent.verticalCenter; text: ev.e.kind === "request" ? "請求" : ev.e.kind === "response" ? "回應" : "失敗"; color: ev.e.kind === "failed" ? M3.c.error : M3.dim; font.pixelSize: M3.tMicro }
                        Text { x: ev.width * sheetView.at[2]; anchors.verticalCenter: parent.verticalCenter; text: ev.e.method; color: M3.ink; font.pixelSize: M3.tMicro; font.family: M3.mono; font.weight: Font.Bold }
                        Text { x: ev.width * sheetView.at[3]; width: ev.width * 0.45; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideMiddle; text: ev.e.path || ev.e.url || ""; color: M3.ink; font.pixelSize: M3.tMicro; font.family: M3.mono }
                        Text { x: ev.width * sheetView.at[4]; anchors.verticalCenter: parent.verticalCenter; text: ev.e.status > 0 ? ev.e.status : "無"; color: !(ev.e.status > 0) ? M3.dim : ev.e.status >= 400 ? M3.c.error : M3.c.success; font.pixelSize: M3.tMicro; font.family: M3.mono; font.weight: Font.Bold }
                        Text { x: ev.width * sheetView.at[5]; anchors.verticalCenter: parent.verticalCenter; text: ev.e.ms ? ev.e.ms + " ms" : ""; color: M3.dim; font.pixelSize: M3.tMicro; font.family: M3.mono }
                        Text { x: ev.width * sheetView.at[6]; anchors.verticalCenter: parent.verticalCenter; text: ev.e.size || ""; color: M3.dim; font.pixelSize: M3.tMicro; font.family: M3.mono }
                    }
                }
                Flickable {
                    id: live
                    visible: root.detailEvents.length === 0 && pane.s.lines !== ""
                    width: parent.width; height: parent.height
                    contentHeight: liveText.implicitHeight; clip: true; boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
                    Text { id: liveText; x: 10; width: live.width - 20; textFormat: Text.RichText; text: "<span style='color:" + M3.c.onSurfaceVariant + "'>即時進度（不會存成網路事件）</span><br><br>" + Backend.ansiToHtml(pane.s.lines); color: M3.ink; font.family: M3.mono; font.pixelSize: M3.tMicro; wrapMode: Text.WrapAnywhere }
                }
                Text { visible: root.detailEvents.length === 0 && pane.s.lines === ""; anchors.centerIn: parent; text: pane.s.status === "active" ? "等待網路事件" : "這筆紀錄沒有保留事件"; color: M3.dim; font.pixelSize: M3.tBody }
                Text { visible: root.detailEvents.length > 0; x: 10; anchors.bottom: parent.bottom; text: "共 " + pane.s.events_n + " 個事件" + (pane.s.events_n > root.detailEvents.length ? "，這裡顯示前 " + root.detailEvents.length + " 筆，完整內容請匯出" : ""); color: M3.dim; font.pixelSize: M3.tMicro }
            }

            // 原始資料與命令列畫面共用同一塊終端機底色
            Rectangle {
                visible: root.detailTab > 0
                x: 14; y: 126; width: parent.width - 28; height: parent.height - 126 - 14; radius: M3.inner(M3.rXl, 10)
                color: Backend.settings.terminalBg || "#1e1e1e"
                Flickable {
                    id: cliScroll
                    property bool stick: true
                    x: 20; y: 16; width: parent.width - 40; height: parent.height - 32
                    contentHeight: cliText.implicitHeight; clip: true; boundsBehavior: Flickable.StopAtBounds
                    onMovementEnded: stick = (contentY + height >= contentHeight - 8)
                    onContentHeightChanged: if (root.detailTab === 2 && pane.s.status === "active" && stick) contentY = Math.max(0, contentHeight - height)
                    TextEdit {
                        id: cliText
                        width: cliScroll.width; readOnly: true; selectByMouse: true
                        selectionColor: M3.accent; selectedTextColor: M3.accentInk
                        textFormat: root.detailTab === 2 ? TextEdit.RichText : TextEdit.PlainText
                        text: root.detailTab === 1 ? (root.rawCache !== "" ? root.rawCache : "這筆紀錄沒有原始資料。")
                            : pane.s.lines !== "" ? Backend.ansiToHtml(pane.s.lines) : "<span style='color:#8b949e'>這筆紀錄沒有命令列輸出。由 cool.py 執行的登入、開課程、更新報表才會有。</span>"
                        color: Backend.settings.terminalText || "#d4d4d4"
                        font.family: M3.mono; font.pixelSize: root.detailTab === 2 ? 12 : 11; wrapMode: TextEdit.WrapAnywhere
                    }
                }
                ScrollThumb { target: cliScroll; topGap: 16; bottomGap: 16 }
            }
        }
    }

    Dialog {
        id: stopDlg
        title: "終止這個工作？"; icon: "stop_circle"; preferredWidth: 460
        subtitle: "只會關閉這個工作開的瀏覽器，其他工作不受影響。"
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: stopDlg.close() }
            FillSpacer {}
            Btn { text: "終止"; icon: "stop_circle"; danger: true; onClicked: { Backend.stopSession(root.pendingStop); stopDlg.close() } }
        }
    }
    Dialog {
        id: deleteDlg
        title: "刪除這筆紀錄？"; icon: "delete_forever"; preferredWidth: 460
        subtitle: "事件和原始資料會一起刪除，沒辦法復原。"
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: deleteDlg.close() }
            FillSpacer {}
            Btn { text: "刪除"; icon: "delete"; danger: true; onClicked: { Backend.deleteSession(root.pendingDelete); deleteDlg.close() } }
        }
    }
    Dialog {
        id: bulkDlg
        title: "刪除選取的紀錄？"; icon: "delete_sweep"; preferredWidth: 460
        subtitle: "共 " + root.selected.length + " 筆，刪除後沒辦法復原。"
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: bulkDlg.close() }
            FillSpacer {}
            Btn { text: "全部刪除"; icon: "delete_sweep"; danger: true; onClicked: { Backend.deleteSessions(root.selected); root.selected = []; bulkDlg.close() } }
        }
    }
}
