import QtQuick
import "."

// 滑桿：液柱＋圓鈕，可拖曳、可點軌道、可用左右鍵
Item {
    id: s
    property real value: 0
    property real from: 0
    property real to: 1
    property real step: 0
    property string suffix: ""
    property int decimals: 0
    property bool showValue: true
    signal moved(real v)
    implicitHeight: 48
    implicitWidth: 220
    activeFocusOnTab: true
    Keys.onLeftPressed: nudge(-1)
    Keys.onRightPressed: nudge(1)
    function nudge(d) { var k = step > 0 ? step : (to - from) / 20; var v = Math.max(from, Math.min(to, value + d * k)); if (v !== value) moved(v) }

    // 拖曳中的暫存值：不直接改 value，才不會把使用者綁定的 value（例如 Backend 設定）弄斷；放開後恢復跟隨外部值
    property real dragValue: NaN
    readonly property real current: isNaN(dragValue) ? value : dragValue
    readonly property real ratio: Math.max(0, Math.min(1, (current - from) / Math.max(0.000001, to - from)))
    readonly property string shown: Number(current).toFixed(decimals) + suffix
    readonly property real knobW: 26
    readonly property real reach: width - knobW

    function apply(px) {
        var t = Math.max(0, Math.min(1, (px - knobW / 2) / Math.max(1, reach)))
        var v = from + t * (to - from)
        if (step > 0) v = from + Math.round((v - from) / step) * step
        v = Math.max(from, Math.min(to, v))
        if (v !== s.current) { s.dragValue = v; s.moved(v) }
    }

    Text { visible: s.showValue; anchors.right: parent.right; y: -4; text: s.shown; color: M3.accent; font.pixelSize: M3.tLabel; font.weight: Font.Bold }

    Tube {
        id: track
        y: 24; width: parent.width; height: 14
        value: (s.knobW / 2 + s.reach * s.ratio) / Math.max(1, width)
        Behavior on shown { NumberAnimation { duration: hit.pressed ? 0 : M3.dMed; easing.type: Easing.OutCubic } }
    }
    Item {
        x: s.reach * s.ratio; y: 31 - height / 2
        width: s.knobW; height: s.knobW
        Behavior on x { enabled: !hit.pressed; NumberAnimation { duration: M3.dMed; easing.type: Easing.OutCubic } }
        scale: hit.pressed ? 1.14 : hit.containsMouse ? 1.06 : 1
        Behavior on scale { NumberAnimation { duration: M3.dMed; easing.type: Easing.OutBack } }
        Milk { anchors.fill: parent; radius: height / 2; lift: 7; fill: M3.dark ? M3.mix(M3.ink, M3.accent, 0.15) : M3.sheet }
        FocusRing { visible: s.activeFocus }
    }
    MouseArea {
        id: hit
        anchors.fill: parent; anchors.topMargin: 12
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        preventStealing: true
        onPressed: (m) => s.apply(m.x)
        onPositionChanged: (m) => { if (pressed) s.apply(m.x) }
        onReleased: s.dragValue = NaN
        onCanceled: s.dragValue = NaN
    }
}
