import QtQuick
import "."

Rectangle {
    id: sw
    property bool checked: false
    signal toggled(bool value)
    width: 48; height: 26; radius: M3.rXs
    color: checked ? M3.accent : "transparent"
    border.width: checked ? 0 : 1.5
    border.color: M3.ink
    Behavior on color { ColorAnimation { duration: M3.dShort } }
    Rectangle {
        id: knob
        anchors.verticalCenter: parent.verticalCenter
        width: hit.pressed ? 22 : 18; height: 18; radius: M3.rXs
        x: sw.checked ? parent.width - width - 4 : 4
        color: sw.checked ? M3.onAccent : M3.ink
        Behavior on x { NumberAnimation { duration: M3.dMed; easing.type: Easing.OutExpo } }
    }
    StateLayer { id: hit; anchors.fill: parent; radius: parent.radius; onClicked: { sw.checked = !sw.checked; sw.toggled(sw.checked) } }
}
