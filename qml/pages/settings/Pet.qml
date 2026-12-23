import QtQuick
import Cool 1.0
import "../../components"

// 寵物：會動的預覽、名字、品種、毛色與行為。改了馬上套用到桌面上那一隻
Column {
    id: page
    signal notify(string text)
    width: parent ? parent.width : 0
    spacing: M3.gapLg

    readonly property var look: star.look
    readonly property int px: Backend.settings.petSize === "small" ? 3 : Backend.settings.petSize === "large" ? 6 : 4      // 跟桌面上一樣大
    readonly property string petName: look.name
    onPetNameChanged: nameBox.text = petName          // 換品種、或在別處改名，欄位跟著變
    readonly property bool shown: Backend.settings.petEnabled !== false
    readonly property string how: Backend.settings.petDashShow || "project"
    function demo() { if (shown) showPanel.restart() }
    function rename() {
        Backend.updateSetting("petName", nameBox.text.trim())
        nameBox.text = look.name
        notify("名字已存成「" + look.name + "」")
    }

    // 選品種和毛色用的格子
    component Tiles: Flow {
        id: tiles
        property var model: []
        property string current: ""
        property bool furs: false
        property int beat: 0
        signal picked(string id)
        readonly property int cols: width >= 760 ? 8 : 4
        width: parent.width; spacing: 8; topPadding: 6; bottomPadding: 6
        Repeater {
            model: tiles.model
            delegate: Item {
                id: tile
                required property var modelData
                readonly property bool on: tiles.current === modelData.id
                width: Math.floor((tiles.width - (tiles.cols - 1) * tiles.spacing) / tiles.cols); height: 108
                activeFocusOnTab: true
                Keys.onSpacePressed: tiles.picked(modelData.id)
                transform: Jelly { target: tile; pressed: hit.pressed }
                Milk { visible: tile.on; anchors.fill: parent; radius: M3.rLg; fill: M3.dropA; fill2: M3.dropB; lift: 8; rim: 0.75 }
                Rectangle { visible: !tile.on; anchors.fill: parent; radius: M3.rLg; color: M3.well }
                PetView {
                    anchors.horizontalCenter: parent.horizontalCenter; y: 12; width: 80; height: 64
                    species: tiles.furs ? "" : tile.modelData.id
                    fur: tiles.furs ? tile.modelData.id : ""
                    action: hit.containsMouse && !M3.calm ? "walk" : "idle"
                    frame: hit.containsMouse && !M3.calm ? tiles.beat : 0
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 9
                    text: tile.modelData.id === "auto" ? "原色" : tile.modelData.label
                    color: tile.on ? M3.accentInk : M3.ink; font.pixelSize: M3.tLabel; font.weight: Font.Bold
                }
                StateLayer { id: hit; anchors.fill: parent; radius: M3.rLg; onClicked: tiles.picked(tile.modelData.id) }
                FocusRing {}
            }
        }
    }

    // 一張小圖：寵物和牠拿出來的畫面，讓人不用點就知道會變怎樣
    component Paper: Rectangle {
        property bool tiles: false
        property int lines: 3
        radius: 7; color: M3.dark ? "#f3e9da" : "#fffdf8"; border.width: 1; border.color: M3.alpha(M3.accent, 0.35)
        Column {
            visible: !parent.tiles
            x: 6; y: 6; width: parent.width - 12; spacing: 4
            Rectangle { width: parent.width; height: Math.min(14, parent.parent.height * 0.32); radius: 4; color: M3.accent; opacity: 0.85 }
            Repeater { model: parent.parent.lines - 1; Rectangle { required property int index; width: parent.width * (index % 2 ? 0.6 : 0.85); height: 3; radius: 1.5; color: M3.alpha(M3.accent, 0.4) } }
        }
        Grid {
            visible: parent.tiles
            anchors.centerIn: parent; columns: 3; spacing: 4
            Repeater { model: 6; Rectangle { width: 13; height: 13; radius: 4; color: M3.alpha(M3.accent, index === 0 ? 0.85 : 0.35) } }
        }
    }
    component Scene: Item {
        id: sc
        property string kind: ""
        property int beat: 0
        property bool live: false
        readonly property real cx: width / 2
        readonly property bool big: kind === "body" || kind === "menu-body"
        readonly property bool atSide: ["project", "tv", "side"].indexOf(kind) >= 0      // 牠站在旁邊
        clip: true
        Canvas {                                   // 投影機的光
            visible: sc.kind === "project"; anchors.fill: parent
            readonly property color tint: M3.alpha(M3.accent, 0.28)
            onTintChanged: requestPaint()
            onPaint: { var g = getContext("2d"); g.reset(); g.fillStyle = tint; g.beginPath(); g.moveTo(sc.cx - 38, height - 24); g.lineTo(sc.cx - 14, 10); g.lineTo(sc.cx - 14, 60); g.closePath(); g.fill() }
        }
        // 變大的牠：身體就是畫面
        Rectangle { visible: sc.big; x: sc.cx - 32; y: 28; width: 64; height: sc.height - 34; radius: 10; color: M3.accent; border.width: 3; border.color: M3.mix(M3.accent, "#000000", 0.5) }
        Rectangle { visible: sc.kind === "tv"; x: sc.cx - 6; y: 13; width: 66; height: 54; radius: 11; color: M3.mix(M3.accent, "#000000", 0.55) }
        Repeater { model: sc.kind === "tv" ? 2 : 0; Rectangle { required property int index; x: sc.cx + 26 + (index ? 6 : -6); y: 3; width: 3; height: 14; radius: 1.5; rotation: index ? 32 : -32; color: M3.mix(M3.accent, "#000000", 0.55) } }
        Rectangle { visible: sc.kind === "sign"; x: sc.cx - 2; y: 46; width: 4; height: 26; color: M3.mix(M3.accent, "#000000", 0.4) }
        Repeater { model: sc.kind === "think" ? 2 : 0; Rectangle { required property int index; x: sc.cx + (index ? 20 : 27); y: index ? 62 : 54; width: index ? 5 : 8; height: width; radius: width / 2; color: M3.dark ? "#f3e9da" : "#fffdf8"; border.width: 1; border.color: M3.alpha(M3.accent, 0.5) } }
        Rectangle { visible: sc.kind === "side"; x: sc.cx - 62; y: 6; width: 124; height: sc.height - 12; radius: 8; color: "transparent"; border.width: 2; border.color: M3.alpha(M3.ink, 0.22) }
        Paper {
            visible: ["menu-bubbles", "menu-dock", "menu-list", "menu-classic"].indexOf(sc.kind) < 0
            tiles: sc.kind.indexOf("menu-") === 0
            lines: sc.kind === "side" ? 5 : sc.big ? 2 : 4
            x: sc.kind === "project" ? sc.cx - 14 : sc.kind === "tv" ? sc.cx - 1 : sc.kind === "side" ? sc.cx + 20 : sc.big ? sc.cx - 25 : sc.cx - 36
            y: sc.big ? 46 : sc.kind === "project" ? 10 : sc.kind === "tv" ? 18 : sc.kind === "side" ? 10 : 7
            width: sc.big ? 50 : sc.kind === "side" ? 38 : sc.kind === "project" ? 76 : sc.kind === "tv" ? 56 : 72
            height: sc.big ? sc.height - 58 : sc.kind === "side" ? sc.height - 20 : sc.kind === "project" ? 50 : sc.kind === "tv" ? 42 : 42
            radius: sc.kind === "think" ? 18 : 7
        }
        Repeater { model: sc.kind === "scroll" ? 2 : 0; Rectangle { required property int index; x: sc.cx - 42; y: index ? 46 : 3; width: 84; height: 7; radius: 3.5; color: M3.mix(M3.accent, "#000000", 0.35) } }
        // 右鍵選單
        Repeater {
            model: sc.kind === "menu-bubbles" ? 5 : 0
            Rectangle {
                required property int index
                readonly property real a: Math.PI * (index / 4)
                x: sc.cx - 50 * Math.cos(a) - 9; y: sc.height - 26 - 50 * Math.sin(a) - 9; width: 18; height: 18; radius: 9
                color: index === 2 ? M3.accent : M3.alpha(M3.accent, 0.4)
            }
        }
        Rectangle {
            visible: sc.kind === "menu-dock"
            x: sc.cx - 58; y: 22; width: 116; height: 24; radius: 12; color: M3.dark ? "#f3e9da" : "#fffdf8"; border.width: 1; border.color: M3.alpha(M3.accent, 0.35)
            Row { anchors.centerIn: parent; spacing: 5; Repeater { model: 6; Rectangle { width: index === 2 ? 18 : 12; height: width; radius: width * 0.36; color: M3.alpha(M3.accent, index === 2 ? 0.9 : 0.4); anchors.verticalCenter: parent.verticalCenter } } }
        }
        Rectangle {
            visible: sc.kind === "menu-list" || sc.kind === "menu-classic"
            x: sc.cx - 32; y: 4; width: 64; height: 50; radius: sc.kind === "menu-list" ? 10 : 2; color: M3.dark ? "#f3e9da" : "#fffdf8"; border.width: 1; border.color: M3.alpha(M3.accent, 0.35)
            Column {
                anchors.centerIn: parent; spacing: 5
                Repeater { model: 4; Row { required property int index; spacing: 5
                    Rectangle { visible: sc.kind === "menu-list"; width: 7; height: 7; radius: 3; color: M3.accent }
                    Rectangle { width: sc.kind === "menu-list" ? 34 : 46; height: 4; radius: 2; y: 1.5; color: M3.alpha(M3.accent, 0.45) } } }
            }
        }
        PetView {
            readonly property real k: sc.big ? 3 : 2
            width: 20 * k; height: 16 * k
            x: sc.big ? sc.cx - width / 2 : sc.atSide ? sc.cx - 62 + (sc.kind === "side" ? 8 : 0) : sc.cx - width / 2
            y: sc.big ? 0 : sc.height - height - (sc.kind === "side" ? 9 : 1)
            z: sc.big ? -1 : 1
            action: sc.live && !M3.calm ? "happy" : "idle"; frame: sc.live && !M3.calm ? sc.beat : 0
        }
    }
    // 看圖選：圖、名字、一句話說明
    component Looks: Flow {
        id: looks
        property var model: []
        property string current: ""
        property string prefix: ""
        property int most: 4
        property int beat: 0
        signal picked(string id)
        readonly property int cols: width >= 760 ? most : width >= 480 ? 3 : 2
        width: parent.width; spacing: 10; topPadding: 8; bottomPadding: 6
        Repeater {
            model: looks.model
            delegate: Item {
                id: look
                required property var modelData
                readonly property bool on: looks.current === modelData.v
                width: Math.floor((looks.width - (looks.cols - 1) * looks.spacing) / looks.cols); height: 104 + words.height + 22
                activeFocusOnTab: true
                Keys.onSpacePressed: looks.picked(modelData.v)
                transform: Jelly { target: look; pressed: hit.pressed }
                Rectangle { anchors.fill: parent; radius: M3.rLg; color: look.on ? M3.wash : M3.well; border.width: look.on ? 2 : 0; border.color: M3.accent }
                Scene { x: 6; y: 8; width: parent.width - 12; height: 92; kind: looks.prefix + look.modelData.v; beat: looks.beat; live: hit.containsMouse }
                Column {
                    id: words
                    x: 14; y: 108; width: parent.width - 28; spacing: 2
                    Text { width: parent.width; text: look.modelData.t; color: look.on ? M3.accent : M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold; elide: Text.ElideRight }
                    Text { width: parent.width; text: look.modelData.d; color: M3.dim; font.pixelSize: M3.tLabel; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight }
                }
                Rectangle {
                    visible: look.on; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 9; width: 24; height: 24; radius: 12; color: M3.accent
                    Icon { anchors.centerIn: parent; name: "check"; size: 17; color: M3.accentInk }
                }
                StateLayer { id: hit; anchors.fill: parent; radius: M3.rLg; onClicked: looks.picked(look.modelData.v) }
                FocusRing {}
            }
        }
    }

    // ── 動畫的節拍：頁面看得到、視窗在用的時候才走 ──
    property int beat: 0
    property string act: "walk"
    readonly property var acts: ["walk", "sit", "sleep", "happy", "dizzy"]      // 點預覽裡的牠會輪流換
    Timer { interval: 180; repeat: true; running: page.visible && !M3.calm && Qt.application.state === Qt.ApplicationActive; onTriggered: page.beat++ }

    Sheet {
        width: parent.width; height: stage.height + basics.height + 26
        Rectangle {
            id: stage
            x: 12; y: 12; width: parent.width - 24; height: 150; radius: M3.inner(M3.rXl, 12)
            gradient: Gradient { GradientStop { position: 0; color: M3.wash } GradientStop { position: 1; color: M3.alpha(M3.lite, M3.dark ? 0.34 : 0.42) } }
            readonly property real ground: height - 30
            Rectangle {       // 影子跟著牠走，跳起來會變小
                x: star.x + (star.width - width) / 2; y: stage.ground - height / 2 - 1
                width: star.width * (0.78 - star.hop / 160); height: 10; radius: 5; color: M3.shade
            }
            PetView {
                id: star
                property real hop: 0
                property bool glad: false
                readonly property real reach: Math.max(0, stage.width - width - 48)
                property real at: 0.5
                readonly property bool strolling: page.act === "walk" && !glad && !M3.calm
                width: 20 * page.px; height: 16 * page.px
                x: 24 + reach * at; y: stage.ground - height - hop
                action: glad ? "happy" : page.act === "walk" && M3.calm ? "idle" : page.act
                frame: page.act === "sleep" ? Math.floor(page.beat / 3) : page.beat
                SequentialAnimation {
                    running: page.visible && star.strolling; loops: Animation.Infinite
                    ScriptAction { script: star.flip = false }
                    NumberAnimation { target: star; property: "at"; to: 1; duration: Math.max(1, (1 - star.at) * star.reach * 22) }
                    ScriptAction { script: star.flip = true }
                    NumberAnimation { target: star; property: "at"; to: 0; duration: Math.max(1, star.reach * 22) }
                    ScriptAction { script: star.flip = false }
                    NumberAnimation { target: star; property: "at"; to: 0.5; duration: Math.max(1, star.reach * 11) }
                }
                SequentialAnimation {
                    id: jump
                    PropertyAction { target: star; property: "glad"; value: true }
                    NumberAnimation { target: star; property: "hop"; to: 40; duration: 220; easing.type: Easing.OutQuad }
                    NumberAnimation { target: star; property: "hop"; to: 0; duration: 420; easing.type: Easing.OutBounce }
                    PauseAnimation { duration: 500 }
                    PropertyAction { target: star; property: "glad"; value: false }
                }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { page.act = page.acts[(page.acts.indexOf(page.act) + 1) % page.acts.length]; if (page.act === "happy") jump.restart() } }
            }
            Column {
                x: 22; y: 16; spacing: 1
                Text { text: page.look.name; color: M3.ink; font.pixelSize: M3.tTitle; font.weight: Font.Bold }
                Text { text: page.look.label; color: M3.dim; font.pixelSize: M3.tLabel }
            }
            Text { anchors.right: parent.right; anchors.rightMargin: 18; y: 18; text: "這裡是預覽，點牠會換動作"; color: M3.dim; font.pixelSize: M3.tLabel }
        }
        Column {
            id: basics
            x: 28; y: stage.y + stage.height + 6; width: parent.width - 56
            Pref {
                title: "顯示在桌面上"; desc: "關掉就會收起來。全螢幕看影片或玩遊戲時，牠會自己躲開"; icon: "pets"
                Toggle { checked: page.shown; onToggled: (v) => Backend.updateSetting("petEnabled", v) }
            }
            Pref {
                title: "名字"; desc: "最多 12 個字，清空再儲存會改回原本的名字"; icon: "edit"
                Field { id: nameBox; width: 200; max: 12; text: page.look.name; onAccepted: page.rename() }
                Btn { text: "儲存"; enabled: nameBox.text.trim() !== page.look.name; anchors.verticalCenter: parent.verticalCenter; onClicked: page.rename() }
            }
            Pref {
                title: "大小"; icon: "open_in_full"
                Seg {
                    readonly property var vals: ["small", "medium", "large"]
                    small: true; model: ["小", "中", "大"]; currentIndex: Math.max(0, vals.indexOf(Backend.settings.petSize || "medium")); onPicked: (i) => Backend.updateSetting("petSize", vals[i])
                }
            }
            Pref {
                title: "找不到牠？"; desc: "按一下，牠會從滑鼠的位置掉下來"; icon: "touch_app"
                Btn { kind: "tonal"; text: "叫牠過來"; onClicked: Backend.callPet() }
            }
        }
    }

    Block {
        title: "品種和毛色"
        Tiles { beat: page.beat; model: star.kinds; current: page.look.species; onPicked: (id) => { Backend.updateSetting("petSpecies", id); jump.restart() } }
        Text { visible: !page.look.tintable; text: page.look.label + "只有原本的毛色。"; color: M3.dim; font.pixelSize: M3.tLabel }
        Tiles { visible: page.look.tintable; furs: true; beat: page.beat; model: star.furs; current: page.look.fur; onPicked: (id) => { Backend.updateSetting("petColor", id); jump.restart() } }
    }

    Block {
        title: "左鍵點牠，打開儀表板"
        desc: page.shown ? "選牠要怎麼把儀表板給你看。選了，牠會馬上在桌面上示範" : "選牠要怎麼把儀表板給你看"
        Looks {
            beat: page.beat
            model: [ { v: "body", t: "放大身體", d: "牠自己變大，內容在肚子上" }, { v: "project", t: "投影機", d: "牠拿投影機，把畫面投出來" },
                     { v: "tv", t: "遙控電視", d: "牠拿遙控器打開一台電視" }, { v: "sign", t: "舉牌子", d: "牠把一塊木牌舉在頭上" },
                     { v: "think", t: "想法泡泡", d: "內容浮在牠頭上的雲裡" }, { v: "scroll", t: "拉捲軸", d: "牠拉開一卷紙給你看" },
                     { v: "float", t: "直接浮出", d: "只有一張卡片，沒有道具" }, { v: "side", t: "螢幕右側", d: "貼在螢幕最右邊，不跟著牠" } ]
            current: page.how
            onPicked: (v) => { Backend.updateSetting("petDashShow", v); page.demo() }
        }
        Pref {
            visible: page.how !== "body" && page.how !== "side"
            title: "儀表板的形狀"; desc: "迷你只放時數和五個常用按鈕"; icon: "aspect_ratio"
            Seg {
                readonly property var vals: ["wide", "card", "mini"]
                small: true; model: ["橫式", "直式", "迷你"]; currentIndex: Math.max(0, vals.indexOf(Backend.settings.petDashStyle || "wide"))
                onPicked: (i) => { Backend.updateSetting("petDashStyle", vals[i]); page.demo() }
            }
        }
        Timer { id: showPanel; interval: 750; onTriggered: Backend.showPetPanel() }      // 等舊的收好再開
    }

    Block {
        title: "右鍵點牠，打開選單"
        desc: page.shown ? "選選單的樣子。選了，牠會馬上在桌面上示範" : "選選單的樣子"
        Looks {
            beat: page.beat; prefix: "menu-"; most: 3
            model: [ { v: "body", t: "寵物身體", d: "牠自己變大，按鈕在肚子上" }, { v: "bubbles", t: "水滴環繞", d: "圓形按鈕繞著牠排一圈" },
                     { v: "grid", t: "控制中心", d: "一張卡片，按鈕排成格子" }, { v: "list", t: "圓角清單", d: "一行一個，有圖示和文字" },
                     { v: "dock", t: "懸浮列", d: "一排小圖示，指到會變大" }, { v: "classic", t: "經典", d: "一般的 Windows 選單" } ]
            current: Backend.settings.petMenuStyle || "bubbles"
            onPicked: (v) => { Backend.updateSetting("petMenuStyle", v); if (page.shown) show.restart() }
        }
        Timer { id: show; interval: 280; onTriggered: Backend.showPetMenu() }      // 等舊的收好再開
    }

    Block {
        title: "提醒和動畫"
        Pref {
            title: "讓牠提醒你"; desc: "登入過期、本月時數、該休息眼睛、太晚了。最多十分鐘講一次"; icon: "notifications"
            Toggle { checked: Backend.settings.petReminders !== false; onToggled: (v) => Backend.updateSetting("petReminders", v) }
        }
        Pref {
            title: "打開和收起時播動畫"; desc: "關掉的話，儀表板和選單會直接出現"; icon: "animation"
            Toggle { checked: Backend.settings.petDashAnim !== false; onToggled: (v) => Backend.updateSetting("petDashAnim", v) }
        }
    }
}
