import QtQuick
import Cool 1.0
import "../components"

// 瀏覽器頁：有頭（/show）開出的瀏覽器視窗由本程式接管，顯示在下方的視窗區。
// 真正的視窗由 Main.qml 裡的 WindowHost 管理（一直存在）；這一頁只負責標題列、清單與空狀態。
Item {
    id: root
    objectName: "browserPage"
    signal navigate(int page)
    signal notify(string text)
    signal openTerminal()

    property var host: null                       // 由 Main.qml 在載入時指定
    readonly property int count: host ? host.count : 0
    readonly property var titles: host ? host.titles : []

    // 標題列
    Rectangle {
        x: 16; y: 0; width: parent.width - 32; height: 64; radius: M3.rSm
        color: M3.c.surfaceContainerLow
        border.width: 1; border.color: M3.alpha(M3.c.outlineVariant, 0.5)
        Row {
            x: 18; anchors.verticalCenter: parent.verticalCenter; spacing: 12
            Rectangle {
                width: 36; height: 36; radius: M3.rSm; anchors.verticalCenter: parent.verticalCenter
                color: root.count > 0 ? M3.c.primaryContainer : M3.c.surfaceContainerHighest
                Icon { anchors.centerIn: parent; name: "language"; size: 20; fill: root.count > 0 ? 1 : 0
                       color: root.count > 0 ? M3.c.onPrimaryContainer : M3.c.onSurfaceVariant }
            }
            Column {
                anchors.verticalCenter: parent.verticalCenter; spacing: 2
                Text {
                    text: root.count > 0 ? root.count + " 個瀏覽器視窗" : "沒有瀏覽器視窗"
                    color: M3.c.onSurface; font.pixelSize: M3.tBody; font.weight: Font.DemiBold
                }
                Text {
                    width: Math.max(120, root.width - 520)
                    elide: Text.ElideRight
                    text: root.count > 0 ? root.titles.map(function (t) { return t.split(" - ")[0] || "（載入中）" }).join(" · ")
                                         : "由本程式啟動的 Edge / Chrome 視窗會自動出現在這裡"
                    color: M3.c.onSurfaceVariant; font.pixelSize: M3.tMicro
                }
            }
        }
        Row {
            anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter
            spacing: 8
            Btn { text: "彈出全部"; icon: "open_in_new"; kind: "tonal"; small: true; enabled: root.count > 0
                  onClicked: { root.host.releaseAll(); root.notify("已還給 Windows") } }
            Btn { text: "全部關閉"; icon: "close"; kind: "tonal"; small: true; danger: true; enabled: root.count > 0
                  onClicked: root.host.closeAll() }
        }
    }

    // 沒有視窗時的說明（有視窗時，這塊被真正的瀏覽器視窗蓋住）
    Rectangle {
        x: 16; y: 76; width: parent.width - 32; height: parent.height - 76 - 12
        radius: M3.rSm
        color: M3.c.surfaceContainerLow
        border.width: 1; border.color: M3.alpha(M3.c.outlineVariant, 0.5)
        EmptyState {
            anchors.centerIn: parent
            width: Math.min(parent.width - 48, 460)
            visible: root.count === 0
            icon: "language"
            title: "還沒有開啟瀏覽器"
            desc: "在終端機執行 cool -g > /show（或 cool -l > /show），課程連結的瀏覽器視窗會出現在這一頁，由本程式排版，不再是獨立的 Windows 視窗。"
            actionText: "開啟終端機"
            onAction: root.openTerminal()
        }
    }
}
