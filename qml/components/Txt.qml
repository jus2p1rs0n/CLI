import QtQuick
import "."

// 一般文字：soft = 次要文字
Text {
    property bool soft: false
    color: soft ? M3.dim : M3.ink
    font.pixelSize: M3.tBody
}
