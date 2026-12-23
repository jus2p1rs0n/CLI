import QtQuick
import "."

// 會捲動的頁面：內容從上方浮島底下捲過去
Flickable {
    id: pg
    property alias title: head.title
    property alias note: head.note
    property alias actions: head.actions
    default property alias body: bodyCol.data
    property real headRoom: M3.top              // 上方被浮島擋住的高度
    readonly property bool slim: width < 900    // 終端機開在右邊時頁面會變窄，左右兩欄改成上下排
    contentHeight: col.height
    topMargin: headRoom; bottomMargin: M3.bottom
    boundsBehavior: Flickable.StopAtBounds
    acceptedButtons: Qt.NoButton            // 滑鼠拖曳留給選字；滾輪與觸控照常捲動
    ScrollThumb { parent: pg; target: pg; topGap: pg.headRoom; bottomGap: M3.bottom }
    Column {
        id: col
        x: M3.edge; width: pg.width - 2 * M3.edge; spacing: M3.gap
        PageHead { id: head; visible: title !== "" }
        Column { id: bodyCol; width: parent.width; spacing: M3.gapLg }
    }
}
