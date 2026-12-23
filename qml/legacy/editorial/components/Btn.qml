import QtQuick
import "."

// kind: filled | tonal | outlined | text
Rectangle {
    id: btn
    property string text: ""
    property string icon: ""
    property string kind: "filled"
    property bool small: false
    property bool danger: false
    signal clicked()
    readonly property color bg: kind === "filled" ? (danger ? M3.c.error : hit.containsMouse ? M3.accent : M3.ink) : "transparent"
    readonly property color fg: kind === "filled" ? (danger ? M3.c.onError : hit.containsMouse ? M3.onAccent : M3.paper)
                              : (danger ? M3.c.error : M3.ink)
    implicitHeight: small ? 32 : 42
    implicitWidth: row.implicitWidth + (small ? 26 : 40)
    opacity: enabled ? 1 : 0.35
    radius: M3.rXs
    color: bg
    border.width: kind === "outlined" || kind === "tonal" ? 1.5 : 0
    border.color: danger ? M3.c.error : kind === "tonal" ? M3.rule : M3.ink
    Behavior on color { ColorAnimation { duration: M3.dShort } }
    // 文字按鈕：滑過時拉出一條強調色底線
    Rectangle {
        visible: btn.kind === "text"
        anchors.bottom: parent.bottom; anchors.bottomMargin: 2
        x: row.x; height: 2; color: btn.danger ? M3.c.error : M3.accent
        width: hit.containsMouse ? row.width : 0
        Behavior on width { NumberAnimation { duration: M3.dMed; easing.type: Easing.OutExpo } }
    }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 8
        Icon { visible: btn.icon !== ""; name: btn.icon; size: btn.small ? 16 : 18; color: btn.fg; anchors.verticalCenter: parent.verticalCenter }
        Text { text: btn.text; visible: text !== ""; color: btn.fg; font.pixelSize: btn.small ? M3.tLabel : M3.tBody; font.weight: Font.DemiBold; anchors.verticalCenter: parent.verticalCenter }
    }
    StateLayer { id: hit; anchors.fill: parent; radius: btn.radius; color: btn.fg; onClicked: if (btn.enabled) btn.clicked() }
}
