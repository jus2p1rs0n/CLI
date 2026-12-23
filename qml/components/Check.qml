import QtQuick
import "."

Item {
    id: cb
    property bool checked: false
    property int size: 22
    signal toggled(bool value)
    implicitWidth: size
    implicitHeight: size
    activeFocusOnTab: true
    function flip() { cb.toggled(!cb.checked) }
    Keys.onSpacePressed: flip()
    Rectangle {
        anchors.fill: parent; radius: height * 0.38
        color: M3.wellHi
        Rectangle {
            anchors.centerIn: parent; width: cb.checked ? parent.width : 0; height: width; radius: height * 0.38
            Behavior on width { NumberAnimation { duration: M3.dMed; easing.type: Easing.OutBack } }
            gradient: Gradient { GradientStop { position: 0; color: M3.dropA } GradientStop { position: 1; color: M3.dropB } }
        }
        Icon { anchors.centerIn: parent; name: "check"; size: cb.size - 5; color: M3.accentInk; opacity: cb.checked ? 1 : 0; Behavior on opacity { NumberAnimation { duration: M3.dShort } } }
    }
    StateLayer { anchors.fill: parent; anchors.margins: -4; radius: height * 0.38; onClicked: cb.flip() }
    FocusRing { r: parent.height * 0.38 }
}
