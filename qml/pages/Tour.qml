import QtQuick
import Cool 1.0
import "../components"
import "TourData.js" as Data

// 使用導覽：左邊目錄、右邊內容；下面的液柱是看到哪裡，寵物會跟著往前走。
// open() 打開；finished() 表示看完或關掉。
Item {
    id: tour
    property bool shown: false
    property int index: 0
    readonly property var chapters: Data.chapters
    readonly property var chapter: chapters[index]
    readonly property bool last: index === chapters.length - 1
    signal finished()
    signal goPage(int page)

    function open() { index = 0; shown = true; forceActiveFocus() }
    function close() { shown = false; finished() }
    function step(d) { index = Math.max(0, Math.min(chapters.length - 1, index + d)) }
    function scrollBy(d) { body.contentY = Math.max(0, Math.min(Math.max(0, body.contentHeight - body.height), body.contentY + d)) }

    visible: opacity > 0.01
    opacity: shown ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: M3.dMed } }
    onIndexChanged: { body.contentY = 0; intro.restart(); toc.positionViewAtIndex(index, ListView.Contain); guide.steps = 10 }

    Keys.onPressed: function (e) {
        if (e.key === Qt.Key_Escape) close()
        else if (e.key === Qt.Key_Right || e.key === Qt.Key_PageDown) step(1)
        else if (e.key === Qt.Key_Left || e.key === Qt.Key_PageUp) step(-1)
        else if (e.key === Qt.Key_Down) scrollBy(80)
        else if (e.key === Qt.Key_Up) scrollBy(-80)
        else return
        e.accepted = true
    }

    Pool { anchors.fill: parent; shift: tour.index / 6; Behavior on shift { NumberAnimation { duration: M3.calm ? 0 : 900; easing.type: Easing.OutCubic } } }
    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: (w) => w.accepted = true }     // 蓋住底下的頁面

    // ── 目錄 ──
    Text { x: 28; y: 20; text: "使用導覽"; color: M3.ink; font.pixelSize: M3.tHeadline; font.weight: Font.Bold }
    Sheet {
        id: side
        x: 20; y: M3.top; width: 268; height: parent.height - y - 20
        ListView {
            id: toc
            x: 8; y: 8; width: parent.width - 16; height: parent.height - 16
            clip: true; boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton; spacing: 1
            model: tour.chapters.length
            ScrollThumb { parent: toc; target: toc }
            delegate: Rectangle {
                id: ch
                required property int index
                readonly property bool on: index === tour.index
                width: toc.width; height: 40; radius: 20
                color: on ? M3.wash : over.containsMouse ? M3.well : "transparent"
                Icon { x: 14; anchors.verticalCenter: parent.verticalCenter; name: tour.chapters[ch.index].icon; size: 20; fill: ch.on ? 1 : 0; color: ch.on ? M3.accent : M3.dim }
                Text { x: 46; width: parent.width - 58; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight; text: tour.chapters[ch.index].t; font.pixelSize: M3.tBody; font.weight: ch.on ? Font.Bold : Font.Normal; color: ch.on ? M3.accent : M3.ink }
                MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { tour.index = ch.index; tour.forceActiveFocus() } }
            }
        }
    }

    // ── 內容 ──
    Flickable {
        id: body
        x: side.x + side.width + 28; y: M3.top
        width: parent.width - x - 20; height: parent.height - y - 104
        contentHeight: column.height + 24; boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
        clip: contentHeight > height
        ScrollThumb { parent: body; target: body }
        Column {
            id: column
            width: body.width - 14; spacing: 16
            ParallelAnimation {
                id: intro
                NumberAnimation { target: column; property: "opacity"; from: 0; to: 1; duration: M3.dMed }
                NumberAnimation { target: heart; property: "scale"; from: 0.6; to: 1; duration: M3.dLong; easing.type: Easing.OutBack }
            }
            Row {
                width: parent.width; spacing: 24; topPadding: 6; bottomPadding: 6
                Item {
                    id: heart
                    width: 92; height: 92
                    Milk { anchors.fill: parent; radius: 46; fill: M3.dropA; fill2: M3.dropB; lift: 14 }
                    Icon { anchors.centerIn: parent; name: tour.chapter.icon; size: 44; fill: 1; color: M3.accentInk }
                }
                Column {
                    width: parent.width - 116; anchors.verticalCenter: parent.verticalCenter; spacing: 6
                    Text { width: parent.width; wrapMode: Text.WordWrap; text: tour.chapter.t; color: M3.ink; font.pixelSize: M3.tHeadline + 6; font.weight: Font.Bold }
                    Text { width: Math.min(parent.width, 760); wrapMode: Text.WordWrap; lineHeight: 1.35; text: tour.chapter.lead; color: M3.dim; font.pixelSize: M3.tBodyLg }
                }
            }
            // 兩欄：依序放進比較矮的那一欄
            Row {
                id: cols
                width: parent.width; spacing: 16
                readonly property int n: width > 820 && tour.chapter.sections.length > 1 ? 2 : 1
                readonly property var split: {
                    var out = [[], []], size = [0, 0]
                    tour.chapter.sections.forEach(function (s) {
                        var i = cols.n === 1 || size[0] <= size[1] ? 0 : 1
                        out[i].push(s); size[i] += 70 + s.items.reduce(function (h, t) { return h + 28 + Math.floor(t.length / 34) * 20 }, 0)
                    })
                    return out
                }
                Repeater {
                    model: cols.n
                    delegate: Column {
                        id: lane
                        required property int index
                        width: (cols.width - (cols.n - 1) * 16) / cols.n; spacing: 16
                        Repeater {
                            model: cols.split[lane.index]
                            delegate: Sheet {
                                required property var modelData
                                width: lane.width; height: sec.height + 44; lift: 14
                                Column {
                                    id: sec
                                    x: 26; y: 20; width: parent.width - 52; spacing: 9
                                    Text { text: modelData.h; width: parent.width; wrapMode: Text.WordWrap; color: M3.ink; font.pixelSize: M3.tBodyLg; font.weight: Font.Bold }
                                    Repeater {
                                        model: modelData.items
                                        delegate: Item {
                                            required property string modelData
                                            width: sec.width; height: line.height
                                            Rectangle { x: 1; y: line.font.pixelSize * 0.55; width: 8; height: 8; radius: 4; color: M3.lite }
                                            Text { id: line; x: 20; width: parent.width - 20; wrapMode: Text.Wrap; lineHeight: 1.35; text: modelData; textFormat: Text.PlainText; color: M3.ink; font.pixelSize: M3.tBody }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ── 進度與按鈕 ──
    Tube {
        id: bar
        x: body.x; y: parent.height - 82; width: body.width - 14; height: 14
        value: (tour.index + 1) / tour.chapters.length
    }
    PetView {
        id: guide
        property int steps: 0
        visible: Backend.settings.petEnabled !== false
        width: 40; height: 32; y: bar.y - 27
        x: bar.x + Math.max(0, bar.width * (tour.index + 1) / tour.chapters.length - 38)
        Behavior on x { NumberAnimation { duration: M3.calm ? 0 : 900; easing.type: Easing.InOutSine } }
        action: tour.last && steps === 0 ? "happy" : steps > 0 ? "walk" : "sit"
        Timer { interval: 100; repeat: true; running: tour.shown && guide.steps > 0; onTriggered: { guide.frame++; guide.steps-- } }
    }
    Row {
        x: body.x; y: parent.height - 56; spacing: 10
        Btn { text: "上一章"; kind: "outlined"; enabled: tour.index > 0; onClicked: tour.step(-1) }
        Btn { visible: tour.chapter.page >= 0; text: "前往這一頁"; icon: "open_in_new"; kind: "tonal"; onClicked: { var p = tour.chapter.page; tour.close(); tour.goPage(p) } }
    }
    Row {
        anchors.right: parent.right; anchors.rightMargin: 34; y: parent.height - 56; spacing: 10
        Text { anchors.verticalCenter: parent.verticalCenter; text: "第 " + (tour.index + 1) + " 章，共 " + tour.chapters.length + " 章"; color: M3.dim; font.pixelSize: M3.tLabel; rightPadding: 6 }
        Btn { visible: !tour.last; text: "跳過導覽"; kind: "text"; onClicked: tour.close() }
        Btn { text: tour.last ? "完成" : "下一章"; icon: tour.last ? "check" : ""; onClicked: tour.last ? tour.close() : tour.step(1) }
    }
}
