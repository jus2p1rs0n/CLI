import QtQuick
import "."

// 液柱：進度條與月份柱。value 是總量、part 是其中一段（0–1），mark 是門檻線
Item {
    id: tube
    property real value: 0.5
    property real part: 0
    property bool vertical: false
    property real mark: 0
    property color track: M3.well
    property color lo: M3.deep
    property color hi: M3.lite
    property color markColor: M3.alpha(M3.ink, 0.55)
    property real radius: Math.min(width, height) / 2
    property real amp: 0
    property real t: 0
    property real shown: 0
    property real shownPart: 0
    implicitWidth: vertical ? 30 : 200
    implicitHeight: vertical ? 160 : 12
    Component.onCompleted: { shown = Qt.binding(function () { return value }); shownPart = Qt.binding(function () { return part }) }
    Behavior on shown { NumberAnimation { duration: M3.calm ? 0 : 900; easing.type: Easing.OutExpo } }
    Behavior on shownPart { NumberAnimation { duration: M3.calm ? 0 : 900; easing.type: Easing.OutExpo } }

    ShaderEffect {
        visible: M3.gpu
        anchors.fill: parent
        readonly property vector2d res: Qt.vector2d(width, height)
        readonly property real r: tube.radius
        readonly property real level: Math.max(0, Math.min(1, tube.shown))
        readonly property real mid: Math.max(0, Math.min(1, tube.shownPart))
        readonly property real vertical: tube.vertical ? 1 : 0
        readonly property real amp: tube.amp
        readonly property real t: tube.t
        readonly property color track: tube.track
        readonly property color lo: tube.lo
        readonly property color hi: tube.hi
        readonly property real rim: 1
        readonly property real mark: tube.mark
        readonly property color markColor: tube.markColor
        fragmentShader: "../shaders/tube.frag.qsb"
    }
    Rectangle {
        visible: !M3.gpu
        anchors.fill: parent; radius: tube.radius; color: tube.track
        Rectangle {
            radius: tube.radius; color: tube.hi
            width: tube.vertical ? parent.width : parent.width * Math.min(1, tube.shown)
            height: tube.vertical ? parent.height * Math.min(1, tube.shown) : parent.height
            anchors.bottom: parent.bottom
        }
    }
}
