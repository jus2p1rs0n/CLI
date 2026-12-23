import QtQuick
import Cool 1.0
import "../components"

// 閒置自動鎖定
Item {
    id: lock
    required property var win
    visible: win.locked
    onVisibleChanged: if (visible && field.visible) field.forceInput()
    Pool { anchors.fill: parent; shift: 1 }
    MouseArea { anchors.fill: parent; hoverEnabled: true; onWheel: (w) => w.accepted = true }
    Sheet {
        anchors.centerIn: parent
        width: 420; height: col.height + 72; radius: M3.rXxl; lift: 34
        Column {
            id: col
            anchors.horizontalCenter: parent.horizontalCenter; y: 36
            width: parent.width - 72; spacing: 14
            PetView {
                visible: Backend.settings.petEnabled !== false
                anchors.horizontalCenter: parent.horizontalCenter
                width: 120; height: 96; action: "sleep"
                Timer { interval: 900; repeat: true; running: lock.visible && !M3.calm; onTriggered: parent.frame++ }
            }
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "已鎖定"; color: M3.ink; font.pixelSize: M3.tHeadline; font.weight: Font.Bold }
            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; text: "閒置超過 " + lock.win.lockAfter + " 分鐘，畫面先收起來了。"; color: M3.dim; font.pixelSize: M3.tBody }
            Field { id: field; password: true; hint: "輸入帳號密碼"; visible: Backend.hasUnlockPassword(); onAccepted: lock.tryUnlock() }
            Text { visible: lock.win.unlockError !== ""; width: parent.width; horizontalAlignment: Text.AlignHCenter; text: lock.win.unlockError; color: M3.c.error; font.pixelSize: M3.tLabel; font.weight: Font.Bold }
            Btn { anchors.horizontalCenter: parent.horizontalCenter; text: "解鎖"; icon: "lock_open"; onClicked: lock.tryUnlock() }
        }
    }
    function tryUnlock() { if (!win.unlockWith(field.text)) field.forceInput(); field.text = "" }
}
