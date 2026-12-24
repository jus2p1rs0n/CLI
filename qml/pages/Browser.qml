import QtQuick
import Cool 1.0
import "../components"

// 瀏覽器：有頭（/show）開出的瀏覽器視窗由本程式接管，顯示在標題列下方。
// 接管視窗的是 Main.qml 裡的 WindowHost（一直存在），怎麼排、怎麼動在 BrowserStage.qml。
Item {
    id: root
    objectName: "browserPage"
    signal navigate(int page)
    signal notify(string text)
    signal openTerminal()
    property var host: null                       // 由 Main.qml 在載入時指定
    readonly property int count: host ? host.count : 0
    readonly property bool steady: !parent || parent.enter === undefined || parent.enter > 0.999      // 換頁動畫跑完了
    readonly property string mode: Backend.settings.browserLayout === "grid" ? "grid" : "stage"

    PageHead {
        id: head
        x: M3.edge; y: M3.top; width: parent.width - 2 * M3.edge
        title: "瀏覽器"
        note: root.count === 0 ? "" : root.count === 1 ? "1 個視窗" : root.mode === "stage" ? root.count + " 個視窗，點右邊的小卡換上來，拖標題可以換位置" : root.count + " 個視窗，拖標題可以換位置"
        actions: [
            Seg { visible: root.count > 1; model: ["舞台", "並排"]; currentIndex: root.mode === "grid" ? 1 : 0; onPicked: (i) => Backend.updateSetting("browserLayout", i === 1 ? "grid" : "stage") },
            Btn { text: "彈出全部"; icon: "open_in_new"; kind: "tonal"; enabled: root.count > 0; onClicked: { root.host.releaseAll(); root.notify("已變回獨立的視窗") } },
            Btn { text: "全部關閉"; icon: "close"; kind: "tonal"; danger: true; enabled: root.count > 0; onClicked: root.host.closeAll() }
        ]
    }
    BrowserStage {
        x: M3.edge; y: head.y + head.height + M3.gap
        width: root.host ? root.host.width : 0; height: root.host ? root.host.height : 0
        host: root.host
        shown: root.host !== null && root.host.active && root.steady
        mode: root.mode
        onModeWanted: (m) => Backend.updateSetting("browserLayout", m)
        onNote: (t) => root.notify(t)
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
