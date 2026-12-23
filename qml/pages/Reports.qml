import QtQuick
import Cool 1.0
import "../components"

// 報表：本月水球、歷月液柱、明細表格與命令列預覽
Page {
    id: root
    objectName: "pageScroll"
    signal navigate(int page)
    signal notify(string text)
    title: "報表"
    note: Backend.reportBusy ? "正在向 Cool English 取得學習時數" : Backend.reports.length > 0 ? "更新於 " + Backend.reportUpdated.replace("T", " ") : ""

    // ───── 數字 ─────
    // 網站的 platform 已經是總時數（影片＋學習），不能再把影片加一次
    readonly property int threshold: Math.max(1, Backend.settings.reportThreshold || 720)
    readonly property string thresholdText: (threshold / 60).toFixed(threshold % 60 ? 1 : 0) + " 小時"
    readonly property var acc: Backend.accounts.length > 0 ? Backend.accounts[Backend.selected] || null : null
    function sum(key) { return Backend.reports.reduce(function (n, r) { return n + r[key] }, 0) }
    readonly property real totalMinutes: sum("platform")          // 帶小數：秒不能被整數截掉
    readonly property int metCount: Backend.reports.filter(function (r) { return r.platform >= root.threshold }).length
    readonly property var best: Backend.reports.reduce(function (b, r) { return b === null || r.platform > b.platform ? r : b }, null)
    readonly property var byMonth: Backend.reports.slice().sort(function (a, b) { return a.month < b.month ? -1 : 1 })
    readonly property var current: byMonth.length > 0 ? byMonth[byMonth.length - 1] : null
    readonly property real ratio: current ? current.platform / threshold : 0
    // 依設定排序後的顯示順序（表格與命令列預覽共用）
    readonly property bool oldFirst: Backend.settings.reportSort === "oldest"
    readonly property var rows: oldFirst ? byMonth : byMonth.slice().reverse()
    readonly property real most: Math.max(threshold * 1.12, best ? best.platform * 1.04 : 1)
    readonly property bool practiceOn: Backend.settings.showPractice !== false
    property int exportFormat: Backend.settings.exportFormat === "json" ? 1 : Backend.settings.exportFormat === "csv" ? 2 : 0
    property int view: 0
    function monthName(m) { return m.replace("-", " 年 ").replace(" 0", " ") + " 月" }
    function stateOf(r) { return r.platform >= threshold ? "達標" : r.platform >= threshold * 0.9 ? "接近" : "未達" }
    function stateColor(r) { return r.platform >= threshold ? M3.c.success : r.platform >= threshold * 0.9 ? M3.c.warning : M3.c.error }
    function act(what) { if (what === "export") { if (Backend.reports.length > 0) exportDlg.open(); else root.notify("目前沒有報表資料，請先按「更新報表」") } }

    // ───── 點月份：捲到表格那一列，再用使用者選的顏色閃三次 ─────
    property string flashMonth: ""
    property bool flashOn: false
    readonly property color flashColor: Backend.settings.reportFlash || "#ffb300"
    function jump(month) { jumpTo(month) }                         // 供截圖測試呼叫
    function jumpTo(month) {
        var i = rows.findIndex(function (r) { return r.month === month })
        if (i < 0) return
        jumpAnim.stop(); flashAnim.stop(); flashOn = false
        view = 0; flashMonth = month
        var y = table.mapToItem(root.contentItem, 0, i * 46).y, low = -topMargin, high = contentHeight + bottomMargin - height
        pageMove.to = Math.max(low, Math.min(Math.max(low, high), y - (height - 46) / 2))
        jumpAnim.start()
    }
    SequentialAnimation {
        id: jumpAnim
        NumberAnimation { id: pageMove; target: root; property: "contentY"; duration: M3.calm ? 0 : 420; easing.type: Easing.OutCubic }
        ScriptAction { script: flashAnim.start() }
    }
    SequentialAnimation {
        id: flashAnim
        loops: 3
        PropertyAction { target: root; property: "flashOn"; value: true }
        PauseAnimation { duration: 220 }
        PropertyAction { target: root; property: "flashOn"; value: false }
        PauseAnimation { duration: 180 }
    }

    // ───── 命令列配色 ─────
    function styleOf(key) { return Backend.cliStyle(key) }
    function cli(key) { return Backend.settings.cliColors[key] }
    function fgOf(key) { return styleOf(cli(key)).fg }
    // 命令列的一段字：樣式有底色時連底色一起畫，跟終端機看到的一樣
    component CliText: Rectangle {
        property var st: ({ fg: "#d4d4d4" })
        property alias text: words.text
        property alias px: words.font.pixelSize
        property bool bold: true
        property real room: 100000
        readonly property bool filled: st.bg !== null && st.bg !== undefined
        width: words.width + (filled ? 16 : 0); height: words.implicitHeight + (filled ? 6 : 0); radius: 8
        color: filled ? st.bg : "transparent"
        Text { id: words; anchors.centerIn: parent; width: Math.min(implicitWidth, parent.room - (parent.filled ? 16 : 0)); elide: Text.ElideMiddle; color: parent.st.fg; font.family: M3.mono; font.weight: parent.bold ? Font.Bold : Font.Normal }
    }

    actions: [
        Btn { text: "匯出"; icon: "download"; kind: "outlined"; enabled: Backend.reports.length > 0; onClicked: exportDlg.open() },
        Btn { text: "用 CLI 取得"; icon: "terminal"; kind: "tonal"; onClicked: Backend.openReportCli() },
        Btn { text: Backend.reportBusy ? "更新中" : "更新報表"; icon: Backend.reportBusy ? "hourglass_top" : "refresh"; enabled: !Backend.reportBusy; onClicked: Backend.refreshReports() }
    ]

    // ── 帳號 ──
    Flow {
        visible: Backend.accounts.length > 1
        width: parent.width; spacing: 8
        Repeater {
            model: Backend.accounts.length
            delegate: Rectangle {
                id: pick
                required property int index
                readonly property var a: Backend.accounts[index] || ({ name: "", avatar: "" })
                readonly property bool on: Backend.selected === index
                width: pickName.width + 58; height: 42; radius: 21
                color: on ? M3.wash : pickHit.containsMouse ? M3.wellHi : M3.well
                transform: Jelly { target: pick; pressed: pickHit.pressed }
                Behavior on color { ColorAnimation { duration: M3.dShort } }
                AvatarView { x: 5; width: 32; height: 32; radius: 16; anchors.verticalCenter: parent.verticalCenter; source: pick.a.avatar; name: pick.a.name; tint: M3.c.primaryContainer; onTint: M3.c.onPrimaryContainer }
                Text { id: pickName; x: 45; anchors.verticalCenter: parent.verticalCenter; text: pick.a.name; color: pick.on ? M3.accent : M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                MouseArea { id: pickHit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Backend.select(pick.index) }
            }
        }
    }
    Rectangle {
        visible: Backend.reportError !== ""
        width: parent.width; height: oops.height + 26; radius: 26; color: M3.alpha(M3.c.error, 0.13)
        Icon { x: 18; anchors.verticalCenter: parent.verticalCenter; name: "error"; size: 22; color: M3.c.error }
        Text { id: oops; x: 50; width: parent.width - 74; anchors.verticalCenter: parent.verticalCenter; wrapMode: Text.WordWrap; text: "更新失敗：" + Backend.reportError.replace(/。$/, "") + "。" + (Backend.reports.length > 0 ? "畫面上是上次成功取得的資料。" : ""); color: M3.ink; font.pixelSize: M3.tBody }
    }

    Sheet {
        visible: Backend.reports.length === 0
        width: parent.width; height: 380
        EmptyState {
            anchors.verticalCenter: parent.verticalCenter
            title: "還沒有學習時數"
            desc: root.acc ? "按「更新報表」，就會用「" + root.acc.name + "」的登入狀態向 Cool English 取得每個月的時間。" : "先到帳號頁登入，再回來更新報表。"
            actionText: root.acc ? "更新報表" : "連結帳號"
            onAction: root.acc ? Backend.refreshReports() : root.navigate(1)
        }
    }

    Grid {
        visible: Backend.reports.length > 0
        width: parent.width; spacing: M3.gapLg; columns: root.slim ? 1 : 2

        // ── 本月水球 ──
        Sheet {
            id: hero
            width: root.slim ? parent.width : Math.round((parent.width - M3.gapLg) * 0.58); height: 236
            Tank {
                id: ball
                x: 22; y: 22; width: 192; height: 192; radius: 96; wall: 7
                value: root.ratio
                ink: [
                    Text {
                        id: pct
                        x: 34 + (ball.width - width - 22) / 2; y: 34 + (ball.height - height) / 2 - 2
                        text: Math.floor(root.ratio * 100); font.family: M3.display; font.pixelSize: text.length > 2 ? 66 : 84; renderType: Text.NativeRendering
                    },
                    Text { anchors.left: pct.right; anchors.leftMargin: 3; y: 34 + ball.height / 2 + 2; text: "%"; font.pixelSize: 24; font.weight: Font.Bold }
                ]
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: ball.poke(0.9) }
            }
            Column {
                x: 244; width: parent.width - 244 - 28; anchors.verticalCenter: parent.verticalCenter; spacing: 9
                Item {
                    width: parent.width; height: 26
                    Text { anchors.verticalCenter: parent.verticalCenter; text: root.current ? root.monthName(root.current.month) : ""; color: M3.dim; font.pixelSize: M3.tBodyLg; font.weight: Font.Bold }
                    Chip {
                        anchors.right: parent.right
                        readonly property bool ok: root.ratio >= 1
                        text: ok ? "本月達標" : "還沒達標"; icon: ok ? "verified" : "pending"
                        tone: M3.alpha(ok ? M3.c.success : M3.c.error, 0.14); onTone: ok ? M3.c.success : M3.c.error
                    }
                }
                Text { width: parent.width; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 18; text: root.current ? M3.hm(root.current.platform) : ""; color: M3.ink; font.pixelSize: M3.fontBase + 24; font.weight: Font.Bold }
                Text { text: root.ratio >= 1 ? "已經超過門檻 " + M3.hm(root.current ? root.current.platform - root.threshold : 0) : "離 " + root.thresholdText + "還差 " + M3.hm(root.current ? root.threshold - root.current.platform : 0); color: M3.dim; font.pixelSize: M3.tBody }
                Item { width: 1; height: 1 }
                Row {
                    id: parts
                    spacing: hero.width < 640 ? 14 : 22
                    Repeater {
                        model: root.current ? [{ t: "影片", v: root.current.video, c: M3.deep }, { t: "學習", v: root.current.practice, c: M3.lite }] : []
                        delegate: Row {
                            required property var modelData
                            spacing: 8
                            Rectangle { width: 12; height: 12; radius: 6; anchors.verticalCenter: parent.verticalCenter; color: parent.modelData.c }
                            Text { text: parent.modelData.t; color: M3.dim; font.pixelSize: M3.tBody }
                            Text { text: hero.width < 640 ? M3.hmShort(parent.modelData.v) : M3.hm(parent.modelData.v); color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                        }
                    }
                }
            }
        }

        // ── 全部加起來 ──
        Sheet {
            width: root.slim ? parent.width : parent.width - hero.width - M3.gapLg; height: 236
            Column {
                x: 28; y: 24; width: parent.width - 56; spacing: 11
                Text { text: Backend.reports.length + " 個月加起來"; color: M3.dim; font.pixelSize: M3.tBodyLg; font.weight: Font.Bold }
                Text { width: parent.width; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 16; text: M3.hm(root.totalMinutes); color: M3.ink; font.pixelSize: M3.fontBase + 14; font.weight: Font.Bold }
                Repeater {
                    model: [{ t: "影片", k: "video", c: M3.deep }, { t: "學習", k: "practice", c: M3.lite }]
                    delegate: Item {
                        required property var modelData
                        width: parent.width; height: 22
                        Text { anchors.verticalCenter: parent.verticalCenter; text: parent.modelData.t; color: M3.dim; font.pixelSize: M3.tLabel }
                        Tube { x: 44; width: parent.width - 44 - 158; height: 12; anchors.verticalCenter: parent.verticalCenter; value: root.sum(parent.modelData.k) / Math.max(1, root.totalMinutes); lo: parent.modelData.c; hi: parent.modelData.c }
                        Text { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: M3.hm(root.sum(parent.modelData.k)); color: M3.ink; font.pixelSize: M3.tLabel; font.weight: Font.Bold }
                    }
                }
                Row {
                    id: twoFacts
                    width: parent.width; spacing: 10
                    Repeater {
                        model: [{ a: "最多的一個月", b: root.best ? root.monthName(root.best.month).replace(/^\d+ 年 /, "") + "，" + M3.hmShort(root.best.platform) : "" }, { a: "達標月份", b: root.metCount + " / " + Backend.reports.length }]
                        delegate: Rectangle {
                            required property var modelData
                            required property int index
                            width: index === 0 ? twoFacts.width * 0.62 - 5 : twoFacts.width * 0.38 - 5; height: 54; radius: 20; color: M3.well
                            Column {
                                x: 16; anchors.verticalCenter: parent.verticalCenter; spacing: 1
                                Text { text: modelData.a; color: M3.dim; font.pixelSize: M3.tMicro }
                                Text { text: modelData.b; color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                            }
                        }
                    }
                }
            }
        }
    }

    // ── 歷月液柱 ──
    Sheet {
        id: chart
        visible: Backend.reports.length > 0
        width: parent.width; height: 312
        property int hot: -1
        readonly property var show: root.byMonth[hot >= 0 ? hot : root.byMonth.length - 1] || null
        Text { x: 28; y: 24; text: chart.hot >= 0 && chart.show ? root.monthName(chart.show.month) : "每月學習時間"; color: M3.ink; font.pixelSize: M3.tBodyLg + 1; font.weight: Font.Bold }
        Row {
            anchors.right: parent.right; anchors.rightMargin: 28; y: 25; spacing: 18
            Repeater {
                model: chart.show ? [{ c: "transparent", t: "總時數", v: chart.show.platform }, { c: M3.lite, t: "學習", v: chart.show.practice }, { c: M3.deep, t: "影片", v: chart.show.video }] : []
                delegate: Row {
                    required property var modelData
                    required property int index
                    spacing: 7
                    Rectangle { visible: index > 0; width: 11; height: 11; radius: 6; color: modelData.c; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: modelData.t; color: M3.dim; font.pixelSize: M3.tLabel; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: M3.hmShort(modelData.v); color: M3.ink; font.pixelSize: M3.tLabel; font.weight: Font.Bold; anchors.verticalCenter: parent.verticalCenter }
                }
            }
        }
        // 刻度：最高值與門檻
        Text {
            visible: Backend.settings.showThreshold !== false
            x: 24; width: 34; horizontalAlignment: Text.AlignRight
            y: strip.y + (strip.height - 28) * (1 - root.threshold / root.most) - height / 2
            text: (root.threshold / 60).toFixed(root.threshold % 60 ? 1 : 0) + "h"; color: Backend.settings.reportWarning || M3.c.error; font.pixelSize: M3.tMicro; font.weight: Font.Bold
        }
        // 每個月固定最小寬度；月份多到放不下時左右滑動（拖曳或滾輪）
        Flickable {
            id: strip
            x: 66; y: 66; width: parent.width - 66 - 24; height: parent.height - 66 - 20
            readonly property real slot: Math.max(58, width / Math.max(1, root.byMonth.length))
            contentWidth: slot * root.byMonth.length; contentHeight: height
            flickableDirection: Flickable.HorizontalFlick; boundsBehavior: Flickable.StopAtBounds; clip: contentWidth > width + 1
            function showCurrent() { contentX = Math.max(0, contentWidth - width) }      // 一開始讓本月在畫面內
            onContentWidthChanged: Qt.callLater(showCurrent)
            onWidthChanged: Qt.callLater(showCurrent)
            Row {
                height: strip.height
                Repeater {
                    model: root.byMonth
                    delegate: Item {
                        id: mon
                        required property var modelData
                        required property int index
                        readonly property bool last: index === root.byMonth.length - 1
                        width: strip.slot; height: strip.height
                        Tube {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: Math.min(46, parent.width - 16); height: parent.height - 28; vertical: true
                            value: mon.modelData.platform / root.most
                            part: mon.modelData.video / root.most
                            mark: Backend.settings.showThreshold !== false ? root.threshold / root.most : 0
                            markColor: Backend.settings.reportWarning ? Backend.settings.reportWarning : M3.c.error
                            opacity: chart.hot < 0 || chart.hot === mon.index ? 1 : 0.5
                            Behavior on opacity { NumberAnimation { duration: M3.dShort } }
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom
                            text: Number(mon.modelData.month.substring(5)) + "月"
                            color: mon.modelData.platform < root.threshold ? M3.c.error : mon.last ? M3.accent : M3.dim; font.pixelSize: M3.tMicro; font.weight: mon.last ? Font.Bold : Font.Normal
                        }
                        MouseArea { anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onEntered: chart.hot = mon.index; onExited: if (chart.hot === mon.index) chart.hot = -1; onClicked: root.jumpTo(mon.modelData.month) }
                    }
                }
            }
        }
        // 滾輪轉成左右捲動；沒有超出時讓事件繼續捲整頁
        MouseArea {
            anchors.fill: strip; acceptedButtons: Qt.NoButton
            onWheel: (w) => {
                var max = strip.contentWidth - strip.width
                if (max <= 1) { w.accepted = false; return }
                strip.contentX = Math.max(0, Math.min(max, strip.contentX - (w.angleDelta.x !== 0 ? w.angleDelta.x : w.angleDelta.y)))
            }
        }
    }

    // ── 明細／命令列預覽 ──
    Sheet {
        visible: Backend.reports.length > 0
        width: parent.width; height: 78 + (root.view === 0 ? 34 + table.height : term.height + 8) + 14
        Seg { x: 18; y: 18; model: ["每月明細", "命令列預覽"]; currentIndex: root.view; onPicked: (i) => root.view = i }
        Row {
            anchors.right: parent.right; anchors.rightMargin: 18; y: 18; spacing: 4
            Btn { text: root.oldFirst ? "舊的在前" : "新的在前"; icon: "swap_vert"; kind: "text"; onClicked: Backend.updateSetting("reportSort", root.oldFirst ? "newest" : "oldest") }
            Btn { visible: root.view === 1; text: "調整命令列配色"; icon: "palette"; kind: "text"; onClicked: root.navigate(6) }
        }

        Item {
            visible: root.view === 0
            x: 10; y: 78; width: parent.width - 20; height: 34 + table.height
            // 窄的時候不畫進度條，只留百分比，兩欄時間才不會擠在一起
            readonly property var col: root.slim ? (root.practiceOn ? [0.015, 0.13, 0.345, 0.465, 0.685, 0.895] : [0.015, 0.16, 0.42, 0.58, 0.58, 0.86])
                                                 : (root.practiceOn ? [0.015, 0.13, 0.31, 0.52, 0.70, 0.88] : [0.015, 0.15, 0.36, 0.62, 0.62, 0.86])
            id: grid
            Repeater {
                model: [{ t: "月份", i: 0 }, { t: root.slim ? "總時數" : "總時數（停留平台）", i: 1 }, { t: root.slim ? "達成" : "離門檻多近", i: 2 }, { t: "影片", i: 3 }, { t: "學習", i: 4 }, { t: "狀態", i: 5 }]
                delegate: Text { required property var modelData; visible: modelData.i !== 4 || root.practiceOn; x: grid.width * grid.col[modelData.i]; y: 6; text: modelData.t; color: M3.dim; font.pixelSize: M3.tLabel }
            }
            Column {
                id: table
                y: 34; width: parent.width
                Repeater {
                    model: root.rows
                    delegate: Rectangle {
                        id: row
                        required property var modelData
                        readonly property bool cur: root.current !== null && modelData.month === root.current.month
                        width: table.width; height: 46; radius: 22
                        color: cur ? M3.wash : over.hovered ? M3.well : "transparent"
                        HoverHandler { id: over }
                        Rectangle { anchors.fill: parent; radius: parent.radius; visible: root.flashOn && root.flashMonth === row.modelData.month; color: root.flashColor; opacity: 0.7 }
                        Text { x: grid.width * grid.col[0]; anchors.verticalCenter: parent.verticalCenter; text: row.modelData.month; color: row.cur ? M3.accent : M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                        Text { x: grid.width * grid.col[1]; anchors.verticalCenter: parent.verticalCenter; text: row.modelData.platformText || M3.hm(row.modelData.platform); color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                        Tube { visible: !root.slim; x: grid.width * grid.col[2]; width: grid.width * 0.12; height: 11; anchors.verticalCenter: parent.verticalCenter; value: row.modelData.platform / root.threshold }
                        Text { x: grid.width * (grid.col[2] + (root.slim ? 0 : 0.128)); anchors.verticalCenter: parent.verticalCenter; text: Math.floor(row.modelData.platform / root.threshold * 100) + "%"; color: M3.dim; font.pixelSize: M3.tLabel }
                        Text { x: grid.width * grid.col[3]; anchors.verticalCenter: parent.verticalCenter; text: row.modelData.videoText || M3.hm(row.modelData.video); color: M3.dim; font.pixelSize: M3.tBody }
                        Text { visible: root.practiceOn; x: grid.width * grid.col[4]; anchors.verticalCenter: parent.verticalCenter; text: row.modelData.practiceText || M3.hm(row.modelData.practice); color: M3.dim; font.pixelSize: M3.tBody }
                        Row {
                            x: grid.width * grid.col[5]; anchors.verticalCenter: parent.verticalCenter; spacing: 7
                            Rectangle { width: 9; height: 9; radius: 5; anchors.verticalCenter: parent.verticalCenter; color: root.stateColor(row.modelData) }
                            Text { text: root.stateOf(row.modelData); color: root.stateColor(row.modelData); font.pixelSize: M3.tBody; font.weight: Font.Bold }
                        }
                    }
                }
            }
        }

        // 命令列版的樣子：底色用終端機的設定，文字用命令列配色
        Rectangle {
            id: term
            visible: root.view === 1
            x: 14; y: 78; width: parent.width - 28; height: lines.height + 40; radius: M3.inner(M3.rXl, 10)
            color: Backend.settings.terminalBg || "#1e1e1e"
            readonly property color plain: Backend.settings.terminalText || "#d4d4d4"
            readonly property int px: root.slim ? M3.tLabel - 1 : M3.tLabel
            readonly property var at: [0, 0.12, 0.31, 0.50, 0.69, 0.93]
            Column {
                id: lines
                x: 24; y: 20; width: parent.width - 48; spacing: 3
                CliText { st: root.styleOf(root.cli("titleText")); text: "═══ 學習時間 " + (root.acc ? root.acc.name : "") + " ═══"; px: term.px + 1; room: lines.width }
                Rectangle { width: parent.width; height: 2; radius: 1; color: root.fgOf("title"); opacity: 0.7 }
                Item {
                    width: parent.width; height: 26
                    Repeater {
                        model: ["月份", "停留", "影片", "學習", "總時數", "狀態"]
                        delegate: CliText { required property var modelData; required property int index; x: lines.width * term.at[index]; anchors.verticalCenter: parent.verticalCenter; st: root.styleOf(root.cli("header")); text: modelData; px: term.px }
                    }
                }
                Rectangle { width: parent.width; height: 1; color: root.fgOf("sep"); opacity: 0.6 }
                Repeater {
                    model: root.rows
                    delegate: Rectangle {
                        id: ln
                        required property var modelData
                        readonly property bool ok: modelData.platform >= root.threshold
                        readonly property bool cur: root.current !== null && modelData.month === root.current.month
                        readonly property var st: cur ? root.styleOf(root.cli("current")) : !ok ? root.styleOf(root.cli("below")) : null
                        readonly property bool filled: st !== null && st.bg !== null && st.bg !== undefined
                        width: lines.width; height: 27; radius: 9
                        color: filled ? st.bg : "transparent"
                        readonly property color fg: st !== null ? st.fg : term.plain
                        Repeater {
                            model: [ln.modelData.month, ln.modelData.platformText || M3.hmShort(ln.modelData.platform), ln.modelData.videoText || M3.hmShort(ln.modelData.video),
                                    ln.modelData.practiceText || M3.hmShort(ln.modelData.practice), ln.modelData.platformText || M3.hmShort(ln.modelData.platform), ln.ok ? "OK" : "!!"]
                            delegate: Text { required property var modelData; required property int index; x: lines.width * term.at[index] + (index === 0 ? 8 : 0); anchors.verticalCenter: parent.verticalCenter; text: modelData; color: ln.fg; font.family: M3.mono; font.pixelSize: term.px; font.weight: index > 3 ? Font.Bold : Font.Normal }
                        }
                    }
                }
                Rectangle { width: parent.width; height: 1; color: root.fgOf("sep"); opacity: 0.6 }
                Item { width: 1; height: 2 }
                CliText { st: root.styleOf(root.cli("header")); text: "合計 " + M3.hm(root.totalMinutes) + "，達標 " + root.metCount + "/" + Backend.reports.length + "，門檻 " + root.thresholdText; px: term.px; room: lines.width }
                CliText { st: root.styleOf(root.cli("url")); text: Backend.reportSource !== "" ? Backend.reportSource : "還沒取得報表來源網址"; bold: false; px: term.px - 1; room: lines.width }
            }
        }
    }
    Text {
        visible: Backend.reports.length > 0
        x: 12; width: parent.width - 24; elide: Text.ElideMiddle
        text: "資料來源 " + (Backend.reportSource || "Cool English"); color: M3.dim; font.pixelSize: M3.tLabel
    }

    Dialog {
        id: exportDlg
        title: "匯出學習報表"; icon: "download"; preferredWidth: 500
        subtitle: "檔案會存在匯出資料夾，到「設定、隱私與更新」可以打開它。"
        Seg { model: ["文字檔", "JSON", "CSV"]; currentIndex: root.exportFormat; onPicked: (i) => root.exportFormat = i }
        Pref {
            title: "包含影片時間"; desc: "關掉之後，匯出的檔案不會有影片那一欄"
            Toggle { checked: Backend.settings.reportIncludeVideo !== false; onToggled: (v) => Backend.updateSetting("reportIncludeVideo", v) }
        }
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: exportDlg.close() }
            FillSpacer {}
            Btn {
                text: "匯出"; icon: "download"
                onClicked: {
                    exportDlg.close()
                    Backend.updateSetting("exportFormat", ["cli", "json", "csv"][root.exportFormat])
                    Backend.exportReport(["txt", "json", "csv"][root.exportFormat])
                }
            }
        }
    }
}
