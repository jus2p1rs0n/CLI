import QtQuick
import QtQuick.Controls
import "../components"
import "TourData.js" as Data

// 全視窗的使用導覽。open() 打開；finished() 表示使用者看完或關掉。
Rectangle {
    id: tour
    property bool shown: false
    property int index: 0
    readonly property var chapters: Data.chapters
    readonly property var chapter: chapters[index]
    signal finished()
    signal goPage(int page)

    function open() { index = 0; shown = true; forceActiveFocus() }
    function close() { shown = false; finished() }
    function step(d) { index = Math.max(0, Math.min(chapters.length - 1, index + d)) }

    visible: opacity > 0.01
    opacity: shown ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: M3.dMed } }
    color: M3.c.surface
    onIndexChanged: { body.contentY = 0; intro.restart(); toc.positionViewAtIndex(index, ListView.Contain) }

    // 蓋住底下的頁面：滑鼠與滾輪不穿透
    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: function (w) { w.accepted = true } }

    Keys.onPressed: function (e) {
        if (e.key === Qt.Key_Escape) close()
        else if (e.key === Qt.Key_Right || e.key === Qt.Key_PageDown) step(1)
        else if (e.key === Qt.Key_Left || e.key === Qt.Key_PageUp) step(-1)
        else if (e.key === Qt.Key_Down) body.contentY = Math.min(Math.max(0, body.contentHeight - body.height), body.contentY + 80)
        else if (e.key === Qt.Key_Up) body.contentY = Math.max(0, body.contentY - 80)
        else return
        e.accepted = true
    }

    // ── 目錄 ──
    Rectangle {
        id: side
        x: 16; y: 16; width: 250; height: parent.height - 32
        radius: M3.rXl
        color: M3.c.surfaceContainer
        Text { id: head; x: 20; y: 18; text: "使用導覽"; color: M3.c.onSurface; font.pixelSize: 20; font.weight: Font.Bold }
        Text { anchors.right: parent.right; anchors.rightMargin: 18; anchors.verticalCenter: head.verticalCenter
               text: (tour.index + 1) + " / " + tour.chapters.length; color: M3.c.onSurfaceVariant; font.pixelSize: M3.tLabel }
        ListView {
            id: toc
            x: 10; y: 58; width: parent.width - 20; height: parent.height - 70
            clip: true
            model: tour.chapters.length
            delegate: Rectangle {
                width: toc.width; height: 34; radius: M3.rSm
                color: index === tour.index ? M3.c.secondaryContainer : hover.containsMouse ? M3.c.surfaceContainerHighest : "transparent"
                Icon { x: 12; anchors.verticalCenter: parent.verticalCenter; name: tour.chapters[index].icon; size: 16
                       color: index === tour.index ? M3.c.onSecondaryContainer : M3.c.onSurfaceVariant }
                Text { x: 38; width: parent.width - 46; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideRight
                       text: tour.chapters[index].t; font.pixelSize: M3.tBody
                       font.weight: index === tour.index ? Font.DemiBold : Font.Normal
                       color: index === tour.index ? M3.c.onSecondaryContainer : M3.c.onSurface }
                MouseArea { id: hover; anchors.fill: parent; hoverEnabled: true; onClicked: { tour.index = index; tour.forceActiveFocus() } }
            }
        }
    }

    // ── 內容 ──
    Flickable {
        id: body
        x: side.width + 40; y: 16
        width: parent.width - x - 16; height: parent.height - 96
        contentHeight: column.height + 20
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        Column {
            id: column
            width: Math.min(body.width - 16, 900)
            x: (body.width - width) / 2
            spacing: 16
            NumberAnimation { id: intro; target: column; property: "opacity"; from: 0; to: 1; duration: 350 }

            // 章節封面
            Rectangle {
                width: parent.width; height: Math.max(150, lead.height + 92)
                radius: M3.rXl; color: M3.c.primaryContainer; clip: true
                Repeater {
                    model: 3
                    delegate: Rectangle {
                        id: ring
                        width: 80 + index * 60; height: width; radius: width / 2
                        x: parent.width - 80 - width / 2; y: 40 - height / 2 + 34
                        color: "transparent"; border.width: 2; border.color: M3.alpha(M3.c.onPrimaryContainer, 0.18)
                        SequentialAnimation on scale {
                            running: tour.visible; loops: Animation.Infinite
                            PauseAnimation { duration: index * 260 }
                            NumberAnimation { from: 1; to: 1.12; duration: 1100; easing.type: Easing.InOutSine }
                            NumberAnimation { from: 1.12; to: 1; duration: 1100; easing.type: Easing.InOutSine }
                        }
                    }
                }
                Icon { x: parent.width - 80 - width / 2; y: 74 - height / 2; name: tour.chapter.icon; size: 44; color: M3.c.onPrimaryContainer }
                Text { x: 26; y: 22; text: tour.chapter.t; color: M3.c.onPrimaryContainer; font.pixelSize: 30; font.weight: Font.Bold }
                Text { id: lead; x: 26; y: 70; width: parent.width - 220; wrapMode: Text.Wrap; lineHeight: 1.35
                       text: tour.chapter.lead; color: M3.c.onPrimaryContainer; font.pixelSize: M3.tBody + 1 }
            }

            Repeater {
                model: tour.chapter.sections
                delegate: Rectangle {
                    required property var modelData
                    width: column.width; height: sec.height + 32
                    radius: M3.rXl; color: M3.c.surfaceContainer
                    Column {
                        id: sec
                        x: 22; y: 16; width: parent.width - 44; spacing: 9
                        Text { text: modelData.h; width: parent.width; wrapMode: Text.Wrap; color: M3.c.primary; font.pixelSize: M3.tBody + 2; font.weight: Font.DemiBold }
                        Repeater {
                            model: modelData.items
                            delegate: Item {
                                required property string modelData
                                width: sec.width; height: line.height
                                Rectangle { x: 2; y: 8; width: 6; height: 6; radius: 3; color: M3.c.primary }
                                Text { id: line; x: 18; width: parent.width - 18; wrapMode: Text.Wrap; lineHeight: 1.3
                                       text: modelData; textFormat: Text.PlainText; color: M3.c.onSurface; font.pixelSize: M3.tBody }
                            }
                        }
                    }
                }
            }
        }
    }

    // ── 底部按鈕 ──
    Rectangle {
        x: body.x; y: parent.height - 68; width: body.width; height: 4; radius: 2
        color: M3.c.surfaceContainerHighest
        Rectangle { height: 4; radius: 2; color: M3.c.primary
                    width: parent.width * (tour.index + 1) / tour.chapters.length
                    Behavior on width { NumberAnimation { duration: M3.dMed } } }
    }
    Row {
        x: body.x; y: parent.height - 52; spacing: 10
        Btn { text: "上一章"; icon: "arrow_back"; kind: "outlined"; enabled: tour.index > 0; onClicked: tour.step(-1) }
        Btn { visible: tour.chapter.page >= 0; text: "前往這一頁"; icon: "open_in_new"; kind: "tonal"
              onClicked: { var p = tour.chapter.page; tour.close(); tour.goPage(p) } }
    }
    Row {
        anchors.right: parent.right; anchors.rightMargin: 16; y: parent.height - 52; spacing: 10
        Btn { text: "跳過導覽"; kind: "text"; visible: tour.index < tour.chapters.length - 1; onClicked: tour.close() }
        Btn { text: tour.index < tour.chapters.length - 1 ? "下一章" : "完成"
              icon: tour.index < tour.chapters.length - 1 ? "arrow_forward" : "check"
              onClicked: tour.index < tour.chapters.length - 1 ? tour.step(1) : tour.close() }
    }
}
