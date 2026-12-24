import QtQuick
import Cool 1.0
import "../components"

// 一個瀏覽器的相框：上面是可以抓的標題列，下面墊著快照，真正的視窗停好之後疊在快照上面
Item {
    id: f
    required property int wid
    property var stage: null
    property bool live: false
    property bool leaving: false
    property bool big: true                                   // 目標是大相框還是小卡
    property bool tall: true                                  // 目前畫成哪一種；真的開始動了才換，免得在原地先變形
    property int slot: 0
    // 目前位置與速度、目標
    property real cx: 0; property real cy: 0; property real cw: 100; property real ch: 80
    property var vel: [0, 0, 0, 0]
    property var goal: null
    property real gripX: 0.5; property real gripY: 0.1      // 抓著相框的哪裡（比例），大小變了也不會離開滑鼠
    readonly property bool lifted: stage && stage.held === f
    property real lean: 0

    x: cx; y: cy; width: cw; height: ch
    z: lifted ? 50 : leaving ? -1 : big ? 1 : 2
    transform: Rotation { origin.x: f.width * f.gripX; origin.y: f.height * f.gripY; angle: f.lean }

    readonly property real pad: 7
    property real k: tall ? 1 : 0                              // 1 = 大相框（標題在上），0 = 小卡（標題在下）
    Behavior on k { NumberAnimation { duration: M3.dMed; easing.type: Easing.OutCubic } }
    readonly property real bodyY: pad + 35 * k
    readonly property real bodyH: ch - bodyY - pad - 21 * (1 - k)

    opacity: 0; scale: 0.9
    Component.onCompleted: { enter.start(); refresh() }
    ParallelAnimation {
        id: enter
        NumberAnimation { target: f; property: "opacity"; to: 1; duration: M3.dMed; easing.type: Easing.OutCubic }
        NumberAnimation { target: f; property: "scale"; to: 1; duration: M3.dLong; easing.type: Easing.OutBack; easing.overshoot: 1.1 }
    }
    SequentialAnimation {
        id: exit
        ParallelAnimation {
            NumberAnimation { target: f; property: "opacity"; to: 0; duration: M3.dMed; easing.type: Easing.InCubic }
            NumberAnimation { target: f; property: "scale"; to: 0.88; duration: M3.dMed; easing.type: Easing.InCubic }
        }
        ScriptAction { script: f.stage.bury(f.wid) }
    }
    function leave() { leaving = true; live = false; enter.stop(); exit.start() }

    // ───────── 移動 ─────────
    function aim(c, i) {
        const fresh = goal === null
        const same = !fresh && Math.abs(c.x - cx) + Math.abs(c.y - cy) + Math.abs(c.w - cw) + Math.abs(c.h - ch) < 0.6
                     && goal.x === c.x && goal.y === c.y && goal.w === c.w && goal.h === c.h
        goal = c; big = c.big; slot = i
        if (fresh) { jump(); return true }
        return !same
    }
    function jump() { if (!goal) return; tall = big; cx = goal.x; cy = goal.y; cw = goal.w; ch = goal.h; vel = [0, 0, 0, 0]; lean = 0 }
    function step(dt) {
        if (!goal) return false
        tall = big
        const hold = lifted
        const to = hold ? [stage.pointer.x - gripX * cw, stage.pointer.y - gripY * ch, goal.w, goal.h] : [goal.x, goal.y, goal.w, goal.h]
        const at = [cx, cy, cw, ch], v = vel
        const kP = hold ? 1500 : 270, dP = hold ? 66 : 29              // 抓著的時候跟得緊，放開後略帶回彈
        const n = Math.max(1, Math.ceil(dt / 0.006)), h = dt / n
        let far = false
        for (let i = 0; i < 4; ++i) {
            const s = i < 2 ? kP : 270, d = i < 2 ? dP : 30            // 大小不回彈，避免內容抖動
            for (let j = 0; j < n; ++j) { v[i] += ((to[i] - at[i]) * s - v[i] * d) * h; at[i] += v[i] * h }
            if (Math.abs(to[i] - at[i]) > 0.4 || Math.abs(v[i]) > 12) far = true
        }
        cx = at[0]; cy = at[1]; cw = at[2]; ch = at[3]
        const tilt = hold ? Math.max(-3.5, Math.min(3.5, v[0] * 0.0022)) : 0
        lean += (tilt - lean) * Math.min(1, dt * 14)
        if (Math.abs(lean) > 0.05) far = true
        if (!far) jump()
        return far
    }
    function fromBody(r) { cx = r.x - pad; cy = r.y - bodyY; cw = r.width + 2 * pad; ch = r.height + bodyY + pad; vel = [0, 0, 0, 0] }

    // ───────── 真正的視窗 ─────────
    // 小卡的視窗維持主畫面的大小，換上去的時候不用重新排版
    function park() {
        const c = big ? goal : stage.cells()[0]
        if (!c) return
        live = false
        stage.host.park(wid, Math.round(c.w - 2 * pad), Math.round(c.h - 2 * pad - 35))
    }
    function land() {
        if (!goal) return
        if (!big) { park(); return }
        stage.host.place(wid, Math.round(cx + pad), Math.round(cy + pad + 35), Math.round(cw - 2 * pad), Math.round(ch - 2 * pad - 35), 14, M3.inner(M3.rLg + 4, pad))
        live = true
    }
    function hide() { live = false; stage.host.conceal(wid) }
    function refresh() {
        const next = front.shown ? rear : front
        next.load(stage.host, wid)
        front.shown = !front.shown
        name.text = (stage.host.titleOf(wid) || "").replace(/( - (設定檔|個人|工作|Profile|Personal|Work)[^-]*)? - [^-]*(Edge|Chrome|Chromium)[^-]*$/, "") || "載入中"
    }

    Milk { anchors.fill: parent; radius: M3.rLg + 4; lift: f.lifted ? 34 : 14; Behavior on lift { NumberAnimation { duration: M3.dMed } } }

    Item {
        x: f.pad; y: f.bodyY; width: f.cw - 2 * f.pad; height: f.bodyH
        Rectangle { anchors.fill: parent; radius: 16; color: M3.well; Icon { anchors.centerIn: parent; name: "language"; size: f.big ? 44 : 24; color: M3.dim; opacity: 0.5 } }
        // 兩張輪流：新的一張淡入蓋過舊的
        WindowShot { id: rear; anchors.fill: parent; radiusTop: 14; radiusBottom: f.big ? M3.inner(M3.rLg + 4, f.pad) : 14; visible: ready }
        WindowShot {
            id: front
            property bool shown: false
            anchors.fill: parent; radiusTop: 14; radiusBottom: rear.radiusBottom; visible: ready && opacity > 0
            opacity: shown ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: M3.dShort } }
        }
    }

    MouseArea {
        id: hit
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: f.lifted ? Qt.ClosedHandCursor : f.big ? Qt.OpenHandCursor : Qt.PointingHandCursor
        property point down: Qt.point(0, 0)
        property bool far: false
        onEntered: if (f.stage.shown && !f.stage.moving) f.stage.host.grab(f.wid)         // 滑過來就先拍一張，抓起來時才是最新的
        onPressed: function (e) { down = Qt.point(e.x, e.y); far = false }
        onPositionChanged: function (e) {
            if (!pressed) return
            const p = mapToItem(f.stage, e.x, e.y)
            if (!far && Math.abs(e.x - down.x) + Math.abs(e.y - down.y) > 8) {
                far = true
                f.gripX = down.x / f.cw; f.gripY = down.y / f.ch
                f.stage.pickUp(f, p.x, p.y)
            } else if (far) f.stage.drag(p.x, p.y)
        }
        onReleased: function (e) {
            if (!far) return
            const w = f.Window.window, p = mapToItem(null, e.x, e.y)
            f.stage.letGo(p.x < -20 || p.y < -20 || p.x > w.width + 20 || p.y > w.height + 20)
        }
        onCanceled: if (far) f.stage.letGo(false)
        onClicked: if (!far && !f.big) f.stage.promote(f.wid)
        onDoubleClicked: if (f.big && f.stage.order.length > 1) { f.stage.moveTo(f.wid, 0); f.stage.modeWanted(f.stage.mode === "stage" ? "grid" : "stage") }
    }

    Text {
        id: name
        x: f.pad + 11; y: f.k > 0.5 ? f.pad : f.ch - 26
        width: f.cw - 2 * x - (f.k > 0.5 ? acts.width + 8 : 0); height: f.k > 0.5 ? 32 : 22
        verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
        text: "載入中"; color: f.big ? M3.ink : M3.dim; font.pixelSize: f.big ? M3.tBody : M3.tMicro; font.weight: Font.Bold
        opacity: Math.abs(f.k * 2 - 1)
    }
    Row {
        id: acts
        visible: f.k > 0.5; opacity: f.k * 2 - 1
        anchors.right: parent.right; anchors.rightMargin: f.pad + 2; y: f.pad; spacing: 2
        IconBtn { size: 32; visible: f.stage.mode === "grid" && f.stage.order.length > 1; icon: "open_in_full"; onClicked: { f.stage.moveTo(f.wid, 0); f.stage.modeWanted("stage") } }
        IconBtn { size: 32; icon: "open_in_new"; onClicked: { f.stage.host.popOut(f.wid); f.stage.note("已變回獨立的視窗") } }
        IconBtn { size: 32; icon: "close"; danger: true; onClicked: f.stage.host.closeOne(f.wid) }
    }
}
