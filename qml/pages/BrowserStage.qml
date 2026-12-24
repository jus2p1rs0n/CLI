import QtQuick
import Cool 1.0
import "../components"

// 管理內嵌的瀏覽器視窗。兩種排法：
//   stage 舞台：一個大的，其他縮成旁邊的小卡，點一下就換上來
//   grid  並排：平均分配，誰也不會被切得特別小
// 動的時候只移動快照（真正的視窗先停到螢幕外），停下來才把真正的視窗放回相框裡，所以不會卡，也不會撕裂。
Item {
    id: st
    property var host: null
    property bool shown: false                       // 這一頁已經站穩，而且沒有被對話框蓋住
    property string mode: "stage"
    signal modeWanted(string mode)
    signal note(string text)

    property var order: []                           // 視窗編號，第 0 個是主畫面
    property bool moving: false
    property bool parked: false
    property var waiting: []                         // 開始動之前，等這些視窗的快照
    property var held: null                          // 正被抓著的相框
    property point pointer: Qt.point(0, 0)
    property real lastOpen: 0
    property int turn: 0
    readonly property real gap: M3.gap

    ListModel { id: wins }
    Repeater { id: frames; model: wins; delegate: BrowserFrame { stage: st } }
    function frameOf(wid) { for (let i = 0; i < frames.count; ++i) { const f = frames.itemAt(i); if (f && f.wid === wid && !f.leaving) return f } return null }
    function each(fn) { for (let i = 0; i < frames.count; ++i) { const f = frames.itemAt(i); if (f && !f.leaving) fn(f) } }

    // ───────── 排法 ─────────
    function cells() {
        const n = order.length, W = width, H = height, out = []
        if (n === 0 || W < 50 || H < 50) return out
        if (n === 1) return [{ x: 0, y: 0, w: W, h: H, big: true }]
        if (mode === "stage") {
            const cw = Math.round(Math.max(150, Math.min(230, W * 0.17))), k = n - 1, ch = Math.round(Math.max(64, Math.min(cw * 0.62 + 28, (H - gap * (k - 1)) / k)))
            const step = k > 1 ? Math.min(ch + gap, (H - ch) / (k - 1)) : 0             // 放不下就疊起來一點
            const y0 = Math.max(0, (H - ch - step * (k - 1)) / 2)
            out.push({ x: 0, y: 0, w: W - cw - gap, h: H, big: true })
            for (let i = 0; i < k; ++i) out.push({ x: W - cw, y: y0 + step * i, w: cw, h: ch, big: false })
            return out
        }
        // 並排：挑一個讓每格最接近 3:2 的欄數，最後一列不滿就拉寬
        let cols = 1, best = 1e9
        for (let c = 1; c <= n; ++c) {
            const r = Math.ceil(n / c), a = ((W - gap * (c - 1)) / c) / ((H - gap * (r - 1)) / r), d = Math.abs(Math.log(a / 1.5))
            if (d < best) { best = d; cols = c }
        }
        const rows = Math.ceil(n / cols), h = (H - gap * (rows - 1)) / rows
        for (let i = 0; i < n; ++i) {
            const r = Math.floor(i / cols), m = r === rows - 1 ? n - cols * (rows - 1) : cols, w = (W - gap * (m - 1)) / m
            out.push({ x: (i % cols) * (w + gap), y: r * (h + gap), w: w, h: h, big: true })
        }
        return out
    }

    // 重新決定每個相框要去哪裡；smooth = 用動畫過去
    function arrange(smooth) {
        const c = cells()
        let differs = false
        for (let i = 0; i < c.length; ++i) {
            const f = frameOf(order[i])
            if (!f) continue
            if (f.aim(c[i], i)) differs = true
        }
        if (!differs && !held) { if (!moving) settle(); return }
        if (!smooth || M3.calm) { each(function (f) { f.jump() }); moving = false; ticker.running = false; settle(); return }
        start()
    }
    function start() {
        if (moving) { resizeLater.restart(); if (!ticker.running && waiting.length === 0) go(); return }
        moving = true; parked = false
        const need = []
        if (shown) each(function (f) { if (f.live) need.push(f.wid) })
        waiting = need
        if (need.length === 0) { go(); return }
        for (const wid of need) host.grab(wid)
        patience.restart()                           // 網頁沒回應就用上一張，不要一直等
    }
    Timer { id: patience; interval: 70; onTriggered: st.go() }
    function go() { patience.stop(); waiting = []; ticker.warm = 0; ticker.running = true }

    // 每一格畫面往目標靠一步：彈簧帶速度，半路改變目標也不會頓一下
    FrameAnimation {
        id: ticker
        property int warm: 0
        onTriggered: {
            if (++warm < 2) return                   // 先讓快照畫出來，再把真正的視窗拿走，中間才不會空一格
            if (!st.parked) { st.parked = true; if (st.shown) st.each(function (f) { f.park() }); resizeLater.restart() }
            const dt = Math.min(frameTime, 0.034)
            let busy = st.held !== null
            st.each(function (f) { if (f.step(dt)) busy = true })
            if (!busy) { running = false; st.moving = false; st.settle() }
        }
    }
    // 目標大小定了之後，讓收起來的視窗先換好大小、重新拍一張，快照會淡入成新的版面
    Timer { id: resizeLater; interval: 90; onTriggered: if (st.moving && st.parked && st.shown) { st.each(function (f) { f.park() }); reshoot.restart() } }
    Timer { id: reshoot; interval: 110; onTriggered: if (st.shown && st.host) st.each(function (f) { st.host.grab(f.wid) }) }

    // 停下來：大相框放回真正的視窗，小卡繼續用快照
    function settle() {
        if (!host || moving) return
        each(function (f) { if (st.shown) f.land(); else f.hide() })
        if (shown) reshoot.restart()
    }
    onShownChanged: {
        if (!shown) { patience.stop(); ticker.running = false; moving = false; held = null; each(function (f) { f.jump() }) }
        arrange(false)
    }
    onModeChanged: arrange(true)
    onWidthChanged: arrange(shown)
    onHeightChanged: arrange(shown)
    onGapChanged: arrange(true)

    // 小卡的快照定時更新，一次一張
    Timer {
        interval: 1600; repeat: true; running: st.shown && !st.moving && st.order.length > 0
        onTriggered: { st.turn = (st.turn + 1) % st.order.length; st.host.grab(st.order[st.turn]) }
    }

    // ───────── 視窗進出 ─────────
    function adopt(wid) {
        if (order.indexOf(wid) >= 0) return
        const now = Date.now(), o = order.slice()
        // 一次開好幾個課程：第一個留在主畫面；隔了一陣子才開的，代表現在想看它，直接放主畫面
        if (o.length > 0 && now - lastOpen < 6000) o.push(wid); else o.unshift(wid)
        lastOpen = now
        order = o
        wins.append({ wid: wid })
        arrange(true)
    }
    function forget(wid) {
        const f = frameOf(wid)
        order = order.filter(function (x) { return x !== wid })
        if (held === f) held = null
        if (f) f.leave()
        arrange(true)
    }
    function bury(wid) { for (let i = 0; i < wins.count; ++i) if (wins.get(i).wid === wid) { wins.remove(i); return } }
    Connections {
        target: st.host
        function onOpened(id) { st.adopt(id) }
        function onClosed(id) { st.forget(id) }
        function onShot(id) {
            const f = st.frameOf(id)
            if (f) f.refresh()
            const k = st.waiting.indexOf(id)
            if (k >= 0) { st.waiting = st.waiting.filter(function (x) { return x !== id }); if (st.waiting.length === 0) st.go() }
        }
        function onStrayed(id, rect) {
            const f = st.frameOf(id)
            if (!f) return
            f.fromBody(rect)
            const t = st.cellAt(rect.x + rect.width / 2, rect.y + 20)
            if (t >= 0) st.moveTo(id, t)
            st.arrange(true)
        }
    }
    onHostChanged: if (host) { for (const id of host.ids()) adopt(id) }

    // ───────── 操作 ─────────
    function cellAt(x, y) {
        const c = cells()
        for (let i = 0; i < c.length; ++i) if (x >= c[i].x && x < c[i].x + c[i].w && y >= c[i].y && y < c[i].y + c[i].h) return i
        return -1
    }
    function moveTo(wid, index) {
        const from = order.indexOf(wid)
        if (from < 0 || from === index) return false
        const o = order.slice()
        if (mode === "stage") { o[from] = o[index]; o[index] = wid }                     // 舞台：兩個互換
        else { o.splice(from, 1); o.splice(index, 0, wid) }                              // 並排：插進去，其他讓位
        order = o
        return true
    }
    function promote(wid) { if (moveTo(wid, 0)) arrange(true) }
    function pickUp(f, x, y) { held = f; pointer = Qt.point(x, y); start() }
    function drag(x, y) {
        if (!held) return
        pointer = Qt.point(x, y)
        const t = cellAt(x, y)
        if (t >= 0 && moveTo(held.wid, t)) arrange(true)
        start()
    }
    function letGo(outside) {
        const f = held
        held = null
        if (!f) return
        if (outside) { host.popOut(f.wid, 0, 0); note("已變回獨立的視窗") }
        else arrange(true)
        start()
    }
}
