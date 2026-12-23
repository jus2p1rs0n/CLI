import QtQuick
import "."

// 玻璃：模糊並折射後面的內容（M3.backdrop）。必須直接放在視窗的最上層，座標才對得上。
// drop 是第二塊玻璃（相對於自己的座標），會跟主體黏在一起，像水滴從上面垂下來。
Item {
    id: g
    property real radius: height / 2
    property rect drop: Qt.rect(0, 0, 0, 0)
    property real dropRadius: 22
    property real melt: 26
    property real reachX: 0           // 左右與下方要多留多少空間給 drop
    property real reachY: 0
    property color tint: M3.glassTint
    property real blur: 11
    property real bend: 26
    property bool glint: true
    readonly property real pad: 32
    default property alias content: inner.data

    Loader {
        anchors.fill: parent
        anchors.margins: -g.pad; anchors.leftMargin: -g.pad - g.reachX; anchors.rightMargin: -g.pad - g.reachX; anchors.bottomMargin: -g.pad - g.reachY
        sourceComponent: M3.gpu && M3.backdrop ? shader : plain
    }
    Component {
        id: shader
        ShaderEffect {
            id: fx
            readonly property real ox: g.pad + g.reachX
            readonly property vector2d res: Qt.vector2d(width, height)
            readonly property vector4d boxA: Qt.vector4d(ox + g.width / 2, g.pad + g.height / 2, g.width / 2, g.height / 2)
            readonly property vector4d boxB: g.drop.width > 1 ? Qt.vector4d(ox + g.drop.x + g.drop.width / 2, g.pad + g.drop.y + g.drop.height / 2, g.drop.width / 2, g.drop.height / 2) : Qt.vector4d(0, 0, 0, 0)
            readonly property real ra: g.radius
            readonly property real rb: g.dropRadius
            readonly property real melt: g.melt
            readonly property color tint: g.tint
            readonly property color shade2: M3.glassShade
            readonly property real bend: g.bend
            readonly property real blur: g.blur
            readonly property real rim: M3.dark ? 0.5 : 1
            readonly property vector2d origin: Qt.vector2d(0, 0)
            readonly property vector2d srcSize: res
            readonly property vector2d spot: Qt.vector2d(ox + hover.point.position.x, g.pad + hover.point.position.y)
            property real sheen: hover.hovered ? 1 : 0
            Behavior on sheen { NumberAnimation { duration: 220 } }
            readonly property var src: ShaderEffectSource {
                sourceItem: M3.backdrop
                sourceRect: Qt.rect(g.x - fx.ox, g.y - g.pad, fx.width, fx.height)
                mipmap: true; smooth: true
            }
            fragmentShader: "../shaders/glass.frag.qsb"
        }
    }
    Component {
        id: plain
        Item {
            Rectangle { x: g.pad + g.reachX; y: g.pad; width: g.width; height: g.height; radius: g.radius; color: M3.sheetHi }
            Rectangle { visible: g.drop.width > 1; x: g.pad + g.reachX + g.drop.x; y: g.pad + g.drop.y; width: g.drop.width; height: g.drop.height; radius: g.dropRadius; color: M3.sheetHi }
        }
    }
    HoverHandler { id: hover; enabled: g.glint && !M3.calm }
    Item { id: inner; anchors.fill: parent }
}
