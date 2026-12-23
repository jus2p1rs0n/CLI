import QtQuick
import "."

Item {
    id: sw
    property bool checked: false
    signal toggled(bool value)
    implicitWidth: 52; implicitHeight: 30
    width: 52; height: 30
    activeFocusOnTab: true
    function flip() { sw.toggled(!sw.checked) }      // 開關只負責通知；狀態由外面的設定決定，才不會跟設定脫節
    Keys.onSpacePressed: flip()
    Rectangle {
        anchors.fill: parent; radius: height / 2
        color: M3.wellHi
        Rectangle {
            anchors.fill: parent; radius: height / 2
            opacity: sw.checked ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: M3.dMed } }
            gradient: Gradient { GradientStop { position: 0; color: M3.dropA } GradientStop { position: 1; color: M3.dropB } }
        }
    }
    Rectangle {
        id: knob
        readonly property real at: sw.checked ? sw.width - 26 : 4
        property real a: at
        property real b: at + 22
        Behavior on a { NumberAnimation { duration: sw.checked ? M3.dLong * 0.8 : M3.dMed * 0.7; easing.type: Easing.OutCubic } }
        Behavior on b { NumberAnimation { duration: sw.checked ? M3.dMed * 0.7 : M3.dLong * 0.8; easing.type: Easing.OutCubic } }
        x: a - (hit.pressed && sw.checked ? 4 : 0); width: b - a + (hit.pressed ? 4 : 0)
        height: 22 - Math.min(5, Math.max(0, b - a - 22) * 0.25)
        y: (sw.height - height) / 2; radius: height / 2
        color: sw.checked ? M3.accentInk : (M3.dark ? M3.dim : M3.sheet)
        Behavior on color { ColorAnimation { duration: M3.dMed } }
    }
    StateLayer { id: hit; anchors.fill: parent; radius: height / 2; onClicked: sw.flip() }
    FocusRing {}
}
