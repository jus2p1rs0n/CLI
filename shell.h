#pragma once
// 外殼：選擇並切換介面版本；新版介面的標題列由自己畫（視窗的陰影、圓角、貼齊、縮放仍交給 Windows）。
#include <QAbstractNativeEventFilter>
#include <QColor>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QVariantList>

class Backend;

class Shell : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
    Q_PROPERTY(QString ui READ ui CONSTANT)                     // 現在載入的是哪一版
    Q_PROPERTY(QVariantList versions READ versions CONSTANT)    // [{id,label,desc}]
    Q_PROPERTY(bool framed READ framed NOTIFY framedChanged)    // true = 標題列已由 QML 接手
    Q_PROPERTY(int capHover READ capHover NOTIFY capChanged)    // 滑鼠在哪顆視窗按鈕上：0 無、1 縮小、2 放大、3 關閉
    Q_PROPERTY(int capPressed READ capPressed NOTIFY capChanged)
public:
    struct Version { const char *id, *file; const char16_t *label, *desc; };
    static const QList<Version> &all();
    static QString fileOf(const QString &id);                   // 相對於根目錄；不認得的 id 回傳空字串
    static QString chosen(Backend *backend, const QStringList &args);   // --ui > 設定 > 預設；--ui 會寫回設定

    Shell(Backend *backend, const QString &rootDir, QObject *parent);
    ~Shell() override;
    void setUi(const QString &id) { m_ui = id; }

    QString ui() const { return m_ui; }
    QVariantList versions() const;
    bool framed() const { return m_hwnd != nullptr; }
    int capHover() const { return m_hover; }
    int capPressed() const { return m_pressed; }

    Q_INVOKABLE void switchUi(const QString &id);               // 記住選擇並重新開啟程式
    Q_INVOKABLE void adopt(QObject *window, qreal strip);       // 接手標題列；strip = 上方可拖曳的高度
    Q_INVOKABLE void addChrome(QQuickItem *item);               // 可拖曳範圍裡仍要能點的元件
    Q_INVOKABLE void setCaptionButtons(QQuickItem *min, QQuickItem *max, QQuickItem *close);
    Q_INVOKABLE void tint(const QColor &border, bool dark);     // 邊框與系統選單的深淺
    Q_INVOKABLE QRectF workArea(QObject *window) const;         // 視窗所在螢幕扣掉工作列

    bool nativeEventFilter(const QByteArray &type, void *message, qintptr *result) override;

signals:
    void framedChanged();
    void capChanged();

private:
    void setCap(int hover, int pressed);
    int capAt(const QPointF &scene) const;
    bool onChrome(const QPointF &scene) const;

    Backend *m_backend;
    QString m_root, m_ui;
    QPointer<QQuickWindow> m_window;
    void *m_hwnd = nullptr;
    qreal m_strip = 0;
    QList<QPointer<QQuickItem>> m_chrome;
    QPointer<QQuickItem> m_caps[3];
    int m_hover = 0, m_pressed = 0;
};
