import QtQuick
import Cool 1.0
import "../components"

// 工作台：本月時數是一整缸水，水位就是離門檻還有多遠
Page {
    id: root
    objectName: "pageScroll"
    signal navigate(int page)
    signal ask(int page, string what)
    signal notify(string text)
    signal openTerminal()

    // ───────── 資料 ─────────
    readonly property bool fresh: Backend.accounts.length === 0              // 第一次使用：先帶去連結帳號
    function fetch() { if (fresh) { ask(1, "add"); return } navigate(3); Backend.refreshReports() }
    readonly property var acc: Backend.accounts.length > 0 ? Backend.accounts[Backend.selected] || null : null
    readonly property var latest: Backend.reports.slice().sort(function (a, b) { return a.month < b.month ? 1 : -1 })[0] || null
    readonly property real monthMin: latest ? latest.platform : 0            // 停留平台的時間已經包含影片
    readonly property int threshold: Math.max(1, Backend.settings.reportThreshold || 720)
    readonly property real ratio: monthMin / threshold
    readonly property var recentCourses: Backend.courses.slice().sort(function (a, b) {
        var x = a.openedAt || "", y = b.openedAt || ""
        return x === y ? b.opens - a.opens : x < y ? 1 : -1
    })
    readonly property int totalOpens: Backend.courses.reduce(function (n, c) { return n + c.opens }, 0)
    readonly property int categoryCount: { var seen = {}; Backend.courses.forEach(function (c) { seen[c.category] = 1 }); return Object.keys(seen).length }
    readonly property int validCount: Backend.accounts.filter(function (a) { return a.cookie === "valid" }).length
    readonly property int expiredCount: Backend.accounts.filter(function (a) { return a.cookie === "expired" }).length
    readonly property int running: Backend.sessions.filter(function (s) { return s.status === "active" }).length
    readonly property int eventCount: Backend.sessions.reduce(function (n, s) { return n + s.events.length }, 0)

    property date now: new Date()
    Timer { interval: 5000; running: root.visible; repeat: true; triggeredOnStart: true; onTriggered: root.now = new Date() }
    readonly property string dateText: (Backend.settings.dateFormat === "short" ? Qt.formatDate(now, "M/d") : Qt.formatDate(now, "yyyy 年 M 月 d 日"))
        + " 星期" + "日一二三四五六".charAt(now.getDay()) + "　" + Qt.formatTime(now, Backend.settings.hour24 === false ? "hh:mm AP" : "hh:mm")
    readonly property string greeting: { var h = now.getHours(); return h < 5 ? "夜深了" : h < 11 ? "早安" : h < 14 ? "午安" : h < 18 ? "下午好" : "晚安" }
    readonly property var taglines: [
        "帳號、課程和學習進度都只存在這台電腦裡。",
        "每天一點點，月底就是一大步。",
        "先整理好課程連結，就能一次開啟整組。",
        "密碼和 Cookie 用 Windows 加密保存，不會離開這台電腦。",
        "報表一鍵更新，沒達標的月份會標出來。",
        "終端機和這裡共用同一份資料，兩邊改動即時同步。",
        "課程可以在背景開啟，要停的時候到網路頁停止。",
        "固定時段、固定份量，比一次衝刺更穩。"
    ]
    // 左右兩欄同一排的卡片一樣高
    readonly property real rowA: Math.max(318, 74 + Math.min(4, recentCourses.length) * 58 + 12)
    readonly property real rowB: 74 + 14 + Math.max(46, Math.min(4, Backend.sessions.length) * 46, Math.min(4, Backend.accounts.length) * 54)
    readonly property string tagline: taglines[Math.floor((now - new Date(now.getFullYear(), 0, 0)) / 86400000) % taglines.length]

    // ───────── 版面 ─────────
    Tank {
        id: tank
        width: parent.width; height: Math.max(270, Math.min(340, root.height * 0.425))
        value: root.ratio >= 1 ? 0.965 : root.ratio * (1 - (headBand - wall) / inner)      // 達標前水面停在標題下面，字才看得清楚
        readonly property real headBand: 36 + (M3.tTitle + 2) * 1.35 + (M3.tBody + 1) * 1.5

        // 進頁時數字從 0 滾到實際值，水同時升上來
        property real shownMin: 0
        Behavior on shownMin { NumberAnimation { duration: M3.calm ? 0 : 1500; easing.type: Easing.OutExpo } }
        Component.onCompleted: { shownMin = Qt.binding(function () { return root.monthMin }); poke(0.9) }
        Connections { target: root; function onVisibleChanged() { if (root.visible) tank.poke(0.45) } }

        readonly property int secs: Math.round(shownMin * 60)
        readonly property var parts: [Math.floor(secs / 3600), Math.floor(secs / 60) % 60, secs % 60]
        readonly property real side: width < 1180 ? 282 : 300            // 右側留給按鈕與寵物
        readonly property real px: Math.min(height * 0.72, (width - side - 60) / 4.22)

        ink: [
            Text { x: 34 + 40; y: 34 + 28; text: root.greeting + "，" + (root.acc ? root.acc.name : "朋友"); font.pixelSize: M3.tTitle + 2; font.weight: Font.Bold },
            Text {
                x: 34 + 40; y: 34 + 32 + (M3.tTitle + 2) * 1.35; font.pixelSize: M3.tBody + 1; opacity: 0.82
                text: root.fresh ? "先連結 Cool English 帳號，就能看到這個月的時數"
                    : !root.latest ? "還沒有這個月的時數，先取得報表吧"
                    : root.ratio >= 1 ? "這個月已經滿 " + (root.threshold / 60).toFixed(root.threshold % 60 ? 1 : 0) + " 小時，達標了"
                    : "已經 " + Math.floor(root.ratio * 100) + "%，再 " + M3.hm(root.threshold - root.monthMin) + "就滿 " + (root.threshold / 60).toFixed(root.threshold % 60 ? 1 : 0) + " 小時"
            },
            Text { anchors.right: parent.right; anchors.rightMargin: 34 + 40; y: 34 + 32; text: root.dateText; font.pixelSize: M3.tBody; opacity: 0.82 },
            Row {
                x: 34 + 36; y: tank.height + 34 - tank.px * 1.115 - 4 - Math.max(0, 18 - tank.px * 0.08)      // 字小的時候離底遠一點
                Repeater {
                    model: tank.parts.length
                    delegate: Row {
                        id: unit
                        required property int index
                        readonly property int v: tank.parts[index] === undefined ? 0 : tank.parts[index]
                        spacing: tank.px * 0.035; rightPadding: tank.px * 0.11
                        Text { id: digits; text: (unit.v < 10 ? "0" : "") + unit.v; font.family: M3.display; font.pixelSize: tank.px; renderType: Text.NativeRendering }
                        Text { anchors.baseline: digits.baseline; text: ["時", "分", "秒"][unit.index]; font.family: M3.display; font.pixelSize: Math.round(tank.px * 0.165); renderType: Text.NativeRendering }
                    }
                }
            }
        ]

        // 浮在水面上的寵物：跟著波浪起伏，點一下會跳水。位置跟著水位換，不會擋到數字：
        // 水還很淺就坐在按鈕上等，一半時浮在數字右邊，快滿時浮在數字上方
        PetView {
            id: pet
            visible: Backend.settings.petEnabled !== false && tank.width > 1100
            width: 80; height: 64
            property real drift: 0
            property real hop: 0
            readonly property real seat: tank.height - 26 - minor.height - 8 - main.height      // 主按鈕的上緣
            readonly property bool shallow: tank.level > seat
            readonly property bool full: tank.level < tank.height - tank.px * 0.92 - 14        // 浮著也碰不到數字
            property real sit: shallow ? 1 : 0
            property real spot: shallow ? tank.width - 26 - main.width / 2 : full ? tank.width - tank.side - 40 : tank.width - tank.side / 2
            Behavior on sit { NumberAnimation { duration: M3.calm ? 0 : 620; easing.type: Easing.InOutCubic } }
            Behavior on spot { NumberAnimation { duration: M3.calm ? 0 : 1400; easing.type: Easing.InOutCubic } }
            property real cx: spot + (1 - sit) * 26 * Math.sin(tank.t * 0.22)
            x: cx - width / 2
            y: (1 - sit) * (tank.surface(cx) + 13) + sit * (seat + 3) - height - hop - 30 * Math.sin(Math.PI * sit)
            rotation: (tank.surface(cx + 26) - tank.surface(cx - 26)) * 0.9 * (1 - sit)
            action: hop > 2 ? "happy" : sit > 0.5 ? "sit" : tank.energy > 0.5 ? "happy" : tank.energy > 0.02 ? "idle" : "sit"
            frame: Math.floor(tank.t * 2.2)
            flip: true
            SequentialAnimation {
                id: dive
                NumberAnimation { target: pet; property: "hop"; to: 46; duration: 240; easing.type: Easing.OutQuad }
                NumberAnimation { target: pet; property: "hop"; to: -16; duration: 230; easing.type: Easing.InQuad }
                ScriptAction { script: { tank.poke(1); tank.tilt = 16 } }
                NumberAnimation { target: pet; property: "hop"; to: 0; duration: 700; easing.type: Easing.OutElastic }
            }
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: if (M3.calm) tank.poke(1); else dive.restart() }
        }

        // 右下角的動作：在水裡是亮字，露出水面就換成墨色
        Column {
            anchors.right: parent.right; anchors.rightMargin: 26; anchors.bottom: parent.bottom; anchors.bottomMargin: 26
            spacing: 8
            Item {
                id: main
                anchors.right: parent.right
                width: mainRow.width + 40; height: 46
                transform: Jelly { target: main; pressed: mainHit.pressed }
                Milk { anchors.fill: parent; radius: 23; lift: 12 }
                Row {
                    id: mainRow
                    anchors.centerIn: parent; spacing: 8
                    Icon { anchors.verticalCenter: parent.verticalCenter; name: root.fresh ? "person_add" : Backend.reportBusy ? "hourglass_top" : "download"; size: 21; color: M3.accent }
                    Text { anchors.verticalCenter: parent.verticalCenter; text: root.fresh ? "連結帳號" : "取得本月報表"; color: M3.ink; font.pixelSize: M3.tBody + 1; font.weight: Font.Bold }
                }
                StateLayer { id: mainHit; anchors.fill: parent; radius: 23; onClicked: root.fetch() }
            }
            Row {
                id: minor
                anchors.right: parent.right; spacing: 8
                readonly property bool wet: tank.level < tank.height - 26 - height * 0.6
                readonly property color fg: wet ? M3.accentInk : M3.ink
                Repeater {
                    model: [{ t: "新增課程", i: "add_link" }, { t: "終端機", i: "terminal" }]
                    delegate: Rectangle {
                        id: pill
                        required property var modelData
                        required property int index
                        width: pillRow.width + 28; height: 38; radius: 19
                        color: M3.alpha(minor.fg, pillHit.containsMouse ? 0.26 : 0.16)
                        Behavior on color { ColorAnimation { duration: M3.dShort } }
                        transform: Jelly { target: pill; pressed: pillHit.pressed }
                        Row {
                            id: pillRow
                            anchors.centerIn: parent; spacing: 6
                            Icon { anchors.verticalCenter: parent.verticalCenter; name: pill.modelData.i; size: 18; color: minor.fg }
                            Text { anchors.verticalCenter: parent.verticalCenter; text: pill.modelData.t; color: minor.fg; font.pixelSize: M3.tLabel; font.weight: Font.Bold }
                        }
                        MouseArea { id: pillHit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: pill.index === 0 ? root.ask(2, "add") : root.openTerminal() }
                    }
                }
            }
        }
    }

    Grid {
        id: beads
        width: parent.width; spacing: M3.gap; columns: root.slim ? 2 : 4
        readonly property real w: (width - spacing * (columns - 1)) / columns
        readonly property bool tight: w < 280
        Bead { width: beads.w; icon: "group"; value: "" + Backend.accounts.length; label: "個帳號"; alert: root.expiredCount > 0; note: root.expiredCount > 0 ? root.expiredCount + " 個要重新登入" : root.validCount + " 個登入有效"; onClicked: root.navigate(1) }
        Bead { width: beads.w; icon: "menu_book"; value: "" + Backend.courses.length; label: "個課程網址"; note: (beads.tight ? "" : root.categoryCount + " 個分類，") + "開過 " + root.totalOpens + " 次"; onClicked: root.navigate(2) }
        Bead { width: beads.w; icon: "monitoring"; value: "" + Backend.reports.length; label: "個月報表"; note: root.latest ? (beads.tight ? "影片 " : "本月影片 ") + M3.hmShort(root.latest.video) : "還沒取得"; onClicked: root.navigate(3) }
        Bead { width: beads.w; icon: "lan"; value: "" + Backend.sessions.length; label: "筆網路紀錄"; note: root.running > 0 ? root.running + " 筆執行中" : Backend.sessions.length > 0 ? "最近 " + Backend.sessions[0].time : root.eventCount + " 個事件"; onClicked: root.navigate(4) }
    }

    Grid {
        width: parent.width; spacing: M3.gapLg; columns: root.slim ? 1 : 2

        Column {
            id: leftCol
            width: root.slim ? parent.width : Math.round((parent.width - M3.gapLg) * 0.61); spacing: M3.gapLg

            // ── 每月時間 ──
            Sheet {
                id: months
                width: parent.width; height: root.rowA
                property int hot: -1
                readonly property int cap: Math.max(6, Math.floor((width - 48) / 48))
                readonly property var rows: Backend.reports.slice().sort(function (a, b) { return a.month < b.month ? -1 : 1 }).slice(-cap)
                readonly property real most: Math.max(root.threshold * 1.12, rows.reduce(function (m, r) { return Math.max(m, r.platform) }, 1) * 1.04)
                readonly property var pick: rows[hot >= 0 ? hot : rows.length - 1] || null

                Text { x: 28; y: 24; text: months.pick ? months.hot >= 0 ? months.pick.month.replace("-", " 年 ") + " 月" : "每月學習時間" : "每月學習時間"; color: M3.ink; font.pixelSize: M3.tBodyLg + 1; font.weight: Font.Bold }
                Row {
                    anchors.right: parent.right; anchors.rightMargin: 28; y: 25; spacing: 18
                    visible: months.pick !== null
                    Repeater {
                        model: [{ c: M3.lite, t: "平台", k: "platform" }, { c: M3.deep, t: "其中影片", k: "video" }]
                        delegate: Row {
                            required property var modelData
                            spacing: 7
                            Rectangle { width: 11; height: 11; radius: 6; color: modelData.c; anchors.verticalCenter: parent.verticalCenter }
                            Text { text: modelData.t; color: M3.dim; font.pixelSize: M3.tLabel; anchors.verticalCenter: parent.verticalCenter }
                            Text { text: M3.hmShort(months.pick ? months.pick[modelData.k] : 0); color: M3.ink; font.pixelSize: M3.tLabel; font.weight: Font.Bold; anchors.verticalCenter: parent.verticalCenter }
                        }
                    }
                }
                Row {
                    id: tubes
                    x: 24; y: 66; width: parent.width - 48; height: parent.height - 66 - 20
                    Repeater {
                        model: months.rows
                        delegate: Item {
                            id: mon
                            required property var modelData
                            required property int index
                            readonly property bool low: modelData.platform < root.threshold
                            readonly property bool last: index === months.rows.length - 1
                            width: tubes.width / months.rows.length; height: tubes.height
                            Tube {
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: Math.min(38, parent.width - 12); height: parent.height - 28
                                vertical: true
                                value: mon.modelData.platform / months.most
                                part: mon.modelData.video / months.most
                                mark: Backend.settings.showThreshold !== false ? root.threshold / months.most : 0
                                markColor: Backend.settings.reportWarning ? Backend.settings.reportWarning : M3.c.error
                                opacity: months.hot < 0 || months.hot === mon.index ? 1 : 0.5
                                Behavior on opacity { NumberAnimation { duration: M3.dShort } }
                            }
                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom
                                text: Number(mon.modelData.month.substring(5)) + "月"
                                color: mon.low ? M3.c.error : mon.last ? M3.accent : M3.dim
                                font.pixelSize: M3.tMicro; font.weight: mon.last || mon.low ? Font.Bold : Font.Normal
                            }
                            MouseArea { anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onEntered: months.hot = mon.index; onExited: if (months.hot === mon.index) months.hot = -1; onClicked: root.navigate(3) }
                        }
                    }
                }
                EmptyState { visible: months.rows.length === 0; anchors.verticalCenter: parent.verticalCenter; title: "還沒有學習時數"; desc: root.fresh ? "連結帳號之後，每個月的時間會出現在這裡。" : "取得報表後，每個月的時間會出現在這裡。"; actionText: root.fresh ? "連結帳號" : "取得報表"; onAction: root.fetch() }
            }

            // ── 最近的網路紀錄 ──
            Sheet {
                width: parent.width; height: root.rowB
                SectionTitle { x: 28; y: 20; width: parent.width - 46; title: "最近的網路紀錄"; Btn { text: "看全部"; kind: "text"; small: true; onClicked: root.navigate(4) } }
                Text { visible: Backend.sessions.length === 0; x: 28; y: 80; text: "開啟課程或更新報表後，過程會記在這裡。"; color: M3.dim; font.pixelSize: M3.tBody }
                Column {
                    x: 14; y: 68; width: parent.width - 28
                    Repeater {
                        model: Math.min(4, Backend.sessions.length)
                        delegate: Rectangle {
                            id: ses
                            required property int index
                            readonly property var s: Backend.sessions[index] || ({ label: "", time: "", events_n: 0, status: "" })
                            width: parent.width; height: 46; radius: 18
                            color: sesHit.containsMouse ? M3.well : "transparent"
                            Rectangle { x: 16; width: 10; height: 10; radius: 5; anchors.verticalCenter: parent.verticalCenter; color: ses.s.status === "active" ? M3.accent : ses.s.status === "failed" ? M3.c.error : ses.s.status === "stopped" ? M3.c.warning : M3.c.success }
                            Text { x: 40; width: parent.width - 40 - side.width - 34; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight; text: ses.s.label; color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                            Text { id: side; anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter; text: ses.s.events_n + " 個事件　" + ses.s.time; color: M3.dim; font.pixelSize: M3.tLabel }
                            MouseArea { id: sesHit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.navigate(4) }
                        }
                    }
                }
            }
        }

        Column {
            width: root.slim ? parent.width : parent.width - leftCol.width - M3.gapLg; spacing: M3.gapLg

            // ── 最近開啟 ──
            Sheet {
                width: parent.width; height: root.rowA
                SectionTitle { x: 28; y: 20; width: parent.width - 46; title: "最近開啟的課程"; Btn { text: "全部課程"; kind: "text"; small: true; onClicked: root.navigate(2) } }
                EmptyState { visible: root.recentCourses.length === 0; anchors.verticalCenter: parent.verticalCenter; title: "還沒有課程"; desc: "把課程網址貼進來，之後一鍵就能打開。"; actionText: "新增課程"; onAction: root.ask(2, "add") }
                Column {
                    x: 14; y: 70; width: parent.width - 28
                    Repeater {
                        model: root.recentCourses.slice(0, 4)
                        delegate: Rectangle {
                            id: rec
                            required property var modelData
                            width: parent.width; height: 58; radius: 20
                            color: recHover.hovered ? M3.well : "transparent"
                            HoverHandler { id: recHover }
                            Column {
                                x: 16; width: parent.width - 16 - 92; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                Text { width: parent.width; elide: Text.ElideRight; text: rec.modelData.alias; color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                                Text { width: parent.width; elide: Text.ElideRight; text: rec.modelData.category + "　" + (rec.modelData.opens > 0 ? "開過 " + rec.modelData.opens + " 次，" + rec.modelData.opened : "還沒開過"); color: M3.dim; font.pixelSize: M3.tMicro }
                            }
                            Row {
                                anchors.right: parent.right; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                IconBtn { icon: "content_copy"; tip: "複製網址"; size: 36; iconSize: 18; onClicked: Backend.copyText(rec.modelData.url) }
                                IconBtn { icon: "open_in_new"; tip: "在瀏覽器開啟"; size: 36; iconSize: 18; tone: M3.wash; color: M3.accent; onClicked: Backend.openUrl(rec.modelData.url) }
                            }
                        }
                    }
                }
            }

            // ── 帳號 ──
            Sheet {
                width: parent.width; height: root.rowB
                SectionTitle { x: 28; y: 20; width: parent.width - 46; title: "帳號"; Btn { text: "管理"; kind: "text"; small: true; onClicked: root.navigate(1) } }
                Text { visible: Backend.accounts.length === 0; x: 28; y: 82; text: "還沒有連結帳號"; color: M3.dim; font.pixelSize: M3.tBody }
                Column {
                    x: 14; y: 68; width: parent.width - 28
                    Repeater {
                        model: Math.min(4, Backend.accounts.length)
                        delegate: Rectangle {
                            id: who
                            required property int index
                            readonly property var a: Backend.accounts[index] || ({ name: "", email: "", cookie: "", avatar: "" })
                            readonly property bool on: Backend.selected === index
                            width: parent.width; height: 54; radius: 20
                            color: on ? M3.wash : whoHit.containsMouse ? M3.well : "transparent"
                            AvatarView { x: 10; width: 36; height: 36; radius: 18; anchors.verticalCenter: parent.verticalCenter; source: who.a.avatar; name: who.a.name; tint: M3.c.primaryContainer; onTint: M3.c.onPrimaryContainer }
                            Column {
                                x: 58; width: parent.width - 58 - tag.width - 28; anchors.verticalCenter: parent.verticalCenter; spacing: 1
                                Text { width: parent.width; elide: Text.ElideRight; text: who.a.name; color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                                Text { width: parent.width; elide: Text.ElideRight; text: M3.mail(who.a.email); color: M3.dim; font.pixelSize: M3.tMicro }
                            }
                            Text { id: tag; anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter; text: who.a.cookie === "valid" ? "有效" : who.a.cookie === "expired" ? "要重新登入" : "待檢查"; color: who.a.cookie === "valid" ? M3.c.success : who.a.cookie === "expired" ? M3.c.error : M3.c.warning; font.pixelSize: M3.tLabel }
                            MouseArea { id: whoHit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { Backend.select(who.index); root.notify("已切換到 " + who.a.name) } }
                        }
                    }
                }
            }
        }
    }

    // ── 快速動作 ──
    Flow {
        width: parent.width; spacing: 10
        Repeater {
            model: [{ t: "新增帳號", i: "person_add", p: 1, w: "add" }, { t: "新增課程網址", i: "add_link", p: 2, w: "add" }, { t: "匯出學習報表", i: "download", p: 3, w: "export" }, { t: "開啟終端機", i: "terminal", p: -1, w: "" }]
            delegate: Btn { required property var modelData; text: modelData.t; icon: modelData.i; kind: "tonal"; onClicked: modelData.p >= 0 ? root.ask(modelData.p, modelData.w) : root.openTerminal() }
        }
        Text { height: 42; leftPadding: 10; verticalAlignment: Text.AlignVCenter; text: root.tagline; color: M3.dim; font.pixelSize: M3.tLabel }
    }
}
