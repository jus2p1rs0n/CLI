import QtQuick
import Cool 1.0
import "../components"

// 視窗按鈕：縮小、放大、關閉。點擊由 Shell 處理，這裡只負責畫；放在最上層，導覽和鎖定畫面打開時也按得到
Glass {
    id: caps
    required property var win
    visible: Shell.framed
    width: 3 * 34 + 10; height: 46
    x: win.width - width - 14; y: 10
    Repeater {
        model: ["remove", caps.win.visibility === 4 ? "filter_none" : "crop_square", "close"]
        delegate: Rectangle {
            id: cap
            required property var modelData
            required property int index
            readonly property bool over: Shell.capHover === index + 1
            x: 6 + index * 34; anchors.verticalCenter: parent.verticalCenter
            width: 30; height: 30; radius: 15
            color: !over ? "transparent" : index === 2 ? M3.c.error : M3.wellHi
            scale: Shell.capPressed === index + 1 ? 0.86 : 1
            Behavior on scale { NumberAnimation { duration: M3.dShort; easing.type: Easing.OutBack } }
            Behavior on color { ColorAnimation { duration: M3.dShort } }
            Icon { anchors.centerIn: parent; name: cap.modelData; size: cap.index === 2 ? 18 : 16; color: cap.over && cap.index === 2 ? M3.c.onError : M3.ink }
        }
    }
    // 感應範圍比圖示大，關閉鈕一路延伸到視窗右上角
    Item { id: capMin; x: 0; y: -caps.y; width: 40; height: caps.height + caps.y }
    Item { id: capMax; x: 40; y: -caps.y; width: 34; height: caps.height + caps.y }
    Item { id: capClose; x: 74; y: -caps.y; width: caps.width - 74 + 14; height: caps.height + caps.y }
    Component.onCompleted: Shell.setCaptionButtons(capMin, capMax, capClose)
}
