import QtQuick
import Cool 1.0
import "../../components"

// 報表：門檻與顏色、更新與匯出、顯示方式
Column {
    id: page
    signal notify(string text)
    width: parent ? parent.width : 0
    spacing: M3.gapLg
    readonly property var current: Backend.reports.length ? Backend.reports.reduce(function (a, b) { return b.month > a.month ? b : a }) : null
    readonly property int goal: Backend.settings.reportThreshold || 720

    Block {
        title: "學習門檻"
        desc: "沒到門檻的月份，會在報表和命令列版裡標出來。"
        Pref {
            title: "每個月要學多久"; icon: "flag"
            Slider { width: 300; from: 4; to: 20; step: 0.5; decimals: 1; suffix: " 小時"; value: page.goal / 60; onMoved: (v) => Backend.updateSetting("reportThreshold", Math.round(v * 60)) }
        }
        Rectangle {
            width: parent.width; height: 86; radius: M3.rLg; color: M3.well
            Text { x: 22; y: 16; text: page.current ? page.current.month.replace("-", " 年 ").replace(" 0", " ") + " 月，" + M3.hm(page.current.platform) : "還沒有報表資料"; color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
            Text { visible: page.current !== null; anchors.right: parent.right; anchors.rightMargin: 22; y: 16; readonly property bool ok: page.current && page.current.platform >= page.goal; text: ok ? "已達標" : "還差 " + M3.hm(page.current ? page.goal - page.current.platform : 0); color: ok ? M3.c.success : M3.c.error; font.pixelSize: M3.tLabel; font.weight: Font.Bold }
            Tube { x: 22; y: 50; width: parent.width - 44; height: 16; value: page.current ? page.current.platform / (page.goal * 1.6) : 0; mark: 1 / 1.6; markColor: Backend.settings.reportWarning || M3.c.error }
        }
        Item { width: 1; height: 4 }
        Pref {
            title: "門檻線的顏色"; icon: "palette"
            Swatches { colors: ["#ff583d", "#ff9f1c", "#e5b800", "#c04cfd", "#4a78e8", "#00b894"]; current: Backend.settings.reportWarning || String(M3.c.error); onPicked: (c) => Backend.updateSetting("reportWarning", c) }
        }
        Pref {
            title: "點月份時閃的顏色"; desc: "在圖表點一個月，明細那一列會閃三下"; icon: "notifications"
            Swatches { colors: ["#ffb300", "#ff583d", "#c04cfd", "#4a78e8", "#00b894", "#ff4fa0"]; current: Backend.settings.reportFlash || "#ffb300"; onPicked: (c) => Backend.updateSetting("reportFlash", c) }
        }
    }

    Block {
        title: "更新與匯出"
        Pref {
            title: "自動更新報表"; desc: "在背景幫目前帳號重新取得時數"; icon: "autorenew"
            Toggle { checked: Backend.settings.reportAutoRefresh === true; onToggled: (v) => Backend.updateSetting("reportAutoRefresh", v) }
        }
        Pref {
            title: "多久更新一次"; icon: "timer"; enabled: Backend.settings.reportAutoRefresh === true; opacity: enabled ? 1 : 0.5
            Slider { width: 260; from: 5; to: 120; step: 5; suffix: " 分鐘"; value: Backend.settings.reportInterval || 60; onMoved: (v) => Backend.updateSetting("reportInterval", Math.round(v)) }
        }
        Pref {
            title: "匯出格式"; desc: "報表頁按「匯出」時先選好的格式"; icon: "download"
            Seg { small: true; model: ["文字檔", "JSON", "CSV"]; currentIndex: Backend.settings.exportFormat === "json" ? 1 : Backend.settings.exportFormat === "csv" ? 2 : 0; onPicked: (i) => Backend.updateSetting("exportFormat", ["cli", "json", "csv"][i]) }
        }
        Pref {
            title: "匯出時包含影片時間"; desc: "關掉之後，匯出的檔案不會有影片那一欄"; icon: "movie"
            Toggle { checked: Backend.settings.reportIncludeVideo !== false; onToggled: (v) => Backend.updateSetting("reportIncludeVideo", v) }
        }
        Pref {
            title: "更新所有帳號"; desc: "在終端機執行 cool -t，一個一個取得最新時數"; icon: "refresh"
            Btn { text: "開始更新"; kind: "outlined"; small: true; onClicked: Backend.openReportCli() }
        }
    }

    Block {
        title: "顯示方式"
        Pref {
            title: "明細裡顯示學習時間"; desc: "學習是總時數扣掉影片"; icon: "calculate"
            Toggle { checked: Backend.settings.showPractice !== false; onToggled: (v) => Backend.updateSetting("showPractice", v) }
        }
        Pref {
            title: "圖表畫出門檻線"; icon: "show_chart"
            Toggle { checked: Backend.settings.showThreshold !== false; onToggled: (v) => Backend.updateSetting("showThreshold", v) }
        }
        Pref {
            title: "月份順序"; desc: "用在明細和命令列預覽，圖表固定由舊到新"; icon: "sort"
            Seg { small: true; model: ["新的在前", "舊的在前"]; currentIndex: Backend.settings.reportSort === "oldest" ? 1 : 0; onPicked: (i) => Backend.updateSetting("reportSort", ["newest", "oldest"][i]) }
        }
        Pref { title: "預設帳號"; desc: Backend.accounts.length ? "打開程式時先選這個帳號" : "連結帳號之後就能選"; icon: "person" }
        Choice {
            width: parent.width; bottomPadding: 8
            model: Backend.accounts.map(function (a) { return { t: a.name, v: a.email } })
            current: Backend.settings.defaultAccount || ""
            onPicked: (v) => Backend.updateSetting("defaultAccount", v)
        }
    }
}
