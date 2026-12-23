import QtQuick
import "."

// kind: filled（主色水滴）| tonal | outlined（凹面）| text
Item {
    id: btn
    property string text: ""
    property string icon: ""
    property string kind: "filled"
    property bool small: false
    property bool danger: false
    signal clicked()
    readonly property bool solid: kind === "filled"
    readonly property color fg: solid ? (danger ? M3.c.onError : M3.accentInk) : danger ? M3.c.error : kind === "outlined" ? M3.ink : M3.accent
    implicitHeight: small ? 34 : 42
    implicitWidth: row.implicitWidth + (small ? 28 : 40)
    opacity: enabled ? 1 : 0.42
    activeFocusOnTab: true
    Keys.onSpacePressed: btn.clicked()
    Keys.onReturnPressed: btn.clicked()
    transform: Jelly { target: btn; pressed: hit.pressed }

    Loader {
        anchors.fill: parent
        active: btn.solid
        sourceComponent: Milk {
            radius: btn.height / 2
            fill: btn.danger ? Qt.lighter(M3.c.error, 1.12) : M3.dropA
            fill2: btn.danger ? M3.c.error : M3.dropB
            lift: btn.small ? 5 : 8
            rim: 0.75
        }
    }
    Rectangle {
        visible: !btn.solid && btn.kind !== "text"
        anchors.fill: parent; radius: height / 2
        color: btn.danger ? M3.alpha(M3.c.error, 0.13) : btn.kind === "outlined" ? M3.well : M3.wash
        Behavior on color { ColorAnimation { duration: M3.dShort } }
    }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 7
        Icon { visible: btn.icon !== ""; name: btn.icon; size: btn.small ? 17 : 19; color: btn.fg; anchors.verticalCenter: parent.verticalCenter }
        Text { text: btn.text; visible: text !== ""; color: btn.fg; font.pixelSize: btn.small ? M3.tLabel : M3.tBody; font.weight: Font.Bold; anchors.verticalCenter: parent.verticalCenter }
    }
    StateLayer { id: hit; anchors.fill: parent; radius: btn.height / 2; color: btn.fg; disabled: !btn.enabled; onClicked: btn.clicked() }
    FocusRing {}
}
