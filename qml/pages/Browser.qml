import QtQuick
import Cool 1.0
import "../components"

// 瀏覽器：有頭（/show）開出的瀏覽器視窗由本程式接管，顯示在標題列下方。
// 真正的視窗由 Main.qml 裡的 WindowHost 管理（一直存在）；這一頁只負責標題列與空狀態。
Item {
    id: root
    objectName: "browserPage"
    signal navigate(int page)
    signal notify(string text)
    signal openTerminal()
    property var host: null                       // 由 Main.qml 在載入時指定
    readonly property int count: host ? host.count : 0
    readonly property var titles: host ? host.titles : []

    PageHead {
        id: head
        x: M3.edge; y: M3.top; width: parent.width - 2 * M3.edge
        title: "瀏覽器"
        note: root.count > 0 ? root.count + " 個視窗：" + root.titles.map(function (t) { return t.split(" - ")[0] || "載入中" }).join("、") : ""
        actions: [
            Btn { text: "彈出全部"; icon: "open_in_new"; kind: "tonal"; enabled: root.count > 0; onClicked: { root.host.releaseAll(); root.notify("已變回獨立的視窗") } },
            Btn { text: "全部關閉"; icon: "close"; kind: "tonal"; danger: true; enabled: root.count > 0; onClicked: root.host.closeAll() }
        ]
    }
    Sheet {
        visible: root.count === 0
        x: M3.edge; y: head.y + head.height + M3.gap; width: parent.width - 2 * M3.edge; height: root.height - y - M3.bottom - 4
        EmptyState {
            anchors.centerIn: parent; width: Math.min(parent.width - 48, 520)
            title: "還沒有開啟瀏覽器"
            desc: "在課程頁按「有頭」開啟，或在終端機執行 cool -g > /show，瀏覽器視窗就會排在這一頁裡，不會散在桌面上。"
            actionText: "開啟終端機"
            onAction: root.openTerminal()
        }
    }
}
