import QtQuick
import Cool 1.0
import "."

// 沒有資料時：你的寵物坐在那裡等，加上說明與一個可選動作
Item {
    id: es
    property string icon: "inbox"
    property string title: "沒有資料"
    property string desc: ""
    property string actionText: ""
    property string mood: "sit"
    signal action()
    implicitHeight: col.height + 48
    width: parent ? parent.width : 0
    Column {
        id: col
        anchors.centerIn: parent
        spacing: 8
        PetView {
            visible: Backend.settings.petEnabled !== false
            anchors.horizontalCenter: parent.horizontalCenter
            width: 80; height: 64; action: es.mood
            Timer { interval: 900; repeat: true; running: es.visible && parent.visible && !M3.calm; onTriggered: parent.frame++ }
        }
        Icon { visible: Backend.settings.petEnabled === false; anchors.horizontalCenter: parent.horizontalCenter; name: es.icon; size: 44; color: M3.dim }
        Text { anchors.horizontalCenter: parent.horizontalCenter; text: es.title; color: M3.ink; font.pixelSize: M3.tBodyLg; font.weight: Font.Bold }
        Text {
            visible: es.desc !== ""
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(380, es.width - 40)
            text: es.desc; color: M3.dim; font.pixelSize: M3.tLabel; lineHeight: 1.3
            horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
        }
        Item { visible: es.actionText !== ""; width: 1; height: 4 }
        Btn { visible: es.actionText !== ""; anchors.horizontalCenter: parent.horizontalCenter; text: es.actionText; small: true; onClicked: es.action() }
    }
}
