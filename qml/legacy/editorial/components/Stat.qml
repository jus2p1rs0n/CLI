import QtQuick
import "."

// KPI 卡片：圖示、標籤、數值、補充說明
Rectangle {
    id: stat
    property string icon: "insights"
    property string label: ""
    property string value: ""
    property string note: ""
    property string trend: ""
    property bool good: true
    property int toneIndex: 0
    property int valueSize: M3.tTitle
    property bool interactive: false
    signal clicked()
    implicitHeight: 122
    color: "transparent"
    Rectangle { width: parent.width; height: hit.containsMouse && stat.interactive ? 4 : 2; color: hit.containsMouse && stat.interactive ? M3.accent : M3.ink }

    Text {
        y: 14
        text: stat.label; color: M3.ink
        font.pixelSize: M3.tLabel; font.weight: Font.DemiBold
    }
    Text {
        y: 38
        width: parent.width
        text: stat.value.replace(/([0-9][0-9.,]*)/g, "<font face='" + M3.display + "'>$1</font>"); textFormat: Text.StyledText; color: M3.ink
        font.pixelSize: stat.valueSize + 18
        elide: Text.ElideRight
    }
    Row {
        visible: stat.trend !== ""
        anchors.right: parent.right
        y: 14
        spacing: 4
        Icon {
            anchors.verticalCenter: parent.verticalCenter
            name: stat.good ? "trending_up" : "trending_down"; size: 15
            color: stat.good ? M3.c.success : M3.c.error
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: stat.trend; color: stat.good ? M3.c.success : M3.c.error
            font.pixelSize: M3.tMicro; font.weight: Font.DemiBold
        }
    }
    Text {
        visible: stat.note !== ""
        y: 100
        text: stat.note; color: M3.c.onSurfaceVariant
        font.pixelSize: M3.tMicro
        width: parent.width; elide: Text.ElideRight
    }
    StateLayer {
        id: hit; anchors.fill: parent; radius: stat.radius
        visible: stat.interactive; enabled: stat.interactive
        onClicked: stat.clicked()
    }
}
