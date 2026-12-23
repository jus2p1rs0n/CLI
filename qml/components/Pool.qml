import QtQuick
import "."

// 視窗底色：主題底色上有幾片珠光，shift 0→1 時光斑緩緩移動
Item {
    id: pool
    property real shift: 0
    Rectangle { anchors.fill: parent; color: M3.ground }
    ShaderEffect {
        visible: M3.gpu
        anchors.fill: parent
        readonly property vector2d res: Qt.vector2d(width, height)
        readonly property color base: M3.ground
        readonly property color a: M3.dark ? M3.alpha(M3.mix(M3.accent, M3.ground, 0.62), 0.62) : M3.alpha(M3.mix(M3.sheet, "#ffffff", 0.35), 0.75)
        readonly property color b: M3.dark ? M3.alpha(M3.mix(M3.c.tertiary, M3.ground, 0.76), 0.55) : M3.alpha(M3.mix(M3.lite, "#ffffff", 0.52), 0.46)
        readonly property color c: M3.dark ? M3.alpha(M3.mix(M3.ground, "#000000", 0.5), 0.6) : M3.alpha(M3.mix(M3.c.tertiary, "#ffffff", 0.74), 0.5)
        property real shift: pool.shift
        fragmentShader: "../shaders/pool.frag.qsb"
    }
}
