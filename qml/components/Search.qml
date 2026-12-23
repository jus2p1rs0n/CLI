import QtQuick
import "."

// 搜尋膠囊：打字就篩選，右邊的叉叉清空
Rectangle {
    id: s
    property alias text: input.text
    property string hint: "搜尋"
    signal accepted()
    function clear() { input.text = "" }
    function forceInput() { input.forceActiveFocus() }
    implicitWidth: 250; implicitHeight: 42
    radius: height / 2
    color: input.activeFocus ? M3.alpha(M3.accent, 0.10) : box.hovered ? M3.wellHi : M3.well
    border.width: input.activeFocus ? 2 : 0; border.color: M3.accent
    Behavior on color { ColorAnimation { duration: M3.dShort } }
    HoverHandler { id: box; cursorShape: Qt.IBeamCursor }
    Icon { x: 14; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 20; color: input.activeFocus ? M3.accent : M3.dim }
    TextInput {
        id: input
        x: 42; width: parent.width - 42 - (wipe.visible ? 40 : 16); height: parent.height
        verticalAlignment: TextInput.AlignVCenter; clip: true
        color: M3.ink; font.pixelSize: M3.tBody; selectByMouse: true
        selectionColor: M3.accent; selectedTextColor: M3.accentInk
        activeFocusOnTab: true
        onAccepted: s.accepted()
        Keys.onEscapePressed: (e) => { if (text !== "") text = ""; else e.accepted = false }
        Text { visible: input.text === ""; anchors.verticalCenter: parent.verticalCenter; text: s.hint; color: M3.dim; font.pixelSize: M3.tBody }
    }
    IconBtn { id: wipe; visible: input.text !== ""; anchors.right: parent.right; anchors.rightMargin: 5; anchors.verticalCenter: parent.verticalCenter; size: 32; iconSize: 17; icon: "close"; tip: "清空"; onClicked: { s.clear(); input.forceActiveFocus() } }
}
