import QtQuick
import Cool 1.0
import "../../components"

// 命令列報表的配色：在預覽上點哪裡，就改哪裡的顏色
Column {
    id: page
    signal notify(string text)
    width: parent ? parent.width : 0
    spacing: M3.gapLg

    property string field: "titleText"
    property bool back: false                 // 自訂色碼用在底色還是字
    onFieldChanged: back = String(current(field)).indexOf("bg:") === 0
    readonly property var info: Backend.cliFields.filter(function (f) { return f.key === page.field })[0] || ({ label: "", desc: "" })
    readonly property var months: Backend.reports.slice().sort(function (a, b) { return a.month < b.month ? 1 : -1 })
    readonly property var now: months[0] || { month: "2026-12", platform: 541, video: 314, practice: 108 }
    readonly property var before: months[1] || { month: "2026-11", platform: 380, video: 240, practice: 90 }
    readonly property string who: Backend.accounts.length ? (Backend.accounts[Backend.selected] || { name: "" }).name : "你的名字"

    function styleOf(key) { return Backend.cliStyle(key) }
    function current(f) { return Backend.settings.cliColors[f] }
    function setStyle(key) {
        var m = {}, src = Backend.settings.cliColors
        for (var k in src) m[k] = src[k]
        m[field] = key
        Backend.updateSetting("cliColors", m)
    }
    function resetAll() {
        var m = {}
        Backend.cliFields.forEach(function (f) { m[f.key] = f.default })
        Backend.updateSetting("cliColors", m)
        page.notify("已換回預設配色")
    }

    Block {
        title: "預覽"
        desc: "點一下想改的那一行，下面就會列出可以用的顏色。改完，命令列版的 cool -t 也會跟著變。"
        actions: Btn { text: "全部換回預設"; icon: "restart_alt"; kind: "outlined"; onClicked: page.resetAll() }
        Item { width: 1; height: 8 }
        Rectangle {
            id: scr
            width: parent.width; height: rows.height + 28; radius: M3.inner(M3.rXl, 6)
            color: Backend.settings.terminalBg || "#1e1e1e"
            readonly property color plain: Backend.settings.terminalText || "#d4d4d4"
            readonly property var at: [0, 0.18, 0.42, 0.66]
            // 一行輸出：點了就選到它的欄位
            component Part: Rectangle {
                id: part
                property string key: ""
                property var cells: []
                property bool bold: false
                readonly property var st: page.styleOf(page.current(key))
                readonly property bool filled: st.bg !== undefined && st.bg !== null
                width: rows.width; height: 34; radius: 12
                color: filled ? st.bg : "transparent"
                Rectangle { anchors.fill: parent; anchors.margins: -2; radius: 14; color: "transparent"; border.width: 2; border.color: page.field === part.key ? scr.plain : partHit.containsMouse ? M3.alpha(scr.plain, 0.35) : "transparent" }
                Repeater {
                    model: part.cells
                    delegate: Text {
                        required property var modelData
                        required property int index
                        x: 14 + (part.cells.length > 1 ? (rows.width - 28) * scr.at[index] : 0); anchors.verticalCenter: parent.verticalCenter
                        text: modelData; color: part.st.fg; font.family: M3.mono; font.pixelSize: M3.tLabel; font.weight: part.bold ? Font.Bold : Font.Normal
                    }
                }
                MouseArea { id: partHit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: page.field = part.key }
            }
            Column {
                id: rows
                x: 14; y: 14; width: parent.width - 28; spacing: 2
                Part { key: "titleText"; cells: ["學習時間　" + page.who]; bold: true }
                Part { key: "title"; cells: ["════════════════════════════════════"] }
                Part { key: "header"; cells: ["月份", "停留", "影片", "學習"]; bold: true }
                Part { key: "current"; cells: [page.now.month, M3.hmShort(page.now.platform), M3.hmShort(page.now.video), M3.hmShort(page.now.practice)]; bold: true }
                Part { key: "below"; cells: [page.before.month, M3.hmShort(page.before.platform), M3.hmShort(page.before.video), M3.hmShort(page.before.practice)] }
                Part { key: "sep"; cells: ["────────────────────────────────────"] }
                Part { key: "url"; cells: [Backend.reportSource || "https://www.coolenglish.edu.tw/"] }
            }
        }
    }

    Block {
        title: page.info.label
        desc: page.info.desc
        actions: HexField {
            anchors.verticalCenter: parent.verticalCenter
            value: { var k = page.current(page.field); return k.indexOf("bg:") === 0 ? k.substring(3) : k.charAt(0) === "#" ? k : "" }
            onPicked: (c) => page.setStyle(page.back ? "bg:" + c : c)
        }
        Item { width: 1; height: 6 }
        Choice {
            width: parent.width
            model: Backend.cliFields.map(function (f) { return { t: f.label, v: f.key } })
            current: page.field
            onPicked: (k) => page.field = k
        }
        Item { width: 1; height: 10 }
        Rectangle {
            width: parent.width; height: styles.height + 32; radius: M3.inner(M3.rXl, 6); color: Backend.settings.terminalBg || "#1e1e1e"
            Flow {
                id: styles
                x: 16; y: 16; width: parent.width - 32; spacing: 6
                Repeater {
                    model: Backend.cliStyles
                    delegate: Rectangle {
                        id: st
                        required property var modelData
                        readonly property bool on: page.current(page.field) === modelData.key
                        readonly property bool filled: modelData.bg !== undefined && modelData.bg !== null
                        width: nm.implicitWidth + 28; height: 34; radius: 17
                        color: filled ? modelData.bg : stHit.containsMouse ? M3.alpha(scr.plain, 0.14) : M3.alpha(scr.plain, 0.06)
                        border.width: on ? 2 : 0; border.color: scr.plain
                        Text { id: nm; anchors.centerIn: parent; text: st.modelData.name; color: st.modelData.fg; font.pixelSize: M3.tLabel; font.weight: Font.Bold }
                        MouseArea { id: stHit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: page.setStyle(st.modelData.key) }
                    }
                }
            }
        }
        Pref {
            title: "自訂顏色當作底色"; desc: "右上角可以打任何色碼。打開這個，色碼會用在底色而不是字"; icon: "format_color_fill"
            Toggle { checked: page.back; onToggled: (v) => page.back = v }
        }
        Text { width: parent.width; wrapMode: Text.WordWrap; text: "在命令列用 cool -c 還能選 256 色，選好的顏色會顯示在這裡。"; color: M3.dim; font.pixelSize: M3.tLabel }
    }
}
