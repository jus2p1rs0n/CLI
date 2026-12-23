import QtQuick
import Cool 1.0
import "../components"

// 底部狀態：目前帳號、數量、主題與時間
Glass {
    id: pill
    required property var win
    readonly property var acc: Backend.accounts.length > 0 ? Backend.accounts[Backend.selected] || null : null
    width: row.width + 32; height: 32
    blur: 8
    tint: M3.alpha(M3.glassTint, 0.8)       // 字小，底要比別的玻璃實一點
    component Bit: Text { anchors.verticalCenter: parent.verticalCenter; color: M3.dim; font.pixelSize: M3.tMicro }
    Row {
        id: row
        x: 16; height: parent.height; spacing: 20
        Row {
            height: parent.height; spacing: 8
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 8; height: 8; radius: 4
                color: !pill.acc ? M3.c.outline : pill.acc.cookie === "valid" ? M3.c.success : pill.acc.cookie === "expired" ? M3.c.error : M3.c.warning
            }
            Bit { text: pill.acc ? pill.acc.name : "尚未連結帳號"; color: M3.ink; font.weight: Font.Bold }
            Bit { visible: pill.acc !== null; text: pill.acc ? M3.mail(pill.acc.email) : "" }
        }
        Bit { text: Backend.accounts.length + " 個帳號　" + Backend.courses.length + " 個課程網址" }
        Bit { text: pill.win.termOpen ? "終端機開著，Ctrl ` 收起" : "與命令列版同步"; visible: pill.win.width >= 1180 }
        Bit { text: pill.win.themeName; visible: pill.win.width >= 1180 }
        Bit { text: pill.win.clock; color: M3.ink; font.weight: Font.Bold }
    }
}
