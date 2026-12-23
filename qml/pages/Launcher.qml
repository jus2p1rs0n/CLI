import QtQuick
import Cool 1.0
import "../components"
import "SettingsIndex.js" as Index

// 指令面板：頁面、動作、帳號、課程與設定一次搜尋
Item {
    id: l
    property bool shown: false
    signal chosen(var item)
    signal dismissed()
    onShownChanged: if (shown) reset()

    property int sel: 0
    readonly property string query: q.text.trim()
    readonly property int maxRows: Math.max(4, Math.min(8, Math.floor((height - 330) / 50)))
    readonly property var allItems: {
        var out = []
        var pages = ["工作台", "帳號", "課程", "報表", "網路", "瀏覽器", "設定"]
        var subs = ["本月時數與最近活動", "登入、Cookie 與頭像", "課程網址與分類", "每月學習時間與匯出", "發出的請求與原始紀錄", "接管並排好瀏覽器視窗", "外觀、終端機、報表、隱私"]
        var icons = ["space_dashboard", "group", "menu_book", "monitoring", "lan", "language", "tune"]
        for (var i = 0; i < pages.length; i++) out.push({ group: "頁面", label: pages[i], sub: subs[i], icon: icons[i], kind: "page", value: i })
        out.push({ group: "動作", label: "切換深淺色", find: "深色 淺色 夜間 dark light", sub: "在亮色與暗色之間切換", icon: "contrast", kind: "action", value: "theme" })
        out.push({ group: "動作", label: "開關終端機", find: "terminal cmd powershell", sub: "也可以按 Ctrl `", icon: "terminal", kind: "action", value: "terminal" })
        out.push({ group: "動作", label: "更新本月報表", find: "cool -t", sub: "重新取得學習時數", icon: "refresh", kind: "action", value: "refresh" })
        out.push({ group: "動作", label: "新增課程網址", find: "連結 cool -u", sub: "貼上網址或整段文字", icon: "add_link", kind: "action", value: "addCourse" })
        out.push({ group: "動作", label: "連結新帳號", find: "新增帳號 cool -l", sub: "登入另一個 Cool English 帳號", icon: "person_add", kind: "action", value: "addAccount" })
        out.push({ group: "動作", label: "匯出學習報表", find: "csv json txt", sub: "存成文字檔並前往報表頁", icon: "download", kind: "action", value: "export" })
        for (var a = 0; a < Backend.accounts.length; a++) {
            var acc = Backend.accounts[a]
            out.push({ group: "帳號", label: acc.name, find: acc.email, sub: M3.mail(acc.email) + "，" + (acc.cookie === "valid" ? "登入有效" : acc.cookie === "expired" ? "需要重新登入" : "待檢查"), icon: "person", kind: "account", value: a })
        }
        for (var c = 0; c < Backend.courses.length; c++)
            out.push({ group: "課程", label: Backend.courses[c].alias, sub: Backend.courses[c].category + "　" + Backend.courses[c].url, icon: "menu_book", kind: "course", value: Backend.courses[c].alias })
        return out
    }
    readonly property var filtered: {
        if (query === "") return allItems
        var qq = query.toLowerCase()
        var prefs = Index.all.map(function (o) { return { group: "設定", label: o.t, sub: o.d, icon: o.i, kind: "setting", value: o.s + "/" + o.t } })
        return allItems.concat(prefs).filter(function (it) { return it.label.toLowerCase().indexOf(qq) >= 0 || it.sub.toLowerCase().indexOf(qq) >= 0 || (it.find || "").toLowerCase().indexOf(qq) >= 0 || it.group.indexOf(query) >= 0 })
    }
    readonly property int shownCount: Math.min(maxRows, filtered.length)

    function reset() { q.text = ""; sel = 0; q.forceActiveFocus() }
    function move(d) { if (shownCount > 0) sel = (sel + d + shownCount) % shownCount }
    function runSel() { if (shownCount > 0 && filtered[sel]) l.chosen(filtered[sel]) }

    property real v: shown ? 1 : 0
    Behavior on v { NumberAnimation { duration: l.shown ? M3.dLong : M3.dShort; easing.type: l.shown ? Easing.OutBack : Easing.InCubic; easing.overshoot: 0.8 } }
    visible: v > 0.01

    Rectangle { anchors.fill: parent; color: M3.mix(M3.ground, "#000000", M3.dark ? 0.6 : 0.35); opacity: 0.38 * Math.min(1, l.v) }
    MouseArea { anchors.fill: parent; hoverEnabled: true; onClicked: l.dismissed(); onWheel: (w) => w.accepted = true }

    Glass {
        id: panel
        width: Math.min(660, l.width - 120)
        height: 74 + list.height + 50
        x: Math.round((l.width - width) / 2)
        y: Math.round(64 + 22 * l.v)
        radius: 34
        opacity: Math.min(1, l.v * 1.4)
        tint: M3.alpha(M3.glassTint, M3.dark ? 0.78 : 0.74)
        blur: 20
        Behavior on height { NumberAnimation { duration: M3.dMed; easing.type: Easing.OutCubic } }
        MouseArea { anchors.fill: parent }

        Icon { x: 26; y: 24; name: "search"; size: 26; color: M3.accent }
        TextInput {
            id: q
            x: 66; y: 12; width: parent.width - 150; height: 50
            verticalAlignment: TextInput.AlignVCenter
            color: M3.ink; font.pixelSize: M3.tTitle; font.weight: Font.Bold; clip: true
            selectByMouse: true; selectionColor: M3.accent; selectedTextColor: M3.accentInk
            onTextChanged: l.sel = 0
            onAccepted: l.runSel()
            Keys.onDownPressed: l.move(1)
            Keys.onUpPressed: l.move(-1)
            Keys.onEscapePressed: l.dismissed()
            Text { visible: q.text === ""; anchors.verticalCenter: parent.verticalCenter; text: "想找什麼？"; color: M3.dim; font.pixelSize: M3.tTitle }
        }
        Chip { anchors.right: parent.right; anchors.rightMargin: 24; y: 24; text: "Esc"; onTone: M3.dim }

        Rectangle {        // 選取的底色會滑到目前那一列
            visible: l.shownCount > 0
            x: 12; width: parent.width - 24; height: 48; radius: 22; y: 74 + l.sel * 50 + 1
            color: M3.wash
            Behavior on y { NumberAnimation { duration: M3.dShort; easing.type: Easing.OutCubic } }
        }
        Column {
            id: list
            x: 12; y: 74; width: parent.width - 24
            Repeater {
                model: l.shownCount
                delegate: Item {
                    id: row
                    required property int index
                    readonly property var it: l.filtered[index] || ({ label: "", sub: "", icon: "", group: "" })
                    readonly property bool on: l.sel === index
                    width: list.width; height: 50
                    Icon { x: 16; anchors.verticalCenter: parent.verticalCenter; name: row.it.icon; size: 23; fill: row.on ? 1 : 0; color: row.on ? M3.accent : M3.dim }
                    Column {
                        x: 54; width: parent.width - 54 - 90; anchors.verticalCenter: parent.verticalCenter; spacing: 1
                        Text { width: parent.width; elide: Text.ElideRight; text: row.it.label; color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                        Text { width: parent.width; elide: Text.ElideRight; text: row.it.sub; visible: text !== ""; color: M3.dim; font.pixelSize: M3.tMicro }
                    }
                    Text { anchors.right: parent.right; anchors.rightMargin: 18; anchors.verticalCenter: parent.verticalCenter; text: row.on ? "Enter" : row.it.group; color: row.on ? M3.accent : M3.dim; font.pixelSize: M3.tMicro; font.weight: row.on ? Font.Bold : Font.Normal }
                    MouseArea { anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onPositionChanged: l.sel = row.index; onClicked: { l.sel = row.index; l.runSel() } }
                }
            }
        }
        Text { visible: l.shownCount === 0; x: 66; y: 74; width: parent.width - 94; elide: Text.ElideRight; text: "找不到「" + l.query + "」。換個關鍵字，或試試帳號名稱、課程網址、設定項目。"; color: M3.dim; font.pixelSize: M3.tBody }
        Text {
            visible: l.shownCount > 0
            x: 28; anchors.bottom: parent.bottom; anchors.bottomMargin: 18
            text: "↑ ↓ 選擇，Enter 執行。" + (l.filtered.length > l.shownCount ? "共 " + l.filtered.length + " 個結果，輸入更多字可以縮小範圍。" : "")
            color: M3.dim; font.pixelSize: M3.tMicro
        }
    }
}
