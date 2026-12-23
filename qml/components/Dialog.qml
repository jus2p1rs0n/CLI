import QtQuick
import "."

// 模態對話框：直接宣告子項即為內容。會自己移到視窗最上層，不受所在頁面的捲動或裁切影響
Item {
    id: dlg
    property string title: ""
    property string subtitle: ""
    property string icon: ""
    property int preferredWidth: 520
    property bool shown: false
    default property alias body: bodyCol.data
    signal closed()
    parent: M3.overlay
    anchors.fill: parent
    visible: opacity > 0.01
    opacity: shown ? 1 : 0
    z: 100
    Behavior on opacity { NumberAnimation { duration: M3.dMed } }

    function open() { shown = true; card.forceActiveFocus() }
    function close() { if (shown) { shown = false; dlg.closed() } }

    Rectangle {
        anchors.fill: parent; color: M3.mix(M3.ground, "#000000", M3.dark ? 0.55 : 0.32); opacity: M3.dark ? 0.72 : 0.5
        MouseArea { anchors.fill: parent; hoverEnabled: true; onClicked: dlg.close(); onWheel: (w) => w.accepted = true }
    }
    Sheet {
        id: card
        anchors.centerIn: parent
        width: Math.min(dlg.preferredWidth, dlg.width - 80)
        height: cardCol.height + 56
        radius: M3.rXxl
        lift: 34
        scale: dlg.shown ? 1 : 0.9
        Behavior on scale { NumberAnimation { duration: M3.dLong; easing.type: Easing.OutBack; easing.overshoot: 1.2 } }
        Keys.onEscapePressed: dlg.close()
        MouseArea { anchors.fill: parent }
        Column {
            id: cardCol
            x: 28; y: 28; width: parent.width - 56; spacing: 18
            Item {
                width: parent.width; height: Math.max(40, headCol.height)
                Icon { id: headIcon; visible: dlg.icon !== ""; anchors.verticalCenter: parent.verticalCenter; name: dlg.icon; size: 30; fill: 1; color: M3.accent }
                Column {
                    id: headCol
                    anchors.left: parent.left; anchors.leftMargin: headIcon.visible ? 44 : 0; anchors.right: shut.left; anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4
                    Text { width: parent.width; elide: Text.ElideRight; text: dlg.title; color: M3.ink; font.pixelSize: M3.tTitle; font.weight: Font.Bold }
                    Text { visible: dlg.subtitle !== ""; width: parent.width; text: dlg.subtitle; color: M3.dim; font.pixelSize: M3.tLabel; wrapMode: Text.WordWrap; lineHeight: 1.3 }
                }
                IconBtn { id: shut; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; icon: "close"; tip: "關閉"; size: 38; tone: M3.well; onClicked: dlg.close() }
            }
            Column { id: bodyCol; objectName: "dialogBody"; width: parent.width; spacing: 14 }
        }
    }
}
