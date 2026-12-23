pragma Singleton
import QtQuick
import Cool 1.0

// 設計權杖：間距沿用原型的 4 的倍數，色彩交給 Python 的 Material 演算法
QtObject {
    // 主題色盤照舊由 Backend 產生，這裡把「彩色底塊」改成紙張上的墨色淡階，讓版面靠線條分區而不是色塊
    readonly property var c: editorial(Backend.colors, accent, onAccent)
    function mix(a, b, t) {
        var x = Qt.color(a), y = Qt.color(b)
        return Qt.rgba(x.r + (y.r - x.r) * t, x.g + (y.g - x.g) * t, x.b + (y.b - x.b) * t, 1)
    }
    function editorial(src, acc, onAcc) {
        var o = {}
        for (var k in src) o[k] = src[k]
        var p = src.surface, ink = src.onSurface
        o.surfaceContainerLowest = p
        o.surfaceContainerLow = p
        o.surfaceContainer = p
        o.surfaceContainerHigh = mix(p, ink, 0.035)
        o.surfaceContainerHighest = mix(p, ink, 0.07)
        o.primaryContainer = o.secondaryContainer = o.tertiaryContainer = mix(p, ink, 0.09)
        o.onPrimaryContainer = o.onSecondaryContainer = o.onTertiaryContainer = ink
        o.outlineVariant = mix(p, ink, 0.22)
        o.primary = acc
        o.onPrimary = onAcc
        return o
    }

    // 編輯刊物風格：近乎直角、細線分區、墨色為主、單一強調色。圓角仍跟著設定頁的風格調整。
    readonly property real radiusScale: Backend.settings.radiusStyle === "sharp" ? 0
                                     : Backend.settings.radiusStyle === "soft" ? 0.7 : 0.2
    readonly property int rXs: Math.round(8 * radiusScale)
    readonly property int rSm: Math.round(12 * radiusScale)
    readonly property int rMd: Math.round(16 * radiusScale)
    readonly property int rLg: Math.round(20 * radiusScale)
    readonly property int rXl: Math.round(24 * radiusScale)
    readonly property int rXxl: Math.round(28 * radiusScale)

    readonly property color paper: c.surface
    readonly property color ink: c.onSurface
    readonly property color dim: c.onSurfaceVariant
    readonly property color rule: alpha(c.onSurface, 0.16)
    // 米白主題用朱紅當強調色；其他主題沿用自己的主色
    // 看種子色而不是主題 id：切深色後 id 會變成 custom，強調色仍要是朱紅
    readonly property bool ivory: Qt.colorEqual(Backend.seed, "#9a6b3f")
    readonly property color accent: ivory ? (Backend.dark ? "#ff6a3d" : "#dd4417") : Backend.colors.primary
    readonly property color onAccent: ivory ? "#ffffff" : Backend.colors.onPrimary
    readonly property string display: "Bahnschrift"

    // 縮放：設定頁的「介面字級」直接影響下列字級權杖
    // 密度：緊湊／標準／寬鬆會調整頁面區塊之間的垂直間距
    readonly property real densityFactor: Backend.settings.density === "compact" ? 0.65
                                       : Backend.settings.density === "wide" ? 1.45 : 1
    readonly property int gap: Math.max(6, Math.round(14 * densityFactor))
    readonly property int gapLg: Math.max(8, Math.round(16 * densityFactor))

    // 動態：標準 / 強調 / 彈簧（Caelestia 的 expressive spatial）
    readonly property var standard: [0.2, 0, 0, 1, 1, 1]
    readonly property var emphasized: [0.05, 0.7, 0.1, 1, 1, 1]
    readonly property var spring: [0.38, 1.21, 0.22, 1, 1, 1]
    readonly property bool calm: Backend.settings.reduceMotion === true
    readonly property int dShort: calm ? 0 : 150
    readonly property int dMed: calm ? 0 : 300
    readonly property int dLong: calm ? 0 : 500

    // 字級：跟著設定頁的介面字級調整
    // 介面縮放（80–120%）套用在文字大小上，與「介面字級」相乘
    readonly property real uiScale: Math.max(0.8, Math.min(1.2, (Backend.settings.uiScale ? Backend.settings.uiScale : 100) / 100))
    readonly property int fontBase: Math.round((Backend.settings.fontSize ? Backend.settings.fontSize : 14) * uiScale)
    readonly property int tMicro: Math.max(9, fontBase - 3)
    readonly property int tLabel: Math.max(10, fontBase - 2)
    readonly property int tBody: fontBase
    readonly property int tBodyLg: fontBase + 2
    readonly property int tTitle: fontBase + 6
    readonly property int tHeadline: fontBase + 14
    readonly property int tDisplay: fontBase + 26

    readonly property string mono: Backend.settings.terminalFont ? Backend.settings.terminalFont : "Cascadia Mono"

    function tone(i) { var k = i % 3; return k === 0 ? c.primaryContainer : (k === 1 ? c.secondaryContainer : c.tertiaryContainer) }
    function onTone(i) { var k = i % 3; return k === 0 ? c.onPrimaryContainer : (k === 1 ? c.onSecondaryContainer : c.onTertiaryContainer) }
    function solid(i) { var k = i % 3; return k === 0 ? c.primary : (k === 1 ? c.secondary : c.tertiary) }
    function alpha(color, a) { var k = Qt.color(color); return Qt.rgba(k.r, k.g, k.b, a) }
    function hours(min) { return (min / 60).toFixed(1) + "h" }
    function clock(min) { var h = Math.floor(min / 60); var m = Math.round(min % 60); return h + "h " + (m < 10 ? "0" : "") + m + "m" }
}
