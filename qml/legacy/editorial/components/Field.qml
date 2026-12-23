import QtQuick
import "."

Item {
    id: f
    property string label: ""
    property alias text: input.text
    property bool password: false
    signal accepted()
    implicitHeight: 64
    width: parent ? parent.width : implicitWidth
    function forceInput() { input.forceActiveFocus() }
    Text { id: lab; text: f.label; color: input.activeFocus ? M3.accent : M3.dim; font.pixelSize: M3.tLabel; font.weight: Font.DemiBold; x: 4 }
    Rectangle {
        y: lab.height + 4; width: parent.width; height: 44
        color: "transparent"
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: input.activeFocus ? 2 : 1; color: input.activeFocus ? M3.accent : M3.ink }
        TextInput { id: input; anchors.fill: parent; anchors.leftMargin: 4; anchors.rightMargin: 4; verticalAlignment: TextInput.AlignVCenter
            color: M3.c.onSurface; font.pixelSize: M3.tBody; echoMode: f.password ? TextInput.Password : TextInput.Normal; selectByMouse: true; clip: true
            selectionColor: M3.accent; selectedTextColor: M3.onAccent
            onAccepted: f.accepted() }
    }
}
