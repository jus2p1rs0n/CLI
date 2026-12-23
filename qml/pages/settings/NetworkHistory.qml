import QtQuick
import Cool 1.0
import "../../components"

// 網路紀錄：留多久、記什麼、用了多少空間
Column {
    id: page
    signal notify(string text)
    width: parent ? parent.width : 0
    spacing: M3.gapLg

    readonly property string mode: Backend.settings.networkMode || "keep"
    readonly property int minutes: Math.max(1, Backend.settings.retention || 1440)
    readonly property int unit: minutes % 1440 === 0 ? 1440 : minutes % 60 === 0 ? 60 : 1
    readonly property int amount: Math.max(1, Math.round(minutes / unit))
    readonly property real megabytes: Backend.sessions.reduce(function (n, s) { return n + (s.bytes || 0) }, 0) / 1048576
    readonly property int events: Backend.sessions.reduce(function (n, s) { return n + (s.events_n || 0) }, 0)

    Block {
        title: "要不要記錄"
        desc: "登入、開課程和更新報表時發出的請求，都會存在這台電腦，不會傳到別的地方。"
        Pref {
            title: "紀錄方式"; icon: "policy"
            desc: page.mode === "expire" ? "工作結束後，過了下面設定的時間就整筆刪掉" : page.mode === "disabled" ? "課程照樣會開，進度可以在「網路、正在運行」看，但不會留下紀錄" : "全部留著，直到你自己刪"
            Seg { small: true; model: ["一直留著", "自動刪除", "不要記錄"]; currentIndex: page.mode === "expire" ? 1 : page.mode === "disabled" ? 2 : 0; onPicked: (i) => Backend.updateSetting("networkMode", ["keep", "expire", "disabled"][i]) }
        }
        Unfold {
            shown: page.mode === "expire"
            Pref {
                title: "留多久"; icon: "event_repeat"
                Slider { width: 220; from: 1; to: 90; step: 1; suffix: page.unit === 1440 ? " 天" : page.unit === 60 ? " 小時" : " 分鐘"; value: page.amount; onMoved: (v) => Backend.updateSetting("retention", Math.round(v) * page.unit) }
                Seg { anchors.verticalCenter: parent.verticalCenter; small: true; model: ["分鐘", "小時", "天"]; currentIndex: page.unit === 1440 ? 2 : page.unit === 60 ? 1 : 0; onPicked: (i) => Backend.updateSetting("retention", page.amount * [1, 60, 1440][i]) }
            }
        }
    }

    Block {
        title: "記錄哪些內容"
        Pref {
            title: "保留原始數據"; desc: "把請求和回應原封不動存下來。裡面可能有密碼、Cookie 和權杖，請自己保管好；打開之前的紀錄不會補上"; icon: "data_object"
            Toggle { checked: Backend.settings.captureRaw === true; onToggled: (v) => Backend.updateSetting("captureRaw", v) }
        }
        Pref {
            title: "只記失敗的請求"; desc: "比較不佔空間，適合長時間開著"; icon: "report"
            Toggle { checked: Backend.settings.onlyFailures === true; onToggled: (v) => Backend.updateSetting("onlyFailures", v) }
        }
    }

    Block {
        title: "用掉的空間"
        desc: Backend.sessions.length + " 筆紀錄，" + page.events + " 個事件"
        actions: [
            Btn { text: "匯出全部"; icon: "download"; kind: "outlined"; enabled: Backend.sessions.length > 0; onClicked: Backend.exportSessions() },
            Btn { text: "清除全部"; icon: "delete_sweep"; kind: "tonal"; danger: true; enabled: Backend.sessions.length > 0; onClicked: clearDlg.open() }
        ]
        Item { width: 1; height: 10 }
        Tube { width: parent.width; height: 18; value: page.megabytes / 50 }
        Item {
            width: parent.width; height: 26
            Text { anchors.verticalCenter: parent.verticalCenter; text: Backend.networkSize; color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
            Text { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: page.megabytes > 50 ? "超過 50 MB 了，可以清一次" : "滿了代表用到 50 MB，沒有硬性上限"; color: page.megabytes > 50 ? M3.c.error : M3.dim; font.pixelSize: M3.tLabel }
        }
        Text { width: parent.width; elide: Text.ElideMiddle; text: "匯出的檔案放在 " + Backend.exportDir; color: M3.dim; font.pixelSize: M3.tLabel }
    }

    Dialog {
        id: clearDlg
        title: "清除全部紀錄？"; icon: "delete_sweep"; preferredWidth: 460
        subtitle: "共 " + Backend.sessions.length + " 筆，清掉之後沒辦法復原。"
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: clearDlg.close() }
            FillSpacer {}
            Btn { text: "清除全部"; icon: "delete_sweep"; danger: true; onClicked: { Backend.clearSessions(); clearDlg.close() } }
        }
    }
}
