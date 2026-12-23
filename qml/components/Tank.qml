import QtQuick
import "."

// 水槽：玻璃容器裝著主色液體。放進來的內容會被當成「刻在玻璃後面的字」，水淹過去就換成亮色並輕輕晃動。
// energy 是水的晃動程度，poke() 讓它晃起來；幾秒後平靜，動畫就完全停止、不再重畫。
Item {
    id: tank
    property real value: 0                    // 0–1
    property real radius: M3.rXxl
    property real wall: 9
    property real energy: 0
    property real t: 1.7
    property real tilt: 0
    property alias ink: inkHolder.data
    property alias spotAt: hover.at
    readonly property real inner: height - wall * 2
    readonly property real shown: rise.v
    readonly property real level: wall + inner * (1 - Math.max(0.045, Math.min(0.965, shown)))   // 水面的 y
    readonly property real amp: 0.55 + energy * 5.2
    function surface(x) { return level + amp * M3.wave(x, t, 0) + tilt * (x / Math.max(1, width) - 0.5) }
    function poke(k) { if (!M3.calm) { energy = Math.min(1, energy + k); flow.restart() } }

    QtObject { id: rise; property real v: 0; Behavior on v { NumberAnimation { duration: M3.calm ? 0 : 1500; easing.type: Easing.OutCubic } } }
    Component.onCompleted: rise.v = Qt.binding(function () { return tank.value })
    onValueChanged: poke(0.5)

    FrameAnimation {
        id: flow
        running: false
        onTriggered: {
            var dt = Math.min(0.05, frameTime)
            tank.t += dt * (0.35 + 0.65 * Math.min(1, tank.energy * 2.2))
            tank.energy *= Math.pow(0.55, dt)
            tank.tilt *= Math.pow(0.16, dt)
            if (tank.energy < 0.012 && Math.abs(tank.tilt) < 0.4) stop()
        }
    }

    Item { id: inkHolder; anchors.fill: parent; anchors.margins: -34 }
    ShaderEffect {
        visible: M3.gpu
        anchors.fill: parent; anchors.margins: -34
        readonly property vector2d res: Qt.vector2d(width, height)
        readonly property real pad: 34
        readonly property real r: tank.radius
        readonly property real wall: tank.wall
        readonly property real level: 34 + tank.level
        readonly property real amp: tank.amp
        readonly property real tilt: tank.tilt
        readonly property real t: tank.t
        readonly property color lite: M3.lite
        readonly property color deep: M3.deep
        readonly property color air: M3.alpha(M3.dark ? M3.c.surfaceContainerLow : M3.sheet, M3.dark ? 0.7 : 0.65)
        readonly property color inkA: M3.ink
        readonly property color inkB: M3.accentInk
        readonly property color shade2: M3.dark ? Qt.rgba(0, 0, 0, 0.5) : M3.alpha(M3.mix(M3.accent, "#000000", 0.12), 0.40)
        readonly property real rim: M3.dark ? 0.55 : 1
        readonly property real fizz: Math.min(1, 0.35 + tank.energy * 2)
        readonly property vector2d spot: hover.at
        property real glow: hover.hovered ? 1 : 0
        Behavior on glow { NumberAnimation { duration: 260 } }
        readonly property var ink: ShaderEffectSource { sourceItem: inkHolder; hideSource: M3.gpu; smooth: true }
        fragmentShader: "../shaders/tank.frag.qsb"
    }
    Rectangle {
        visible: !M3.gpu; z: -1
        anchors.fill: parent; radius: tank.radius; color: M3.sheet
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: parent.height - tank.level; radius: tank.radius; color: M3.lite }
    }
    HoverHandler {
        id: hover
        enabled: !M3.calm
        property vector2d at: Qt.vector2d(point.position.x, point.position.y)
        property real lastX: 0
        onPointChanged: {
            var dx = point.position.x - lastX
            lastX = point.position.x
            if (hovered && Math.abs(dx) < 200 && point.position.y > tank.level - 30) tank.poke(Math.min(0.05, Math.abs(dx) * 0.0011))
        }
    }
}
