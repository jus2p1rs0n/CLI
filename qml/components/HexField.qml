import QtQuick
import "."

// 自訂顏色：打 #RRGGBB 按 Enter 套用，左邊的圓點隨打隨看
Rectangle {
    id: h
    property string value: ""
    signal picked(string color)
    readonly property string typed: { var t = input.text.trim(); return t.charAt(0) === "#" ? t : "#" + t }
    readonly property bool ok: /^#[0-9a-fA-F]{6}$/.test(typed)
    implicitWidth: 128; implicitHeight: 34
    radius: 17; color: input.activeFocus ? M3.alpha(M3.accent, 0.10) : M3.well
    border.width: input.activeFocus ? 2 : 0; border.color: ok ? M3.accent : M3.c.error
    onValueChanged: if (!input.activeFocus) input.text = value
    Component.onCompleted: input.text = value
    Rectangle { x: 7; width: 20; height: 20; radius: 10; anchors.verticalCenter: parent.verticalCenter; color: h.ok ? h.typed : M3.wellHi }
    TextInput {
        id: input
        x: 34; width: parent.width - 44; height: parent.height; verticalAlignment: TextInput.AlignVCenter; clip: true
        color: M3.ink; font.family: M3.mono; font.pixelSize: M3.tLabel; maximumLength: 7; selectByMouse: true
        selectionColor: M3.accent; selectedTextColor: M3.accentInk; activeFocusOnTab: true
        onAccepted: if (h.ok) { h.picked(h.typed.toLowerCase()); focus = false }
        onActiveFocusChanged: if (!activeFocus) text = h.value
        Keys.onEscapePressed: { text = h.value; focus = false }
    }
    HoverHandler { cursorShape: Qt.IBeamCursor; id: over }
    Tip { text: "打色碼，按 Enter 套用"; shown: over.hovered && !input.activeFocus }
}
