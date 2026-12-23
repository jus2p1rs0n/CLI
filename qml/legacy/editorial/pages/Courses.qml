import QtQuick
import Cool 1.0
import "../components"

Item {
    id: root
    signal navigate(int page)
    signal notify(string text)

    property string query: ""
    property string cat: "全部"
    // 各分類的展開狀態：預設全部收合；搜尋時自動展開符合的分類
    property var openCats: ({})
    function isOpen(name) { return query.trim() !== "" || openCats[name] === true }
    function toggleCat(name) {
        var m = {}
        for (var k in openCats) m[k] = openCats[k]
        m[name] = !(openCats[name] === true)
        openCats = m
    }
    function setAll(open) {
        var m = {}
        if (open) for (var i = 0; i < categories.length; i++) m[categories[i]] = true
        openCats = m
    }

    readonly property var categories: {
        var seen = {}, out = []
        for (var i = 0; i < Backend.courses.length; i++) {
            var c = Backend.courses[i].category
            if (!seen[c]) { seen[c] = 0; out.push(c) }
            seen[c]++
        }
        return out
    }
    function countIn(c) {
        var n = 0
        for (var i = 0; i < Backend.courses.length; i++)
            if (Backend.courses[i].category === c) n++
        return n
    }
    readonly property var groups: {
        var map = {}, order = []
        var qq = query.trim().toLowerCase()
        for (var i = 0; i < Backend.courses.length; i++) {
            var c = Backend.courses[i]
            if (cat !== "全部" && c.category !== cat) continue
            if (qq !== "" && c.alias.toLowerCase().indexOf(qq) < 0 && c.url.toLowerCase().indexOf(qq) < 0 && c.category.toLowerCase().indexOf(qq) < 0) continue
            if (!map[c.category]) { map[c.category] = []; order.push(c.category) }
            map[c.category].push({ i: i, c: c })
        }
        return order.map(function (k) { return { name: k, items: map[k] } })
    }
    readonly property int totalOpens: {
        var n = 0
        for (var i = 0; i < Backend.courses.length; i++) n += Backend.courses[i].opens
        return n
    }
    readonly property var selectedAccount: Backend.accounts.length > 0 ? Backend.accounts[Backend.selected] : null

    // ───── 連結類型（cool -k 的結果）─────
    readonly property string noRecCat: Backend.settings.kindNoRecordCat || "無紀錄"
    readonly property var kindInfo: ({
        "video":    { label: "影片",     icon: "movie",        tone: 0 },
        "learning": { label: "學習",     icon: "auto_stories",       tone: 1 },
        "both":     { label: "影片+學習", icon: "dashboard",    tone: 2 },
        "none":     { label: "不記錄",   icon: "block", tone: -1 },
        "need_enrol": { label: "需選課", icon: "lock",         tone: 9 },
        "need_login": { label: "需登入", icon: "lock",         tone: 9 },
        "unknown":  { label: "不確定",   icon: "help",         tone: 9 },
        "error":    { label: "錯誤",     icon: "error",        tone: 9 },
        "skipped":  { label: "略過",     icon: "block",        tone: 9 }
    })
    // 年級：有些課程只開放給特定年級（例如技高區），所以檢查前先確認年級
    readonly property var audiences: ["國小", "國中", "普高", "技高"]
    readonly property string audience: audiences.indexOf(Backend.settings.kindAudience) >= 0 ? Backend.settings.kindAudience : "技高"
    function runKind(scope) {
        if (!root.selectedAccount) { root.notify("請先到帳號頁選擇帳號"); return }
        Backend.checkLinkKinds(root.selectedAccount.email, Backend.settings.kindDeep || 0, root.audience, scope)
    }
    function kindOf(url) { var k = Backend.linkKinds[url]; return k ? k.kind : "" }
    property var dismissed: {
        try { return JSON.parse(Backend.settings.kindDismissed || "{}") } catch (e) { return {} }
    }
    function dismiss(key) {
        var m = {}
        for (var k in dismissed) m[k] = dismissed[k]
        m[key] = true
        Backend.updateSetting("kindDismissed", JSON.stringify(m))
    }
    // 建議：① 不記錄的連結還放在別的分類（使用者可能以為會記錄）② 同一分類影片與學習混在一起
    readonly property var suggestions: {
        var out = []
        var none = [], byCat = {}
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
            out.push({ key: "none:" + none.join("|"), kind: "none", urls: none, target: noRecCat,
                       text: none.length + " 個連結不會記錄學習行為，但目前放在會記錄的分類裡" })
        for (var cat in byCat) {
            var g = byCat[cat]
            if (g.video.length === 0 || g.learning.length === 0) continue
            var isVideoCat = cat.indexOf("影片") >= 0
            var move = isVideoCat ? g.learning : g.video
            var target = isVideoCat ? "學習" : "影片"
            var key = "mix:" + cat + ":" + move.join("|")
            if (dismissed[key]) continue
            out.push({ key: key, kind: "mixed", urls: move, target: target,
                       text: "「" + cat + "」同時有 " + g.video.length + " 個影片與 " + g.learning.length + " 個學習連結，要把 " + move.length + " 個" + (isVideoCat ? "學習" : "影片") + "移到「" + target + "」嗎？" })
        }
        return out
    }
    readonly property int checkedCount: Backend.courses.filter(function (c) { return root.kindOf(c.url) !== "" }).length
    function kindCount(k) {
        var n = 0
        for (var i = 0; i < Backend.courses.length; i++) if (kindOf(Backend.courses[i].url) === k) n++
        return n
    }
    // 自動模式：檢查完成後，把不記錄的連結直接放進「無紀錄」（影片／學習混合仍然會先問）
    function autoMoveNone() {
        for (var i = 0; i < suggestions.length; i++)
            if (suggestions[i].kind === "none") Backend.moveCourses(suggestions[i].urls, suggestions[i].target)
    }
    Connections {
        target: Backend
        function onLinkKindsChanged() {
            if (!Backend.kindBusy && Backend.settings.kindAuto === true) root.autoMoveNone()
        }
    }

    function urlsOf(cat) {
        var out = []
        for (var i = 0; i < Backend.courses.length; i++)
            if (Backend.courses[i].category === cat) out.push(Backend.courses[i].url)
        return out
    }
    function iconFor(c) {
        return c === "聽力" ? "headphones" : c === "閱讀" ? "auto_stories" : c === "影片" ? "movie" : c === "作業" ? "assignment" : c === root.noRecCat ? "block" : c === "學習" ? "auto_stories" : "link"
    }

    Flickable {
        id: scroll
        anchors.fill: parent
        clip: true
        contentHeight: col.height + 48
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: col
            x: 28; y: 6; width: scroll.width - 56; spacing: M3.gap

            // 使用中的帳號 + 批量操作
            Rectangle {
                width: parent.width; height: 76; radius: M3.rLg
                color: M3.c.surfaceContainer
                Rectangle { width: parent.width; height: 2; color: M3.ink }

                Row {
                    x: 20; anchors.verticalCenter: parent.verticalCenter; spacing: 12
                    Rectangle {
                        width: 40; height: 40; radius: M3.rSm; color: M3.c.primaryContainer
                        Text {
                            anchors.centerIn: parent
                            text: root.selectedAccount ? root.selectedAccount.name.charAt(0) : "?"
                            color: M3.c.onPrimaryContainer; font.pixelSize: 16; font.weight: Font.Bold
                        }
                    }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 1
                        Text { text: "使用中的帳號"; color: M3.c.onSurfaceVariant; font.pixelSize: M3.tMicro }
                        Text {
                            text: root.selectedAccount ? root.selectedAccount.name + " · " + root.selectedAccount.email : "尚未連結帳號"
                            color: M3.c.onSurface; font.pixelSize: M3.tBody; font.weight: Font.Medium
                        }
                    }
                    Chip {
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.selectedAccount && root.selectedAccount.cookie === "valid" ? "Cookie 有效" : "需要重新登入"
                        icon: root.selectedAccount && root.selectedAccount.cookie === "valid" ? "check_circle" : "error"
                        tone: root.selectedAccount && root.selectedAccount.cookie === "valid" ? M3.c.successContainer : M3.c.errorContainer
                        onTone: root.selectedAccount && root.selectedAccount.cookie === "valid" ? M3.c.success : M3.c.onErrorContainer
                    }
                }

                Row {
                    anchors.right: parent.right; anchors.rightMargin: 18
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    Btn {
                        text: "複製全部網址"; icon: "content_copy"; kind: "tonal"; small: true
                        onClicked: {
                            var out = []
                            for (var i = 0; i < Backend.courses.length; i++) out.push(Backend.courses[i].url)
                            Backend.copyText(out.join("\n"))
                        }
                    }
                    Btn {
                        text: "CLI 課程選單"; icon: "terminal"; kind: "outlined"; small: true
                        onClicked: Backend.openCourseMenu()
                    }
                }
            }

            // 統計
            Row {
                width: parent.width; spacing: 12
                Stat {
                    width: (parent.width - 36) / 4
                    icon: "menu_book"; label: "課程網址"; value: Backend.courses.length + " 個"; note: "與 CLI 共用 urls.txt，即時雙向同步"; toneIndex: 0
                }
                Stat {
                    width: (parent.width - 36) / 4
                    icon: "category"; label: "分類"; value: root.categories.length + " 個"; note: "以 # group 儲存在 urls.txt"; toneIndex: 1
                }
                Stat {
                    width: (parent.width - 36) / 4
                    icon: "leaderboard"; label: "最大分類"; value: root.biggest(); note: "以網址數量計算"; toneIndex: 2
                }
                Stat {
                    width: (parent.width - 36) / 4
                    icon: "account_circle"; label: "使用帳號"
                    valueSize: 17
                    value: root.selectedAccount ? root.selectedAccount.name : "未選擇"
                    note: root.selectedAccount ? (root.selectedAccount.cookie === "valid" ? "Cookie 有效" : "需要重新登入") : "請先到帳號頁選擇"
                    toneIndex: 0
                }
            }

            // 連結類型：影片／學習／不記錄
            Rectangle {
                id: kindCard
                width: parent.width
                height: 74 + (root.checkedCount === 0 ? 0 : 0) + root.suggestions.length * 60
                radius: M3.rLg
                color: M3.c.surfaceContainer
                Rectangle { width: parent.width; height: 2; color: M3.ink }
                Behavior on height { NumberAnimation { duration: M3.dMed; easing.type: Easing.BezierSpline; easing.bezierCurve: M3.standard } }
                clip: true

                Row {
                    x: 20; y: 14; spacing: 12
                    Rectangle {
                        width: 46; height: 46; radius: M3.rSm; color: M3.c.tertiaryContainer
                        Icon { anchors.centerIn: parent; name: "category"; size: 22; fill: 1; color: M3.c.onTertiaryContainer }
                    }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter; spacing: 3
                        Text { text: "連結類型"; color: M3.c.onSurface; font.pixelSize: M3.tBodyLg; font.weight: Font.DemiBold }
                        Text {
                            text: root.checkedCount === 0 ? "尚未檢查：用 cool -k 判斷每個連結是影片、學習，還是根本不記錄"
                                  : "影片 " + root.kindCount("video") + " · 學習 " + root.kindCount("learning") + " · 影片+學習 " + root.kindCount("both")
                                    + " · 不記錄 " + root.kindCount("none") + " · 其他 " + (root.checkedCount - root.kindCount("video") - root.kindCount("learning") - root.kindCount("both") - root.kindCount("none"))
                            color: M3.c.onSurfaceVariant; font.pixelSize: M3.tMicro
                        }
                    }
                }
                Row {
                    anchors.right: parent.right; anchors.rightMargin: 18
                    y: 16; spacing: 10; height: 42
                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 4
                        Text { anchors.verticalCenter: parent.verticalCenter; text: "年級"; color: M3.c.onSurfaceVariant; font.pixelSize: M3.tLabel; rightPadding: 4 }
                        Repeater {
                            model: root.audiences
                            delegate: Rectangle {
                                height: 30; width: albl.implicitWidth + 20; radius: M3.rSm
                                color: root.audience === modelData ? M3.c.primary : M3.c.surfaceContainerHighest
                                Text { id: albl; anchors.centerIn: parent; text: modelData; font.pixelSize: M3.tLabel; font.weight: Font.DemiBold
                                       color: root.audience === modelData ? M3.c.onPrimary : M3.c.onSurfaceVariant }
                                StateLayer { anchors.fill: parent; radius: M3.rSm; onClicked: Backend.updateSetting("kindAudience", modelData) }
                            }
                        }
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "自動移到「" + root.noRecCat + "」"; color: M3.c.onSurfaceVariant; font.pixelSize: M3.tLabel
                    }
                    Toggle {
                        anchors.verticalCenter: parent.verticalCenter
                        checked: Backend.settings.kindAuto === true
                        onToggled: function (v) { Backend.updateSetting("kindAuto", v) }
                    }
                    Btn {
                        anchors.verticalCenter: parent.verticalCenter
                        text: Backend.kindBusy ? "檢查中…" : "檢查連結類型"; icon: "sync"; kind: "tonal"; small: true
                        onClicked: root.runKind("saved")
                    }
                    Btn {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "掃描" + root.audience + "全部課程"; icon: "search"; kind: "outlined"; small: true
                        onClicked: root.runKind("all")
                    }
                }

                Column {
                    x: 14; y: 72; width: parent.width - 28; spacing: 4
                    Repeater {
                        model: root.suggestions
                        delegate: Rectangle {
                            width: parent.width; height: 56; radius: M3.rSm
                            color: modelData.kind === "none" ? M3.alpha(M3.c.error, 0.10) : M3.alpha(M3.c.tertiary, 0.12)
                            Icon {
                                x: 14; anchors.verticalCenter: parent.verticalCenter
                                name: modelData.kind === "none" ? "block" : "category"; size: 20
                                color: modelData.kind === "none" ? M3.c.error : M3.c.tertiary
                            }
                            Text {
                                x: 48; anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - 48 - 250
                                text: modelData.text
                                color: M3.c.onSurface; font.pixelSize: M3.tBody; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
                            }
                            Row {
                                anchors.right: parent.right; anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter; spacing: 6
                                Btn {
                                    text: "移到「" + modelData.target + "」"; small: true
                                    onClicked: Backend.moveCourses(modelData.urls, modelData.target)
                                }
                                Btn {
                                    text: "略過"; kind: "text"; small: true
                                    onClicked: root.dismiss(modelData.key)
                                }
                            }
                        }
                    }
                }
            }

            // 工具列
            Item {
                width: parent.width; height: 44

                Rectangle {
                    x: 0; y: 1; width: 300; height: 42; radius: M3.rSm
                    color: M3.c.surfaceContainerHighest
                    border.width: 1; border.color: M3.alpha(M3.c.outlineVariant, 0.4)
                    Icon { x: 14; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 18; color: M3.c.onSurfaceVariant }
                    TextInput {
                        id: searchIn
                        x: 40; width: parent.width - 54; height: parent.height
                        verticalAlignment: TextInput.AlignVCenter
                        color: M3.c.onSurface; font.pixelSize: M3.tBody
                        clip: true; selectByMouse: true
                        selectionColor: M3.c.primary; selectedTextColor: M3.c.onPrimary
                        onTextChanged: root.query = text
                        Text {
                            visible: searchIn.text === ""
                            anchors.verticalCenter: parent.verticalCenter
                            text: "搜尋課程名稱或網址…"; color: M3.c.onSurfaceVariant; font.pixelSize: M3.tBody
                        }
                    }
                }

                Flow {
                    x: 312; y: 5
                    width: parent.width - 312 - 330
                    height: 42
                    spacing: 6
                    Repeater {
                        model: ["全部"].concat(root.categories)
                        delegate: Rectangle {
                            height: 34; width: clbl.implicitWidth + 24; radius: M3.rSm
                            color: (modelData === "全部" ? root.cat === "全部" : root.cat === modelData) ? M3.c.primary : M3.c.surfaceContainerHighest
                            Behavior on color { ColorAnimation { duration: 120 } }
                            Text {
                                id: clbl; anchors.centerIn: parent
                                text: modelData === "全部" ? "全部 " + Backend.courses.length : modelData + " " + root.countIn(modelData)
                                color: (modelData === "全部" ? root.cat === "全部" : root.cat === modelData) ? M3.c.onPrimary : M3.c.onSurfaceVariant
                                font.pixelSize: M3.tLabel; font.weight: Font.DemiBold
                            }
                            StateLayer { anchors.fill: parent; radius: M3.rSm; onClicked: root.cat = modelData }
                        }
                    }
                }

                Row {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6
                    Btn {
                        text: "全部展開"; icon: "unfold_more"; kind: "text"; small: true
                        onClicked: root.setAll(true)
                    }
                    Btn {
                        text: "全部收合"; icon: "unfold_less"; kind: "text"; small: true
                        onClicked: root.setAll(false)
                    }
                    Btn {
                        text: "新增網址"; icon: "add"; small: true
                        onClicked: addDlg.open()
                    }
                }
            }

            // 分類群組
            Repeater {
                model: root.groups
                delegate: Rectangle {
                    width: col.width
                    height: root.isOpen(modelData.name) ? 62 + modelData.items.length * 56 + 10 : 62
                    clip: true
                    Behavior on height { NumberAnimation { duration: M3.dMed; easing.type: Easing.BezierSpline; easing.bezierCurve: M3.standard } }
                    radius: M3.rXl
                    color: M3.c.surfaceContainer
                    Rectangle { width: parent.width; height: 2; color: M3.ink }

                    MouseArea {
                        x: 0; y: 0; width: parent.width; height: 62
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.toggleCat(modelData.name)
                    }
                    Row {
                        x: 20; y: 14; spacing: 10
                        Rectangle {
                            width: 34; height: 34; radius: M3.rSm
                            color: M3.tone(index)
                            Icon { anchors.centerIn: parent; name: root.iconFor(modelData.name); size: 17; fill: 1; color: M3.onTone(index) }
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.name
                            color: M3.c.onSurface; font.pixelSize: M3.tBodyLg; font.weight: Font.DemiBold
                        }
                        Chip {
                            anchors.verticalCenter: parent.verticalCenter
                            height: 22
                            text: modelData.items.length + " 個"
                            tone: M3.c.surfaceContainerHighest
                            onTone: M3.c.onSurfaceVariant
                        }
                    }

                    Row {
                        anchors.right: parent.right; anchors.rightMargin: 14
                        y: 14; height: 34
                        spacing: 2
                        IconBtn {
                            icon: root.isOpen(modelData.name) ? "expand_less" : "expand_more"
                            tip: root.isOpen(modelData.name) ? "收合" : "展開"
                            size: 30; iconSize: 20
                            onClicked: root.toggleCat(modelData.name)
                        }
                        Btn {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "全部有頭"; icon: "open_in_new"; kind: "text"; small: true
                            onClicked: Backend.openCourses(root.urlsOf(modelData.name), "headed", "分類「" + modelData.name + "」")
                        }
                        Btn {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "全部無頭"; icon: "visibility_off"; kind: "text"; small: true
                            onClicked: Backend.openCourses(root.urlsOf(modelData.name), "headless", "分類「" + modelData.name + "」")
                        }
                        IconBtn {
                            icon: "edit"; tip: "重新命名分類"; size: 30; iconSize: 16
                            onClicked: {
                                catTarget = modelData.name
                                catRenameField.text = modelData.name
                                renameCatDlg.open()
                            }
                        }
                        IconBtn {
                            icon: "delete"; tip: "刪除整個分類"; size: 30; iconSize: 16; danger: true
                            onClicked: {
                                catTarget = modelData.name
                                if (Backend.settings.confirmDestructive === false) Backend.removeCategory(catTarget)
                                else removeCatDlg.open()
                            }
                        }
                    }

                    Column {
                        visible: root.isOpen(modelData.name)
                        x: 14; y: 54; width: parent.width - 28; spacing: 2
                        Repeater {
                            model: modelData.items
                            delegate: Rectangle {
                                width: parent.width; height: 52; radius: M3.rSm
                                color: rowHover.containsMouse ? M3.c.surfaceContainerHighest : "transparent"
                                Behavior on color { ColorAnimation { duration: 120 } }

                                Icon {
                                    x: 12; anchors.verticalCenter: parent.verticalCenter
                                    name: "link"; size: 16; color: M3.c.onSurfaceVariant
                                }
                                Chip {
                                    visible: root.kindOf(modelData.c.url) !== ""
                                    x: parent.width - 574
                                    anchors.verticalCenter: parent.verticalCenter
                                    height: 22
                                    readonly property var ki: root.kindInfo[root.kindOf(modelData.c.url)] || ({ label: "", icon: "", tone: 9 })
                                    text: ki.label
                                    icon: ki.icon
                                    tone: ki.tone === -1 ? M3.c.errorContainer : ki.tone === 9 ? M3.c.surfaceContainerHighest : M3.tone(ki.tone)
                                    onTone: ki.tone === -1 ? M3.c.onErrorContainer : ki.tone === 9 ? M3.c.onSurfaceVariant : M3.onTone(ki.tone)
                                }
                                Column {
                                    x: 36; anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width - 620
                                    spacing: 1
                                    Text {
                                        text: modelData.c.alias; maximumLineCount: 1
                                        color: M3.c.onSurface; font.pixelSize: M3.tBody; font.weight: Font.Medium
                                        elide: Text.ElideRight; width: parent.width
                                    }
                                    Text {
                                        text: modelData.c.url; maximumLineCount: 1
                                        color: M3.c.onSurfaceVariant; font.pixelSize: 10
                                        elide: Text.ElideMiddle; width: parent.width
                                    }
                                }
                                Chip {
                                    x: parent.width - 478
                                    anchors.verticalCenter: parent.verticalCenter
                                    height: 22
                                    text: modelData.c.category
                                    tone: M3.c.surfaceContainerHighest
                                    onTone: M3.c.onSurfaceVariant
                                }
                                Text {
                                    x: parent.width - 378
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "開啟 " + modelData.c.opens + " 次"
                                    color: M3.c.onSurfaceVariant; font.pixelSize: M3.tMicro
                                    width: 76
                                }
                                Text {
                                    x: parent.width - 296
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: modelData.c.opened
                                    color: M3.c.onSurfaceVariant; font.pixelSize: M3.tMicro
                                    width: 72
                                }
                                Row {
                                    anchors.right: parent.right; anchors.rightMargin: 6
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 2
                                    IconBtn {
                                        icon: "open_in_new"; tip: "有頭瀏覽器開啟（可見視窗）"; size: 30; iconSize: 15
                                        onClicked: Backend.openCourses([modelData.c.url], "headed", "")
                                    }
                                    IconBtn {
                                        icon: "visibility_off"; tip: "無頭開啟（背景執行，可在網路紀錄終止）"; size: 30; iconSize: 15
                                        onClicked: Backend.openCourses([modelData.c.url], "headless", "")
                                    }
                                    IconBtn {
                                        icon: "playlist_play"; tip: "開啟「" + modelData.c.alias + "」連結組全部網址（無頭，單一工作階段）"; size: 30; iconSize: 16
                                        onClicked: Backend.openAlias(modelData.c.alias, "headless")
                                    }
                                    IconBtn {
                                        icon: "content_copy"; tip: "複製網址"; size: 30; iconSize: 15
                                        onClicked: Backend.copyText(modelData.c.url)
                                    }
                                    IconBtn {
                                        icon: "delete"; tip: "移除"; size: 30; iconSize: 15; danger: true
                                onClicked: {
                                    if (Backend.settings.confirmDestructive === false) Backend.removeCourse(modelData.i)
                                    else { removeTarget = modelData.i; removeDlg.open() }
                                }
                                    }
                                }
                                MouseArea { id: rowHover; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton }
                            }
                        }
                    }
                }
            }

            EmptyState {
                visible: root.groups.length === 0
                width: parent.width; height: 220
                icon: "menu_book"
                title: Backend.courses.length === 0 ? "還沒有課程網址" : "找不到課程"
                desc: Backend.courses.length === 0
                      ? "用「新增網址」加入，或在終端機執行 cool.py -u 匯入課程；清單會存回 urls.txt。"
                      : "換個關鍵字或分類，或新增一個課程網址。"
                actionText: "新增網址"
                onAction: addDlg.open()
            }

            Text {
                text: "課程網址以目前選取帳號的 Cookie 開啟：有頭＝可見的 Edge/Chrome 視窗，無頭＝背景執行（可在「網路紀錄 › 正在運行」終止）；同一連結組一次開啟會記為單一工作階段。清單與 cool -u / cool -g 即時同步。"
                color: M3.c.onSurfaceVariant; font.pixelSize: M3.tMicro
            }
        }
    }

    Dialog {
        id: renameCatDlg
        title: "重新命名分類"
        subtitle: "會把這個分類底下的所有連結一起換到新名稱。"
        icon: "drive_file_rename_outline"
        preferredWidth: 500
        Field { id: catRenameField; label: "分類名稱" }
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: renameCatDlg.close() }
            FillSpacer {}
            Btn {
                text: "儲存"; icon: "check"
                onClicked: {
                    if (catRenameField.text.trim() === "") { root.notify("分類名稱不能空白"); return }
                    Backend.renameCategory(catTarget, catRenameField.text)
                    if (root.cat === catTarget) root.cat = catRenameField.text.trim()
                    renameCatDlg.close()
                }
            }
        }
    }

    Dialog {
        id: removeCatDlg
        title: "刪除分類「" + catTarget + "」？"
        subtitle: "會一次移除這個分類與底下的 " + root.countIn(catTarget) + " 個連結；只影響本機清單。"
        icon: "delete_sweep"
        preferredWidth: 500
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: removeCatDlg.close() }
            FillSpacer {}
            Btn {
                text: "刪除整個分類"; icon: "delete"; danger: true
                onClicked: {
                    Backend.removeCategory(catTarget)
                    if (root.cat === catTarget) root.cat = "全部"
                    removeCatDlg.close()
                }
            }
        }
    }

    Dialog {
        id: addDlg
        objectName: "addCourseDlg"
        title: "新增課程網址"
        subtitle: "可一次貼上多個網址（含雜訊文字也行），每個網址各存一筆。"
        icon: "add_link"
        preferredWidth: 560
        Field { id: urlField; label: "課程網址" }
        Field { id: catField; label: "分類（例：聽力、閱讀、影片）" }
        Field { id: aliasField; label: "別名（選填）" }
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: addDlg.close() }
            FillSpacer {}
            Btn {
                text: "儲存網址"; icon: "check"
                onClicked: {
                    Backend.addCourse(urlField.text, catField.text, aliasField.text)
                    addDlg.close(); urlField.text = ""; catField.text = ""; aliasField.text = ""
                }
            }
        }
    }

    Dialog {
        id: removeDlg
        title: "移除課程網址？"
        subtitle: "只會從本機清單移除，不會影響 Cool English 上的課程。"
        icon: "link_off"
        preferredWidth: 460
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: removeDlg.close() }
            FillSpacer {}
            Btn {
                text: "移除"; icon: "delete"; danger: true
                onClicked: { Backend.removeCourse(removeTarget); removeDlg.close() }
            }
        }
    }

    property int removeTarget: 0
    property string catTarget: ""

    function biggest() {
        var best = "—", n = -1
        for (var i = 0; i < categories.length; i++) {
            var c = countIn(categories[i])
            if (c > n) { n = c; best = categories[i] }
        }
        return best
    }
}

