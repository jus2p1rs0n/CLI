import QtQuick
import "."

// 多行輸入：貼很多網址用
Item {
    id: f
    property string label: ""
    property alias text: input.text
    property string hint: ""
    property int boxHeight: 120
    implicitHeight: (lab.visible ? lab.height + 6 : 0) + boxHeight
    width: parent ? parent.width : implicitWidth
    function forceInput() { input.forceActiveFocus() }
    Text { id: lab; visible: f.label !== ""; x: 16; text: f.label; color: input.activeFocus ? M3.accent : M3.dim; font.pixelSize: M3.tLabel; font.weight: Font.Bold }
    Rectangle {
        y: f.implicitHeight - height; width: parent.width; height: f.boxHeight; radius: 22
        color: input.activeFocus ? M3.alpha(M3.accent, 0.08) : box.hovered ? M3.wellHi : M3.well
        border.width: input.activeFocus ? 2 : 0; border.color: M3.accent
        HoverHandler { id: box; cursorShape: Qt.IBeamCursor }
        Text { visible: input.text === "" && !input.activeFocus; x: 18; y: 13; text: f.hint; color: M3.dim; opacity: 0.8; font.pixelSize: M3.tBody }
        Flickable {
            id: view
            x: 18; y: 12; width: parent.width - 36; height: parent.height - 24
            contentHeight: input.height; clip: true; boundsBehavior: Flickable.StopAtBounds; acceptedButtons: Qt.NoButton
            function keep(r) { if (r.y < contentY) contentY = r.y; else if (r.y + r.height > contentY + height) contentY = r.y + r.height - height }
            TextEdit {
                id: input
                width: view.width; height: Math.max(implicitHeight, view.height); wrapMode: TextEdit.WrapAnywhere; textFormat: TextEdit.PlainText
                color: M3.ink; font.pixelSize: M3.tBody; selectByMouse: true; selectionColor: M3.accent; selectedTextColor: M3.accentInk
                activeFocusOnTab: true; KeyNavigation.priority: KeyNavigation.BeforeItem
                onCursorRectangleChanged: view.keep(cursorRectangle)
            }
        }
    }
}
