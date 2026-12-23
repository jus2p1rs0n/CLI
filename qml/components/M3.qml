pragma Singleton
import QtQuick
import Cool 1.0

// 設計變數。材質有三種：液體（主色）、乳白面（面板）、玻璃（浮在內容上的東西），全部從目前主題的顏色推導。
QtObject {
    id: m
    readonly property var c: Backend.colors
    readonly property bool dark: Backend.dark

    // ── 墨色與主色 ──
    readonly property color ink: c.onSurface
    readonly property color dim: c.onSurfaceVariant
    readonly property color accent: c.primary
    readonly property color accentInk: c.onPrimary

    // ── 液體：淺處偏亮偏暖，深處沉一點 ──
    readonly property color lite: Qt.hsla(hue(accent, 0.014), Math.min(1, accent.hslSaturation * 1.42), accent.hslLightness + (1 - accent.hslLightness) * 0.31, 1)
    readonly property color deep: Qt.hsla(hue(accent, 0.003), Math.min(1, accent.hslSaturation * 1.2), accent.hslLightness * 0.88, 1)
    readonly property bool darkInk: !dark && accentInk.hslLightness < 0.5   // 淺色主題卻配深色字：水滴要亮一點才看得清楚
    readonly property color dropA: mix(lite, accent, darkInk ? 0.3 : 0.62)  // 水滴（按鈕、選取）由上往下的兩個顏色
    readonly property color dropB: darkInk ? mix(lite, accent, 0.72) : deep

    // ── 乳白面與凹槽 ──
    // 內建的亮色主題，最亮的面板放在 Highest；自訂顏色、或把深色主題切成亮色時反過來，最亮的是 Lowest，底色也幾乎全白，要補一點主色
    readonly property bool pale: !dark && Qt.color(c.surfaceContainerLowest).hslLightness > Qt.color(c.surfaceContainerHighest).hslLightness
    readonly property color ground: pale ? mix(c.surface, c.primaryContainer, 0.42) : c.surface
    readonly property color sheet: dark ? c.surfaceContainer : pale ? mix(c.surfaceContainerLowest, c.primaryContainer, 0.06) : c.surfaceContainerHighest
    readonly property color sheetHi: dark ? c.surfaceContainerHigh : sheet
    readonly property color well: alpha(ink, dark ? 0.085 : 0.055)
    readonly property color wellHi: alpha(ink, dark ? 0.15 : 0.10)
    readonly property color wash: alpha(accent, dark ? 0.24 : 0.13)  // 選取的列、淡淡的主色底
    readonly property color shade: dark ? Qt.rgba(0, 0, 0, 0.46) : alpha(mix(accent, "#000000", 0.18), 0.21)
    readonly property color glassTint: alpha(sheetHi, dark ? 0.56 : 0.50)
    readonly property color glassShade: dark ? Qt.rgba(0, 0, 0, 0.55) : alpha(mix(accent, "#000000", 0.18), 0.28)

    // 介面在沒有 Direct3D 的環境會改用單色圓角方塊，不靠著色器
    property bool gpu: true
    property Item backdrop: null                                     // 玻璃要模糊的內容層（由主視窗設定）
    property Item overlay: null                                      // 對話框放的最上層（由主視窗設定）

    // ── 圓角：外層大、裡面依間距遞減，轉角才會同心 ──
    readonly property real radiusScale: Backend.settings.radiusStyle === "sharp" ? 0.6
                                      : Backend.settings.radiusStyle === "soft" ? 1.25 : 1
    readonly property int rXs: Math.round(10 * radiusScale)
    readonly property int rSm: Math.round(14 * radiusScale)
    readonly property int rMd: Math.round(18 * radiusScale)
    readonly property int rLg: Math.round(24 * radiusScale)
    readonly property int rXl: Math.round(32 * radiusScale)
    readonly property int rXxl: Math.round(42 * radiusScale)
    function inner(r, gap) { return Math.max(6, r - gap) }

    // ── 間距 ──
    readonly property real densityFactor: Backend.settings.density === "compact" ? 0.7
                                        : Backend.settings.density === "wide" ? 1.4 : 1
    readonly property int gap: Math.max(6, Math.round(12 * densityFactor))
    readonly property int gapLg: Math.max(8, Math.round(16 * densityFactor))
    readonly property int edge: 20                                   // 內容與視窗邊緣
    readonly property int top: 70                                    // 上方浮島佔掉的高度，內容從它下面捲過去
    property real dock: 0                                            // 終端機開在下方時擋住的高度（由主視窗設定）
    readonly property real bottom: (Backend.settings.showStatusBar !== false ? 50 : 20) + dock

    // ── 動態 ──
    readonly property var standard: [0.2, 0, 0, 1, 1, 1]
    readonly property var emphasized: [0.05, 0.7, 0.1, 1, 1, 1]
    readonly property var spring: [0.34, 1.36, 0.5, 1, 1, 1]
    readonly property bool calm: Backend.settings.reduceMotion === true
    readonly property int dShort: calm ? 0 : 150
    readonly property int dMed: calm ? 0 : 280
    readonly property int dLong: calm ? 0 : 480

    // ── 字 ──
    readonly property real uiScale: Math.max(0.8, Math.min(1.2, (Backend.settings.uiScale ? Backend.settings.uiScale : 100) / 100))
    readonly property int fontBase: Math.round((Backend.settings.fontSize ? Backend.settings.fontSize : 14) * uiScale)
    readonly property int tMicro: Math.max(10, fontBase - 2)
    readonly property int tLabel: Math.max(11, fontBase - 1)
    readonly property int tBody: fontBase
    readonly property int tBodyLg: fontBase + 2
    readonly property int tTitle: fontBase + 6
    readonly property int tHeadline: fontBase + 14
    readonly property int tDisplay: fontBase + 26
    readonly property string display: "Cool Round TC Display"        // 只有數字與時分秒，用在大數字
    readonly property string round: "Cool Round TC"
    readonly property string mono: Backend.settings.terminalFont ? Backend.settings.terminalFont : "Cascadia Mono"

    function hue(col, shift) { return col.hslHue < 0 ? 0 : (col.hslHue + shift) % 1 }
    function tone(i) { var k = i % 3; return k === 0 ? c.primaryContainer : (k === 1 ? c.secondaryContainer : c.tertiaryContainer) }
    function onTone(i) { var k = i % 3; return k === 0 ? c.onPrimaryContainer : (k === 1 ? c.onSecondaryContainer : c.onTertiaryContainer) }
    function solid(i) { var k = i % 3; return k === 0 ? c.primary : (k === 1 ? c.secondary : c.tertiary) }
    function alpha(color, a) { var k = Qt.color(color); return Qt.rgba(k.r, k.g, k.b, a) }
    function mix(a, b, t) { var x = Qt.color(a), y = Qt.color(b); return Qt.rgba(x.r + (y.r - x.r) * t, x.g + (y.g - x.g) * t, x.b + (y.b - x.b) * t, x.a + (y.a - x.a) * t) }
    function hours(min) { return (min / 60).toFixed(1) + "h" }
    function clock(min) { var h = Math.floor(min / 60); var k = Math.round(min % 60); return h + "h " + (k < 10 ? "0" : "") + k + "m" }
    // 時間一律寫到秒，跟命令列版一樣，剛好 0 秒也寫出來
    function hm(min) { var t = Math.round((min || 0) * 60), s = t % 60; return Math.floor(t / 3600) + " 小時 " + (Math.floor(t / 60) % 60) + " 分 " + s + " 秒" }
    function hmShort(min) { var t = Math.round((min || 0) * 60), s = t % 60, k = Math.floor(t / 60) % 60; return Math.floor(t / 3600) + "h" + (k < 10 ? "0" : "") + k + "m" + (s < 10 ? "0" : "") + s + "s" }
    // 信箱：設定開了「遮住個資」就只留網域
    function mail(value) {
        var e = String(value || "")
        if (Backend.settings.maskSensitive !== true) return e
        var at = e.indexOf("@")
        return at > 0 ? "••••" + e.substring(at) : "••••"
    }
    // 水面高低：跟 tank.hlsl 的 wave() 同一條公式，浮在上面的東西才會貼著水
    function wave(x, t, k) { return Math.sin(x * 0.0105 + t * 1.25 + k) + 0.55 * Math.sin(x * 0.0231 - t * 1.75 + k * 2.1) + 0.22 * Math.sin(x * 0.0467 + t * 2.6 + k * 3.7) }
}
