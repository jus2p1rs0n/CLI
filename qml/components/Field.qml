import QtQuick
import "."

Item {
    id: f
    property string label: ""
    property alias text: input.text
    property alias hint: ghost.text
    property bool password: false
    property alias max: input.maximumLength
    signal accepted()
    implicitHeight: (lab.visible ? lab.height + 6 : 0) + 44
    width: parent ? parent.width : implicitWidth
    function forceInput() { input.forceActiveFocus() }
    Text { id: lab; visible: f.label !== ""; text: f.label; color: input.activeFocus ? M3.accent : M3.dim; font.pixelSize: M3.tLabel; font.weight: Font.Bold; x: 16 }
    Rectangle {
        y: f.implicitHeight - height; width: parent.width; height: 44
        radius: height / 2; color: input.activeFocus ? M3.alpha(M3.accent, 0.08) : box.hovered ? M3.wellHi : M3.well
        border.width: input.activeFocus ? 2 : 0; border.color: M3.accent
        Behavior on color { ColorAnimation { duration: M3.dShort } }
        HoverHandler { id: box; cursorShape: Qt.IBeamCursor }
        Text { id: ghost; visible: input.text === "" && !input.activeFocus; x: 18; anchors.verticalCenter: parent.verticalCenter; color: M3.dim; opacity: 0.8; font.pixelSize: M3.tBody }
        TextInput {
            id: input; anchors.fill: parent; anchors.leftMargin: 18; anchors.rightMargin: 18; verticalAlignment: TextInput.AlignVCenter
            color: M3.ink; font.pixelSize: M3.tBody; echoMode: f.password ? TextInput.Password : TextInput.Normal; selectByMouse: true; clip: true
            selectionColor: M3.accent; selectedTextColor: M3.accentInk
            activeFocusOnTab: true
            onAccepted: f.accepted()
        }
    }
}
