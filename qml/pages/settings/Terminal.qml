import QtQuick
import Cool 1.0
import "../../components"

// 終端機：預覽、字型與位置、配色、畫面操作
Column {
    id: page
    signal notify(string text)
    width: parent ? parent.width : 0
    spacing: M3.gapLg

    Block {
        title: "預覽"
        desc: "這裡的顏色會寫進 colors.json，命令列版也會一起變。"
        actions: Btn { text: "開啟終端機"; icon: "terminal"; kind: "tonal"; onClicked: Backend.launchTerminal(Backend.defaultTerminal) }
        Item { width: 1; height: 8 }
        Rectangle {
            id: shot
            width: parent.width; height: demo.height + 40; radius: M3.inner(M3.rXl, 6)
            color: Backend.settings.terminalBg || "#1e1e1e"
            readonly property color fg: Backend.settings.terminalText || "#d4d4d4"
            readonly property color cur: Backend.settings.terminalCursor || "#aeafad"
            readonly property int px: Backend.settings.terminalFontSize || 13
            component Line: Text { color: shot.fg; font.family: M3.mono; font.pixelSize: shot.px }
            Column {
                id: demo
                x: 24; y: 20; spacing: 5
                Row { spacing: 8; Line { text: "cool>"; color: shot.cur; font.weight: Font.Bold } Line { text: "cool -t" } }
                Line { text: "正在取得學習時數" }
                Line { text: "本月 " + (Backend.reports.length ? M3.hm(Backend.reports.reduce(function (a, b) { return b.month > a.month ? b : a }).platform) : "0 小時 0 分") }
                Row { spacing: 8; Line { text: "cool>"; color: shot.cur; font.weight: Font.Bold } Rectangle { width: Math.round(shot.px * 0.6); height: shot.px + 4; radius: 2; color: shot.cur } }
            }
        }
    }

    Block {
        title: "字型與位置"
        Pref {
            title: "字的大小"; icon: "format_size"
            Slider { width: 260; from: 11; to: 18; step: 1; suffix: " px"; value: Backend.settings.terminalFontSize || 13; onMoved: (v) => Backend.updateSetting("terminalFontSize", Math.round(v)) }
        }
        Pref {
            title: "字型"; desc: "電腦沒裝的話會改用系統預設"; icon: "font_download"
            Choice {
                model: ["Cascadia Mono", "Consolas", "JetBrains Mono", "Courier New"].map(function (f) { return { t: f, v: f, font: f } })
                current: Backend.settings.terminalFont || "Cascadia Mono"
                onPicked: (f) => Backend.updateSetting("terminalFont", f)
            }
        }
        Pref {
            title: "開在哪裡"; desc: "拖曳終端機的邊緣可以調整大小"; icon: "view_sidebar"
            Choice {
                model: [{ t: "下方", v: "bottom", icon: "bottom_panel_open" }, { t: "右側", v: "right", icon: "right_panel_open" }]
                current: Backend.settings.terminalDock || "bottom"
                onPicked: (v) => Backend.updateSetting("terminalDock", v)
            }
        }
        Pref { title: "預設用哪一種"; desc: "這台電腦找得到的都列在這裡，打開後會自動執行 cool.py。分頁旁的「＋」可以臨時選別種"; icon: "code" }
        Choice {
            width: parent.width; bottomPadding: 8
            model: Backend.terminalProfiles.map(function (p) { return { t: p.label, v: p.id } })
            current: Backend.terminalProfiles.some(function (p) { return p.id === Backend.defaultTerminal }) ? Backend.defaultTerminal : Backend.terminalProfiles.length ? Backend.terminalProfiles[0].id : ""
            onPicked: (v) => Backend.updateSetting("defaultTerminal", v)
        }
    }

    Block {
        title: "配色"
        desc: "換主題時會改成那個主題的終端機配色。"
        Pref {
            title: "游標"; icon: "border_color"
            Swatches { colors: ["#9a6b3f", "#ff795b", "#ffc928", "#69db7c", "#4dd0e1", "#74a8ff", "#ff6ad5", "#f4f7fb"]; current: Backend.settings.terminalCursor || ""; onPicked: (c) => Backend.updateSetting("terminalCursor", c) }
        }
        Pref {
            title: "文字"; icon: "text_fields"
            Swatches { colors: ["#2f2a22", "#ffe5dc", "#f4f7fb", "#c7f2e3", "#e6d6ff", "#d7dde5", "#ffe066"]; current: Backend.settings.terminalText || ""; onPicked: (c) => Backend.updateSetting("terminalText", c) }
        }
        Pref {
            title: "背景"; icon: "format_color_fill"
            Swatches { colors: ["#faf6ec", "#2b100e", "#12161c", "#101a16", "#161022", "#1d2024", "#0d1117"]; current: Backend.settings.terminalBg || ""; onPicked: (c) => Backend.updateSetting("terminalBg", c) }
        }
    }

    Block {
        title: "畫面操作"
        desc: "可以用滾輪往回看最多 3000 行。"
        Pref {
            title: "清除畫面"; desc: "只清畫面，正在跑的程式不會停"; icon: "delete_sweep"
            Btn { text: "清除"; kind: "outlined"; small: true; danger: true; onClicked: Backend.clearTerminal() }
        }
        Pref {
            title: "選取與複製"; desc: "拖曳選取文字，按 Ctrl+C 或 Ctrl+Shift+C 複製；雙擊選一個詞"; icon: "content_copy"
            Btn { text: "複製畫面"; kind: "outlined"; small: true; onClicked: Backend.copyTerminalSelection(Backend.activeTerminalId) }
        }
        Pref {
            title: "貼上"; desc: "Ctrl+Shift+V 或 Shift+Insert。沒有選取文字時，Ctrl+C 會中斷正在跑的程式"; icon: "content_paste"
            Btn { text: "貼上"; kind: "outlined"; small: true; onClicked: Backend.pasteTerminal(Backend.activeTerminalId) }
        }
    }
}
