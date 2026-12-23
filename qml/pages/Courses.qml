import QtQuick
import Cool 1.0
import "../components"

// 課程：左邊是帳號、分類與連結類型，右邊是分組的網址
Page {
    id: root
    objectName: "pageScroll"
    signal navigate(int page)
    signal notify(string text)
    title: "課程"
    note: Backend.courses.length + " 個網址，開過 " + totalOpens + " 次"

    // ───── 篩選與分組 ─────
    property string cat: "全部"
    property var openCats: ({})
    property int removeTarget: 0
    property string catTarget: ""
    readonly property string query: find.text.trim().toLowerCase()
    // 預設全部收合；搜尋或只看一個分類時自動展開
    function isOpen(name) { return query !== "" || (cat !== "全部" ? openCats[name] !== false : openCats[name] === true) }
    function toggleCat(name) { var m = Object.assign({}, openCats); m[name] = !isOpen(name); openCats = m }
    function setAll(open) { var m = {}; categories.forEach(function (c) { m[c] = open }); openCats = m }
    function pickCat(name) { cat = name; openCats = ({}) }

    readonly property var categories: {
        var seen = {}, out = []
        Backend.courses.forEach(function (c) { if (!seen[c.category]) { seen[c.category] = 1; out.push(c.category) } })
        return out
    }
    function countIn(c) { return Backend.courses.filter(function (x) { return x.category === c }).length }
    readonly property int most: categories.reduce(function (m, c) { return Math.max(m, root.countIn(c)) }, 1)
    readonly property var groups: {
        var map = {}, order = []
        for (var i = 0; i < Backend.courses.length; i++) {
            var c = Backend.courses[i]
            if (cat !== "全部" && c.category !== cat) continue
            if (query !== "" && c.alias.toLowerCase().indexOf(query) < 0 && c.url.toLowerCase().indexOf(query) < 0 && c.category.toLowerCase().indexOf(query) < 0) continue
            if (!map[c.category]) { map[c.category] = []; order.push(c.category) }
            map[c.category].push({ i: i, c: c })
        }
        return order.map(function (k) { return { name: k, items: map[k] } })
    }
    readonly property int totalOpens: Backend.courses.reduce(function (n, c) { return n + c.opens }, 0)
    readonly property var acc: Backend.accounts.length > 0 ? Backend.accounts[Backend.selected] || null : null
    readonly property bool accOk: acc !== null && acc.cookie === "valid"
    function urlsOf(name) { return Backend.courses.filter(function (c) { return c.category === name }).map(function (c) { return c.url }) }
    function iconFor(c) { return c === "聽力" ? "headphones" : c === "閱讀" ? "auto_stories" : c === "影片" ? "movie" : c === "作業" ? "assignment" : c === root.noRecCat ? "block" : c === "學習" ? "auto_stories" : "link" }
    function act(what) { if (what === "add") { addDlg.open(); urlField.forceInput() } }

    // ───── 連結類型（cool -k 的結果）─────
    readonly property string noRecCat: Backend.settings.kindNoRecordCat || "無紀錄"
    readonly property var kindInfo: ({
        "video": { label: "影片", icon: "movie", tone: 0 }, "learning": { label: "學習", icon: "auto_stories", tone: 1 }, "both": { label: "影片和學習", icon: "dashboard", tone: 2 },
        "none": { label: "不記錄", icon: "block", tone: -1 }, "need_enrol": { label: "需選課", icon: "lock", tone: 9 }, "need_login": { label: "需登入", icon: "lock", tone: 9 },
        "unknown": { label: "不確定", icon: "help", tone: 9 }, "error": { label: "錯誤", icon: "error", tone: 9 }, "skipped": { label: "略過", icon: "block", tone: 9 }
    })
    function kindBack(t) { return t === -1 ? M3.alpha(M3.c.error, 0.14) : t === 9 ? M3.well : M3.tone(t) }
    function kindInk(t) { return t === -1 ? M3.c.error : t === 9 ? M3.dim : M3.onTone(t) }
    // 年級：有些課程只開放給特定年級（例如技高區），所以檢查前先確認年級
    readonly property var audiences: ["國小", "國中", "普高", "技高"]
    readonly property string audience: audiences.indexOf(Backend.settings.kindAudience) >= 0 ? Backend.settings.kindAudience : "技高"
    function runKind(scope) {
        if (!root.acc) { root.notify("請先到帳號頁選擇帳號"); return }
        Backend.checkLinkKinds(root.acc.email, Backend.settings.kindDeep || 0, root.audience, scope)
    }
    function kindOf(url) { var k = Backend.linkKinds[url]; return k ? k.kind : "" }
    // 只算清單裡現有的連結；以前檢查過、後來移除的不算
    readonly property var kindShares: {
        var n = { video: 0, learning: 0, both: 0, none: 0, other: 0, todo: 0 }
        Backend.courses.forEach(function (c) { var k = root.kindOf(c.url); n[k === "" ? "todo" : n[k] === undefined ? "other" : k]++ })
        return [{ t: "影片", n: n.video, c: M3.deep }, { t: "學習", n: n.learning, c: M3.lite }, { t: "影片和學習", n: n.both, c: M3.c.tertiary },
                { t: "不記錄", n: n.none, c: M3.c.error }, { t: "其他", n: n.other, c: M3.c.outline }, { t: "還沒檢查", n: n.todo, c: M3.wellHi }]
    }
    readonly property int checkedCount: Backend.courses.length - kindShares[5].n
    readonly property var dismissed: { try { return JSON.parse(Backend.settings.kindDismissed || "{}") } catch (e) { return {} } }
    function dismiss(key) { var m = Object.assign({}, dismissed); m[key] = true; Backend.updateSetting("kindDismissed", JSON.stringify(m)) }
    // 建議：① 不記錄的連結還放在別的分類（使用者可能以為會記錄）② 同一分類影片與學習混在一起
    readonly property var suggestions: {
        var out = [], none = [], byCat = {}
        for (var i = 0; i < Backend.courses.length; i++) {
            var c = Backend.courses[i], k = kindOf(c.url)
            if (k === "none" && c.category !== noRecCat) none.push(c.url)
            if (c.category === noRecCat) continue
            if (k === "video" || k === "learning" || k === "both") {
                if (!byCat[c.category]) byCat[c.category] = { video: [], learning: [], both: 0 }
                if (k === "both") byCat[c.category].both++
                else byCat[c.category][k].push(c.url)
            }
        }
        if (none.length > 0 && !dismissed["none:" + none.join("|")])
            out.push({ key: "none:" + none.join("|"), kind: "none", urls: none, target: noRecCat, text: none.length + " 個連結不會記錄學習行為，但目前放在會記錄的分類裡" })
        for (var name in byCat) {
            var g = byCat[name]
            if (g.video.length === 0 || g.learning.length === 0) continue
            var isVideoCat = name.indexOf("影片") >= 0, move = isVideoCat ? g.learning : g.video, target = isVideoCat ? "學習" : "影片"
            var key = "mix:" + name + ":" + move.join("|")
            if (dismissed[key]) continue
            out.push({ key: key, kind: "mixed", urls: move, target: target,
                       text: "「" + name + "」同時有 " + g.video.length + " 個影片和 " + g.learning.length + " 個學習連結，要把 " + move.length + " 個" + (isVideoCat ? "學習" : "影片") + "移到「" + target + "」嗎？" })
        }
        return out
    }
    // 自動模式：檢查完成後，把不記錄的連結直接放進「無紀錄」（影片／學習混合仍然會先問）
    function autoMoveNone() { suggestions.forEach(function (s) { if (s.kind === "none") Backend.moveCourses(s.urls, s.target) }) }
    Connections {
        target: Backend
        function onLinkKindsChanged() { if (!Backend.kindBusy && Backend.settings.kindAuto === true) root.autoMoveNone() }
        function onCoursesChanged() { if (root.cat !== "全部" && root.categories.indexOf(root.cat) < 0) root.cat = "全部" }
    }

    actions: [
        Search { id: find; hint: "搜尋名稱、網址或分類" },
        Btn { text: "新增網址"; icon: "add_link"; onClicked: root.act("add") }
    ]

    // 寬的時候左右兩欄；窄的時候課程在上、分類與工具在下
    Item {
        width: parent.width; height: root.slim ? main.height + M3.gapLg + side.height : Math.max(main.height, side.height)

        Column {
            id: side
            y: root.slim ? main.height + M3.gapLg : 0
            width: root.slim ? parent.width : 316; spacing: M3.gapLg

            // ── 用哪個帳號開 ──
            Sheet {
                width: parent.width; height: who.height + 36
                Column {
                    id: who
                    x: 18; y: 18; width: parent.width - 36; spacing: 12
                    Item {
                        width: parent.width; height: 46
                        AvatarView { width: 46; height: 46; radius: 23; source: root.acc ? root.acc.avatar : ""; name: root.acc ? root.acc.name : "?"; tint: M3.c.primaryContainer; onTint: M3.c.onPrimaryContainer }
                        Column {
                            x: 58; width: parent.width - 58; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                            Text { width: parent.width; elide: Text.ElideRight; text: root.acc ? "用「" + root.acc.name + "」開啟" : "還沒連結帳號"; color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                            Text { width: parent.width; elide: Text.ElideRight; text: !root.acc ? "先到帳號頁登入" : (root.accOk ? "登入有效，" : "要重新登入，") + M3.mail(root.acc.email); color: root.accOk ? M3.dim : M3.c.error; font.pixelSize: M3.tMicro }
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.navigate(1) }
                    }
                    Row {
                        id: whoBtns
                        width: parent.width; spacing: 8
                        Btn { width: (whoBtns.width - 8) / 2; text: "複製全部"; icon: "content_copy"; kind: "tonal"; small: true; onClicked: Backend.copyText(Backend.courses.map(function (c) { return c.url }).join("\n")) }
                        Btn { width: (whoBtns.width - 8) / 2; text: "CLI 選單"; icon: "terminal"; kind: "outlined"; small: true; onClicked: Backend.openCourseMenu() }
                    }
                }
            }

            // ── 分類 ──
            Sheet {
                width: parent.width; height: cats.height + 16
                Column {
                    id: cats
                    x: 8; y: 8; width: parent.width - 16; spacing: 2
                    Repeater {
                        model: ["全部"].concat(root.categories)
                        delegate: Rectangle {
                            id: one
                            required property var modelData
                            required property int index
                            readonly property bool all: index === 0
                            readonly property int n: all ? Backend.courses.length : root.countIn(modelData)
                            readonly property bool on: root.cat === modelData
                            width: cats.width; height: 46; radius: M3.inner(M3.rXl, 8)
                            color: on ? M3.wash : oneHit.containsMouse ? M3.well : "transparent"
                            Icon { x: 14; anchors.verticalCenter: parent.verticalCenter; name: one.all ? "apps" : root.iconFor(one.modelData); size: 21; fill: one.on ? 1 : 0; color: one.on ? M3.accent : M3.dim }
                            Text { x: 46; width: 112; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight; text: one.modelData; color: M3.ink; font.pixelSize: M3.tBody; font.weight: one.on ? Font.Bold : Font.Normal }
                            Tube { visible: !one.all; x: 166; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 166 - 48; height: 9; value: one.n / root.most }
                            Text { anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter; text: one.n; color: one.on ? M3.accent : M3.dim; font.pixelSize: M3.tLabel; font.weight: Font.Bold }
                            MouseArea { id: oneHit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.pickCat(one.modelData) }
                        }
                    }
                }
            }

            // ── 連結類型 ──
            Sheet {
                width: parent.width; height: kinds.height + 40
                Column {
                    id: kinds
                    x: 20; y: 20; width: parent.width - 40; spacing: 12
                    Text { text: "連結類型"; color: M3.ink; font.pixelSize: M3.tBodyLg; font.weight: Font.Bold }
                    Text {
                        visible: root.checkedCount === 0
                        width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.35
                        text: "檢查每個連結是影片、學習，還是根本不會記錄時數。"
                        color: M3.dim; font.pixelSize: M3.tLabel
                    }
                    Row {        // 每一類一顆膠囊，長度就是比例
                        id: shares
                        visible: root.checkedCount > 0
                        width: parent.width; height: 14; spacing: 3
                        readonly property var used: root.kindShares.filter(function (k) { return k.n > 0 })
                        readonly property int sum: used.reduce(function (n, k) { return n + k.n }, 0)
                        Repeater {
                            model: shares.used
                            delegate: Rectangle { required property var modelData; height: 14; radius: 7; width: 14 + (shares.width - shares.used.length * 17 + 3) * modelData.n / Math.max(1, shares.sum); color: modelData.c }
                        }
                    }
                    Flow {
                        visible: root.checkedCount > 0
                        width: parent.width; spacing: 12
                        Repeater {
                            model: shares.used
                            delegate: Row {
                                required property var modelData
                                spacing: 5
                                Rectangle { width: 9; height: 9; radius: 5; anchors.verticalCenter: parent.verticalCenter; color: parent.modelData.c }
                                Text { text: parent.modelData.t + " " + parent.modelData.n; color: M3.ink; font.pixelSize: M3.tLabel }
                            }
                        }
                    }
                    Seg {
                        small: true
                        model: root.audiences; currentIndex: root.audiences.indexOf(root.audience)
                        onPicked: (i) => Backend.updateSetting("kindAudience", root.audiences[i])
                    }
                    Item {
                        width: parent.width; height: 34
                        Text { width: parent.width - 64; anchors.verticalCenter: parent.verticalCenter; text: "不記錄的自動移到「" + root.noRecCat + "」"; color: M3.ink; font.pixelSize: M3.tLabel; elide: Text.ElideRight }
                        Toggle { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; checked: Backend.settings.kindAuto === true; onToggled: (v) => Backend.updateSetting("kindAuto", v) }
                    }
                    Btn { width: parent.width; text: Backend.kindBusy ? "檢查中" : "檢查清單裡的連結"; icon: Backend.kindBusy ? "hourglass_top" : "sync"; kind: "tonal"; enabled: !Backend.kindBusy; onClicked: root.runKind("saved") }
                    Btn { width: parent.width; text: "掃描" + root.audience + "全部課程"; icon: "search"; kind: "outlined"; enabled: !Backend.kindBusy; onClicked: root.runKind("all") }
                }
            }
        }

        Column {
            id: main
            x: root.slim ? 0 : side.width + M3.gapLg; width: parent.width - x; spacing: M3.gap

            Repeater {
                model: root.suggestions
                delegate: Rectangle {
                    id: hint
                    required property var modelData
                    readonly property color tone: modelData.kind === "none" ? M3.c.error : M3.accent
                    width: main.width; height: Math.max(58, hintText.height + 24); radius: 29
                    color: M3.alpha(tone, M3.dark ? 0.2 : 0.12)
                    Icon { x: 20; anchors.verticalCenter: parent.verticalCenter; name: hint.modelData.kind === "none" ? "block" : "category"; size: 22; color: hint.tone }
                    Text { id: hintText; x: 54; width: parent.width - 54 - hintBtns.width - 28; anchors.verticalCenter: parent.verticalCenter; text: hint.modelData.text; color: M3.ink; font.pixelSize: M3.tBody; wrapMode: Text.Wrap; lineHeight: 1.25 }
                    Row {
                        id: hintBtns
                        anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 4
                        Btn { text: "略過"; kind: "text"; small: true; onClicked: root.dismiss(hint.modelData.key) }
                        Btn { text: "移到「" + hint.modelData.target + "」"; small: true; onClicked: Backend.moveCourses(hint.modelData.urls, hint.modelData.target) }
                    }
                }
            }

            Item {
                visible: root.groups.length > 1
                width: parent.width; height: 34
                Text { x: 12; anchors.verticalCenter: parent.verticalCenter; text: root.query !== "" ? "找到 " + root.groups.reduce(function (n, g) { return n + g.items.length }, 0) + " 個網址" : root.categories.length + " 個分類"; color: M3.dim; font.pixelSize: M3.tLabel }
                Row {
                    visible: root.query === ""
                    anchors.right: parent.right; spacing: 2
                    Btn { text: "全部展開"; icon: "unfold_more"; kind: "text"; small: true; onClicked: root.setAll(true) }
                    Btn { text: "全部收合"; icon: "unfold_less"; kind: "text"; small: true; onClicked: root.setAll(false) }
                }
            }

            Repeater {
                model: root.groups
                delegate: Sheet {
                    id: grp
                    required property var modelData
                    readonly property bool on: root.isOpen(modelData.name)
                    width: main.width; height: on ? 66 + rows.height + 8 : 66
                    radius: Math.min(33, M3.rXl + 1); lift: 14
                    Behavior on height { NumberAnimation { duration: M3.dMed; easing.type: Easing.OutCubic } }

                    MouseArea { width: parent.width; height: 66; cursorShape: Qt.PointingHandCursor; onClicked: root.toggleCat(grp.modelData.name) }
                    Row {
                        x: 10; height: 66; spacing: 13
                        Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 46; height: 46; radius: 23; color: M3.wash; Icon { anchors.centerIn: parent; name: root.iconFor(grp.modelData.name); size: 22; fill: 1; color: M3.accent } }
                        Text { anchors.verticalCenter: parent.verticalCenter; width: Math.min(implicitWidth, grp.width * 0.36); elide: Text.ElideRight; text: grp.modelData.name; color: M3.ink; font.pixelSize: M3.tBodyLg + 1; font.weight: Font.Bold }
                        Text { anchors.verticalCenter: parent.verticalCenter; text: grp.modelData.items.length + " 個"; color: M3.dim; font.pixelSize: M3.tLabel }
                    }
                    Row {
                        anchors.right: parent.right; anchors.rightMargin: 12; height: 66; spacing: 2
                        Btn { anchors.verticalCenter: parent.verticalCenter; text: "全部有頭"; icon: "open_in_new"; kind: "text"; small: true; onClicked: Backend.openCourses(root.urlsOf(grp.modelData.name), "headed", "分類「" + grp.modelData.name + "」") }
                        Btn { anchors.verticalCenter: parent.verticalCenter; text: "全部無頭"; icon: "visibility_off"; kind: "text"; small: true; onClicked: Backend.openCourses(root.urlsOf(grp.modelData.name), "headless", "分類「" + grp.modelData.name + "」") }
                        IconBtn { anchors.verticalCenter: parent.verticalCenter; icon: "edit"; tip: "重新命名分類"; size: 38; iconSize: 19; onClicked: { root.catTarget = grp.modelData.name; catRenameField.text = grp.modelData.name; renameCatDlg.open(); catRenameField.forceInput() } }
                        IconBtn {
                            anchors.verticalCenter: parent.verticalCenter; icon: "delete"; tip: "刪除整個分類"; size: 38; iconSize: 19; danger: true
                            onClicked: { root.catTarget = grp.modelData.name; if (Backend.settings.confirmDestructive === false) Backend.removeCategory(root.catTarget); else removeCatDlg.open() }
                        }
                        IconBtn { anchors.verticalCenter: parent.verticalCenter; icon: "expand_more"; tip: grp.on ? "收合" : "展開"; size: 38; iconSize: 23; rotation: grp.on ? 180 : 0; Behavior on rotation { NumberAnimation { duration: M3.dMed; easing.type: Easing.OutBack } } onClicked: root.toggleCat(grp.modelData.name) }
                    }

                    Item {
                        x: 8; y: 66; width: parent.width - 16; height: Math.max(0, parent.height - 74); clip: true
                        visible: height > 1
                        Column {
                            id: rows
                            width: parent.width; spacing: 2
                            Repeater {
                                model: grp.on ? grp.modelData.items : []
                                delegate: Rectangle {
                                    id: row
                                    required property var modelData
                                    readonly property var c: modelData.c
                                    readonly property string kind: root.kindOf(c.url)
                                    readonly property var ki: root.kindInfo[kind] || ({ label: "", icon: "", tone: 9 })
                                    width: rows.width; height: 58; radius: M3.inner(M3.rXl, 8)
                                    color: over.hovered ? M3.well : "transparent"
                                    HoverHandler { id: over }
                                    Column {
                                        x: 18; width: when.x - x - 14 - (tag.visible ? tag.width + 12 : 0); anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                        Text { width: parent.width; elide: Text.ElideRight; text: row.c.alias; color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                                        Text { width: parent.width; elide: Text.ElideMiddle; text: row.c.url; color: M3.dim; font.pixelSize: M3.tMicro }
                                    }
                                    Chip { id: tag; visible: row.kind !== ""; anchors.right: when.left; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter; text: row.ki.label; icon: row.ki.icon; tone: root.kindBack(row.ki.tone); onTone: root.kindInk(row.ki.tone) }
                                    Column {
                                        id: when
                                        width: 128; anchors.right: acts.left; anchors.rightMargin: 8; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                                        Text { width: parent.width; text: row.c.opens > 0 ? "開過 " + row.c.opens + " 次" : "還沒開過"; color: M3.ink; font.pixelSize: M3.tMicro }
                                        Text { visible: row.c.opens > 0; width: parent.width; elide: Text.ElideRight; text: row.c.opened; color: M3.dim; font.pixelSize: M3.tMicro }
                                    }
                                    Row {
                                        id: acts
                                        anchors.right: parent.right; anchors.rightMargin: 6; anchors.verticalCenter: parent.verticalCenter
                                        IconBtn { icon: "open_in_new"; tip: "有頭：在看得到的瀏覽器打開"; size: 38; iconSize: 19; onClicked: Backend.openCourses([row.c.url], "headed", "") }
                                        IconBtn { icon: "visibility_off"; tip: "無頭：在背景打開，可以到網路頁停止"; size: 38; iconSize: 19; onClicked: Backend.openCourses([row.c.url], "headless", "") }
                                        IconBtn { icon: "playlist_play"; tip: "打開「" + row.c.alias + "」整組網址"; size: 38; iconSize: 21; onClicked: Backend.openAlias(row.c.alias, "headless") }
                                        IconBtn { icon: "content_copy"; tip: "複製網址"; size: 38; iconSize: 18; onClicked: Backend.copyText(row.c.url) }
                                        IconBtn { icon: "delete"; tip: "從清單移除"; size: 38; iconSize: 19; danger: true; onClicked: { if (Backend.settings.confirmDestructive === false) Backend.removeCourse(row.modelData.i); else { root.removeTarget = row.modelData.i; removeDlg.open() } } }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Sheet {
                visible: root.groups.length === 0
                width: parent.width; height: 300
                EmptyState {
                    anchors.verticalCenter: parent.verticalCenter
                    title: Backend.courses.length === 0 ? "還沒有課程網址" : "找不到課程"
                    desc: Backend.courses.length === 0 ? "把課程網址貼進來，之後一鍵就能打開；在終端機執行 cool -u 也可以匯入。" : "換個關鍵字或分類，或新增一個課程網址。"
                    actionText: "新增網址"
                    onAction: root.act("add")
                }
            }

            Text {
                x: 12; width: parent.width - 24; wrapMode: Text.WordWrap; lineHeight: 1.35
                text: "課程會用目前選取帳號的登入狀態打開。有頭會顯示瀏覽器視窗，無頭在背景執行，要停的時候到「網路」頁。清單和 cool -u、cool -g 同步，存在 urls.txt。"
                color: M3.dim; font.pixelSize: M3.tLabel
            }
        }
    }

    // ───── 對話框 ─────
    Dialog {
        id: addDlg
        objectName: "addCourseDlg"
        title: "新增課程網址"; icon: "add_link"; preferredWidth: 580
        subtitle: "可以一次貼很多個，夾雜其他文字也沒關係，每個網址會各存一筆。"
        readonly property int found: (urlField.text.match(/(^|[^=])https?:\/\//gi) || []).length
        function run() {
            Backend.addCourse(urlField.text, catField.text, aliasField.text)
            addDlg.close(); urlField.text = ""; catField.text = ""; aliasField.text = ""
        }
        Area { id: urlField; label: "課程網址"; hint: "https://"; boxHeight: 116 }
        Row {
            id: addPair
            width: parent.width; spacing: 12
            Field { id: catField; width: (addPair.width - 12) / 2; label: "分類"; hint: "例如 影片、學習"; onAccepted: addDlg.run() }
            Field { id: aliasField; width: (addPair.width - 12) / 2; label: "別名"; hint: "可以不填"; onAccepted: addDlg.run() }
        }
        Flow {
            visible: root.categories.length > 0
            width: parent.width; spacing: 6
            Repeater {
                model: root.categories.slice(0, 8)
                delegate: Rectangle {
                    id: quick
                    required property var modelData
                    width: qt.implicitWidth + 26; height: 32; radius: 16; color: catField.text === modelData ? M3.wash : M3.well
                    Text { id: qt; anchors.centerIn: parent; text: quick.modelData; color: catField.text === quick.modelData ? M3.accent : M3.ink; font.pixelSize: M3.tLabel; font.weight: Font.Bold }
                    StateLayer { anchors.fill: parent; radius: 16; onClicked: catField.text = quick.modelData }
                }
            }
        }
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: addDlg.close() }
            FillSpacer {}
            Btn { text: addDlg.found > 1 ? "儲存 " + addDlg.found + " 個網址" : "儲存網址"; icon: "check"; onClicked: addDlg.run() }
        }
    }
    Dialog {
        id: renameCatDlg
        title: "重新命名分類"; icon: "drive_file_rename_outline"; preferredWidth: 480
        subtitle: "這個分類底下的連結會一起換到新名稱。"
        function run() {
            if (catRenameField.text.trim() === "") { root.notify("分類名稱不能空白"); return }
            var here = root.cat === root.catTarget, name = catRenameField.text.trim()
            Backend.renameCategory(root.catTarget, catRenameField.text)
            if (here) root.cat = name
            renameCatDlg.close()
        }
        Field { id: catRenameField; label: "分類名稱"; onAccepted: renameCatDlg.run() }
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: renameCatDlg.close() }
            FillSpacer {}
            Btn { text: "儲存"; icon: "check"; onClicked: renameCatDlg.run() }
        }
    }
    Dialog {
        id: removeCatDlg
        title: "刪除分類「" + root.catTarget + "」？"; icon: "delete_sweep"; preferredWidth: 480
        subtitle: "分類和底下的 " + root.countIn(root.catTarget) + " 個連結會一起從這台電腦的清單移除，不影響 Cool English 上的課程。"
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: removeCatDlg.close() }
            FillSpacer {}
            Btn { text: "刪除整個分類"; icon: "delete"; danger: true; onClicked: { Backend.removeCategory(root.catTarget); removeCatDlg.close() } }
        }
    }
    Dialog {
        id: removeDlg
        title: "移除這個網址？"; icon: "link_off"; preferredWidth: 460
        subtitle: "只會從這台電腦的清單移除，不影響 Cool English 上的課程。"
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: removeDlg.close() }
            FillSpacer {}
            Btn { text: "移除"; icon: "delete"; danger: true; onClicked: { Backend.removeCourse(root.removeTarget); removeDlg.close() } }
        }
    }
}
