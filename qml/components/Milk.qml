import QtQuick
import "."

// 乳白面的材質本身（不含內容）。鋪在元件底下，會自己往外多畫一圈放影子
Item {
    id: k
    property real radius: M3.rXl
    property color fill: M3.sheet
    property color fill2: fill
    property color shade: M3.shade
    property real lift: 20            // 0 = 沒有影子
    property real rim: M3.dark ? 0.45 : 1
    property vector2d spot: Qt.vector2d(0, 0)
    property real glow: 0
    property color glowColor: M3.alpha(M3.lite, 0.22)

    Loader {
        readonly property real pad: k.lift > 0 ? Math.ceil(6 + k.lift * 1.5) : 2
        anchors.fill: parent; anchors.margins: M3.gpu ? -pad : 0
        sourceComponent: M3.gpu ? shader : plain
    }
    Component {
        id: shader
        ShaderEffect {
            readonly property vector2d res: Qt.vector2d(width, height)
            readonly property real pad: parent.pad
            readonly property real r: k.radius
            readonly property color fill: k.fill
            readonly property color fill2: k.fill2
            readonly property color shade2: k.shade
            readonly property real lift: k.lift
            readonly property real rim: k.rim
            readonly property vector2d spot: k.spot
            readonly property real glow: k.glow
            readonly property color glowColor: k.glowColor
            fragmentShader: "../shaders/milk.frag.qsb"
        }
    }
    Component { id: plain; Rectangle { radius: k.radius; color: k.fill } }
}
