import QtQuick
import "."

// 按下時被壓扁一點，放開會彈回來。用法：transform: Jelly { target: 元件; pressed: 觸控區.pressed }
Scale {
    property Item target
    property bool pressed: false
    origin.x: target ? target.width / 2 : 0
    origin.y: target ? target.height / 2 : 0
    xScale: pressed && target ? 1 + 5 / Math.max(40, target.width) : 1
    yScale: pressed && target ? 1 - 3.4 / Math.max(20, target.height) : 1
    Behavior on xScale { enabled: !M3.calm; SpringAnimation { spring: 5; damping: 0.2; epsilon: 0.001 } }
    Behavior on yScale { enabled: !M3.calm; SpringAnimation { spring: 5; damping: 0.2; epsilon: 0.001 } }
}
