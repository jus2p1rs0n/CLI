import QtQuick
import Cool 1.0
import "../../components"

// 外觀：介面版本、主題、配色、文字與動態
Column {
    id: page
    signal notify(string text)
    width: parent ? parent.width : 0
    spacing: M3.gapLg

    readonly property string themeName: {
        var hit = Backend.themes.filter(function (t) { return t.id === Backend.settings.themeId })[0]
        return hit ? hit.name : "自訂配色"
    }
    property var target: null                 // 準備換過去的介面版本

    Block {
        title: "介面版本"
        desc: "不喜歡新樣子，隨時可以換回來。帳號、課程、報表和所有設定都共用，換版本不會動到資料。"
        Item { width: 1; height: 8 }
        Row {
            id: vers
            width: parent.width; spacing: 14
            Repeater {
                model: Shell.versions
                delegate: Item {
                    id: ver
                    required property var modelData
                    readonly property bool on: Shell.ui === modelData.id
                    width: Math.min(300, (vers.width - 28) / 3); height: pic.height + 52
                    scale: verHit.pressed ? 0.98 : 1
                    Behavior on scale { NumberAnimation { duration: M3.dShort } }
                    Rectangle { anchors.fill: parent; anchors.margins: -7; radius: 30; color: ver.on ? M3.wash : verHit.containsMouse ? M3.well : "transparent" }
                    Image { id: pic; width: parent.width; height: Math.round(width * 9 / 16); source: "../../previews/" + ver.modelData.id + ".png"; mipmap: true; asynchronous: true }
                    Column {
                        x: 6; y: pic.height + 8; width: parent.width - 12; spacing: 2
                        Row {
                            spacing: 8
                            Text { text: ver.modelData.label; color: ver.on ? M3.accent : M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                            Text { visible: ver.on; anchors.baseline: parent.children[0].baseline; text: "使用中"; color: M3.accent; font.pixelSize: M3.tMicro }
                        }
                        Text { width: parent.width; elide: Text.ElideRight; text: ver.modelData.desc; color: M3.dim; font.pixelSize: M3.tMicro }
                    }
                    MouseArea { id: verHit; anchors.fill: parent; hoverEnabled: true; cursorShape: ver.on ? Qt.ArrowCursor : Qt.PointingHandCursor; onClicked: if (!ver.on) { page.target = ver.modelData; swapDlg.open() } }
                }
            }
        }
    }

    Block {
        title: "主題"
        desc: "目前是「" + page.themeName + "」。換主題時，介面和終端機會一起變色。"
        actions: Btn { text: Backend.dark ? "改用亮色" : "改用暗色"; icon: Backend.dark ? "light_mode" : "dark_mode"; kind: "tonal"; onClicked: Backend.setScheme(Backend.seed, Backend.variant, !Backend.dark, Backend.contrast) }
        Repeater {
            model: ["暖色", "冷色", "自然", "鮮明"]
            delegate: Column {
                id: family
                required property var modelData
                width: parent.width; spacing: 10; topPadding: 12
                Text { text: family.modelData; color: M3.dim; font.pixelSize: M3.tLabel; font.weight: Font.Bold }
                Grid {
                    id: tiles
                    width: parent.width; spacing: 12
                    columns: Math.max(4, Math.floor((width + 12) / 142))
                    readonly property real cell: (width - (columns - 1) * 12) / columns
                    Repeater {
                        model: Backend.themes.filter(function (t) { return t.group === family.modelData })
                        delegate: ThemeTile {}
                    }
                }
            }
        }
    }

    // 主題小樣：那個主題的底色、一片乳白面，和一顆正在漂的水滴
    component ThemeTile: Item {
        id: tile
        required property var modelData
        readonly property bool on: Backend.settings.themeId === modelData.id
        width: parent.cell; height: 96
        scale: tileHit.pressed ? 0.97 : tileHit.containsMouse ? 1.03 : 1
        Behavior on scale { NumberAnimation { duration: M3.dShort; easing.type: Easing.OutCubic } }
        Rectangle { anchors.fill: parent; anchors.margins: -4; radius: 28; color: "transparent"; border.width: 2.5; border.color: M3.accent; visible: tile.on }
        Rectangle { anchors.fill: parent; radius: 24; color: tile.modelData.bg; border.width: 1; border.color: M3.alpha(M3.ink, 0.08) }
        Rectangle { x: 9; y: 9; width: parent.width - 18; height: 46; radius: 17; color: tile.modelData.surface }
        Rectangle {
            x: 17; y: 17; width: 30; height: 30; radius: 15
            gradient: Gradient { GradientStop { position: 0; color: Qt.lighter(tile.modelData.seed, 1.25) } GradientStop { position: 1; color: tile.modelData.seed } }
        }
        Rectangle { x: 56; y: 23; width: (parent.width - 74) * 0.8; height: 6; radius: 3; color: tile.modelData.text; opacity: 0.75 }
        Rectangle { x: 56; y: 36; width: (parent.width - 74) * 0.5; height: 6; radius: 3; color: tile.modelData.text; opacity: 0.35 }
        Text { x: 15; y: 66; width: parent.width - 44; elide: Text.ElideRight; text: tile.modelData.name; color: tile.modelData.text; font.pixelSize: M3.tLabel; font.weight: Font.Bold }
        Icon { anchors.right: parent.right; anchors.rightMargin: 13; y: 65; size: 16; name: tile.on ? "check_circle" : tile.modelData.dark ? "dark_mode" : "light_mode"; fill: tile.on ? 1 : 0; color: tile.modelData.text; opacity: tile.on ? 1 : 0.5 }
        MouseArea {
            id: tileHit
            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
            onClicked: { Backend.applyTheme(tile.modelData.id, tile.modelData.seed, tile.modelData.dark); page.notify("已套用「" + tile.modelData.name + "」") }
        }
    }

    Block {
        title: "自己調配色"
        desc: "選一個主色，其餘顏色會自動算出來。"
        Pref {
            title: "主色"; icon: "palette"
            Swatches {
                colors: Backend.seeds; current: Backend.seed
                onPicked: (c) => { Backend.setScheme(c, Backend.variant, Backend.dark, Backend.contrast); Backend.updateSetting("seed", c) }
            }
        }
        Pref { title: "配色方式"; desc: "同一個主色，鮮豔程度和搭配不同"; icon: "colors" }
        Choice {
            width: parent.width; bottomPadding: 8
            model: Backend.variants.map(function (v) { return { t: page.variantName(v.key, v.name), v: v.key } })
            current: Backend.variant
            onPicked: (k) => { Backend.setScheme(Backend.seed, k, Backend.dark, Backend.contrast); Backend.updateSetting("variant", k) }
        }
        Pref {
            title: "對比"; desc: "調高之後，字和底色的差距更大"; icon: "contrast"
            Slider { width: 260; from: 0; to: 100; step: 10; suffix: "%"; value: Backend.contrast * 100; onMoved: (v) => Backend.setScheme(Backend.seed, Backend.variant, Backend.dark, v / 100) }
        }
    }
    function variantName(key, fallback) {
        return ({ tonalSpot: "柔和", vibrant: "鮮豔", expressive: "活潑", neutral: "素雅", monochrome: "單色", fidelity: "忠於主色", content: "貼近內容", rainbow: "彩虹", fruitSalad: "水果沙拉" })[key] || fallback
    }

    Block {
        title: "文字與動態"
        Pref {
            title: "文字大小"; desc: "頁面、選單和對話框都會跟著變"; icon: "text_fields"
            Slider { width: 260; from: 10; to: 24; step: 1; suffix: " px"; value: Backend.settings.fontSize || 14; onMoved: (v) => Backend.updateSetting("fontSize", Math.round(v)) }
        }
        Pref {
            title: "介面字體"; desc: "終端機維持等寬字體，不受影響"; icon: "font_download"
            Choice {
                model: [{ t: "圓體", v: "system" }, { t: "Segoe UI", v: "segoe", font: "Segoe UI" }, { t: "Arial", v: "arial", font: "Arial" }, { t: "Consolas", v: "consolas", font: "Consolas" }]
                current: Backend.settings.fontFamily || "system"
                onPicked: (v) => Backend.updateSetting("fontFamily", v)
            }
        }
        Pref {
            title: "圓角大小"; desc: "面板與卡片的轉角"; icon: "rounded_corner"
            Seg { small: true; model: ["小", "標準", "更圓"]; currentIndex: Backend.settings.radiusStyle === "sharp" ? 0 : Backend.settings.radiusStyle === "soft" ? 2 : 1; onPicked: (i) => Backend.updateSetting("radiusStyle", ["sharp", "standard", "soft"][i]) }
        }
        Pref {
            title: "反轉文字顏色"; desc: "文字改用互補色，對比至少 7:1；背景和終端機不變"; icon: "invert_colors"
            Toggle { checked: Backend.settings.invertText === true; onToggled: (v) => Backend.updateSetting("invertText", v) }
        }
        Pref {
            title: "減少動態效果"; desc: "關掉水波、彈跳和轉場"; icon: "animation"
            Toggle { checked: Backend.settings.reduceMotion === true; onToggled: (v) => Backend.updateSetting("reduceMotion", v) }
        }
    }

    Dialog {
        id: swapDlg
        title: page.target ? "換成「" + page.target.label + "」？" : ""; icon: "restart_alt"; preferredWidth: 480
        subtitle: "程式會關掉再重新打開，大約幾秒鐘。" + (Backend.terminalCount > 0 ? "開著的 " + Backend.terminalCount + " 個終端機會結束。" : "") + "想換回來，到「設定、外觀、介面版本」再選一次就好。"
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: swapDlg.close() }
            FillSpacer {}
            Btn { text: "更換並重新打開"; icon: "restart_alt"; onClicked: { swapDlg.close(); Shell.switchUi(page.target.id) } }
        }
    }
}
