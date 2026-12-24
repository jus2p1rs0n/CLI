import QtQuick
import Cool 1.0
import "../../components"

// 隱私與更新：登入資料、鎖定、資料管理、連線、更新
Column {
    id: page
    signal notify(string text)
    width: parent ? parent.width : 0
    spacing: M3.gapLg

    readonly property string st: Updater.state
    readonly property bool fresh: st === "available" || st === "ready"
    // 家目錄縮成 ~，完整路徑按「複製路徑」取得
    readonly property string shortDir: { var d = String(Backend.dataDir), h = String(Backend.homeDir); return h !== "" && d.indexOf(h) === 0 ? "~" + d.slice(h.length) : d }

    Block {
        title: "更新"
        Row {
            width: parent.width; height: 74; spacing: 16
            Rectangle {
                width: 54; height: 54; radius: 27; color: M3.wash; anchors.verticalCenter: parent.verticalCenter
                Icon { anchors.centerIn: parent; name: page.st === "uptodate" ? "verified" : "system_update"; size: 28; fill: 1; color: M3.accent }
            }
            Column {
                anchors.verticalCenter: parent.verticalCenter; spacing: 3; width: parent.width - 70 - upBtns.width - 16
                Text {
                    color: M3.ink; font.pixelSize: M3.tBodyLg; font.weight: Font.Bold
                    text: page.fresh ? "有新版本 v" + Updater.latest : page.st === "blocked" ? "有新版本 v" + Updater.latest + "，要手動下載"
                        : page.st === "checking" ? "正在檢查更新" : page.st === "downloading" ? "正在下載並檢查檔案，" + Math.round(Updater.progress * 100) + "%"
                        : page.st === "applying" ? "正在換成新版，等一下會自動重新打開" : page.st === "uptodate" ? "已經是最新版" : "cool 學習工作台"
                }
                Text { width: parent.width; wrapMode: Text.WordWrap; color: Updater.error ? M3.c.error : M3.dim; font.pixelSize: M3.tLabel; text: Updater.error ? Updater.error : "目前版本 v" + (Updater.current || "?") }
            }
            Row {
                id: upBtns
                anchors.verticalCenter: parent.verticalCenter; spacing: 8
                Btn { visible: page.fresh; text: page.st === "ready" ? "更新並重新打開" : "下載並更新"; icon: "download"; onClicked: Updater.updateNow() }
                Btn { visible: page.st === "blocked"; kind: "tonal"; text: "打開下載頁"; icon: "open_in_new"; onClicked: Updater.openPage() }
                Btn { visible: !Updater.busy && !page.fresh; kind: "tonal"; text: "檢查更新"; icon: "refresh"; onClicked: Updater.check(true) }
            }
        }
        Tube { visible: page.st === "downloading"; width: parent.width; height: 14; value: Updater.progress }
        Text { visible: page.fresh && Updater.notes.length > 0; width: parent.width; bottomPadding: 6; wrapMode: Text.Wrap; maximumLineCount: 6; elide: Text.ElideRight; color: M3.dim; font.pixelSize: M3.tLabel; lineHeight: 1.3; text: Updater.notes }
        Pref {
            title: "啟動時檢查有沒有新版"; icon: "autorenew"
            Toggle { checked: Backend.settings.updateCheck !== false; onToggled: (v) => Backend.updateSetting("updateCheck", v) }
        }
    }

    Block {
        id: logBlock
        title: "更新紀錄"
        desc: "每一版改了什麼，以及你是什麼時候更新的"
        property int openAt: 0                         // 展開的是第幾個，-1 = 全部收起
        Repeater {
            model: Updater.log
            Column {
                id: ver
                required property var modelData
                required property int index
                readonly property bool unfolded: logBlock.openAt === index
                width: parent.width
                Item {
                    width: parent.width; height: 62
                    Rectangle { x: -12; width: parent.width + 24; height: parent.height; radius: M3.rMd; color: M3.wash; opacity: rowHit.containsMouse ? 0.7 : 0; Behavior on opacity { NumberAnimation { duration: M3.dShort } } }
                    Text { id: num; width: 74; anchors.verticalCenter: parent.verticalCenter; text: "v" + ver.modelData.version; color: M3.accent; font.pixelSize: M3.tBodyLg; font.weight: Font.Bold }
                    Column {
                        anchors.left: num.right; anchors.right: tail.left; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 3
                        Text { width: parent.width; elide: Text.ElideRight; text: ver.modelData.title || ""; color: M3.ink; font.pixelSize: M3.tBody; font.weight: Font.Bold }
                        Text { width: parent.width; elide: Text.ElideRight; color: M3.dim; font.pixelSize: M3.tLabel; text: ver.modelData.date + " 發布" + (ver.modelData.when ? "，你在 " + ver.modelData.when + " 更新" : "") }
                    }
                    Row {
                        id: tail
                        anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: 10
                        Chip { visible: ver.modelData.current; text: "目前版本"; icon: "check_circle"; tone: M3.alpha(M3.c.success, 0.14); onTone: M3.c.success; anchors.verticalCenter: parent.verticalCenter }
                        Icon { name: "expand_more"; size: 24; color: M3.dim; rotation: ver.unfolded ? 180 : 0; anchors.verticalCenter: parent.verticalCenter; Behavior on rotation { NumberAnimation { duration: M3.dMed; easing.type: Easing.OutCubic } } }
                    }
                    MouseArea { id: rowHit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: logBlock.openAt = ver.unfolded ? -1 : ver.index }
                }
                Unfold {
                    shown: ver.unfolded
                    Item { width: parent.width; height: detail.height + 24; Changes { id: detail; x: 74; y: 8; width: parent.width - 74; entry: ver.modelData } }
                }
            }
        }
    }

    Block {
        title: "登入資料"
        Pref { title: "密碼加密保存"; desc: Backend.encryptionStatus + "，只有這台電腦的這個 Windows 帳戶解得開"; icon: "enhanced_encryption"; Chip { text: "已啟用"; icon: "lock"; tone: M3.alpha(M3.c.success, 0.14); onTone: M3.c.success } }
        Pref { title: "Cookie 存在哪裡"; desc: "只放在你的個人資料夾，不會跟著程式一起被分享出去"; icon: "cookie"; Chip { text: "這台電腦"; icon: "folder"; tone: M3.alpha(M3.c.success, 0.14); onTone: M3.c.success } }
        Pref {
            title: "遮住信箱"; desc: "帳號列表和狀態列只顯示 @ 後面的部分，適合分享畫面的時候"; icon: "visibility_off"
            Toggle { checked: Backend.settings.maskSensitive === true; onToggled: (v) => Backend.updateSetting("maskSensitive", v) }
        }
        Pref {
            title: "自動鎖定"; desc: "一陣子沒動就把畫面鎖起來"; icon: "lock_clock"
            Toggle { checked: Backend.settings.autoLock === true; onToggled: (v) => Backend.updateSetting("autoLock", v) }
        }
        Unfold {
            shown: Backend.settings.autoLock === true
            Pref {
                title: "多久沒動就鎖"; icon: "timer"
                Slider { width: 260; from: 1; to: 60; step: 1; suffix: " 分鐘"; value: Backend.settings.lockMinutes || 15; onMoved: (v) => Backend.updateSetting("lockMinutes", Math.round(v)) }
            }
        }
    }

    Block {
        title: "你的資料"
        Pref {
            title: "資料夾"; desc: page.shortDir; icon: "folder"
            Btn { text: "複製路徑"; icon: "content_copy"; kind: "text"; small: true; onClicked: Backend.copyText(Backend.dataDir) }
            Btn { text: "打開"; icon: "folder_open"; kind: "outlined"; small: true; onClicked: Backend.openFolder() }
        }
        Pref {
            title: "匯出"; desc: "帳號、課程、報表和網路紀錄存成一個 JSON，或只備份設定"; icon: "download"
            Btn { text: "備份設定"; kind: "text"; small: true; onClicked: Backend.backupSettings() }
            Btn { text: "匯出所有資料"; kind: "outlined"; small: true; onClicked: Backend.exportData() }
        }
        Pref {
            title: "登入狀態"; desc: "重新檢查每個帳號的登入還能不能用，或全部清掉重來"; icon: "sync"
            Btn { text: "清除 Cookie"; kind: "text"; small: true; danger: true; onClicked: cookieDlg.open() }
            Btn { text: "重新檢查"; kind: "outlined"; small: true; onClicked: Backend.refresh() }
        }
        Pref {
            title: "暫存檔"; desc: "目前 " + Backend.cacheSize; icon: "cleaning_services"
            Btn { text: "清除暫存"; kind: "outlined"; small: true; onClicked: Backend.clearCache() }
        }
        Pref {
            title: "刪除全部資料"; desc: "帳號、課程、報表、設定和網路紀錄全部刪掉，沒辦法復原"; icon: "delete_forever"
            Btn { text: "刪除全部"; kind: "tonal"; small: true; danger: true; onClicked: wipeDlg.open() }
        }
    }

    Block {
        title: "連線"
        Pref { title: "只在需要時連線"; desc: "登入、開課程、更新報表和檢查更新時才會連到網路"; icon: "wifi_tethering"; Chip { text: "隨選連線" } }
        Pref { title: "使用統計"; desc: "這個程式不會收集或回傳你的使用狀況"; icon: "analytics"; Chip { text: "沒有收集" } }
        Pref {
            title: "使用系統代理"; desc: "沿用 Windows 的 Proxy 設定"; icon: "vpn_lock"
            Toggle { checked: Backend.settings.systemProxy === true; onToggled: (v) => Backend.updateSetting("systemProxy", v) }
        }
    }

    Text { x: 12; width: parent.width - 24; wrapMode: Text.WordWrap; text: "cool 學習工作台 v" + (Updater.current || "?") + "，用 C++ 與 Qt Quick 製作。介面字體修改自 Noto Sans TC，授權是 SIL OFL 1.1。"; color: M3.dim; font.pixelSize: M3.tLabel; lineHeight: 1.3 }

    Dialog {
        id: cookieDlg
        title: "清除所有 Cookie？"; icon: "cookie"; preferredWidth: 460
        subtitle: "清掉之後，" + Backend.accounts.length + " 個帳號都要重新登入。"
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: cookieDlg.close() }
            FillSpacer {}
            Btn { text: "清除"; icon: "cookie"; danger: true; onClicked: { Backend.clearCookies(); cookieDlg.close() } }
        }
    }
    Dialog {
        id: wipeDlg
        title: "刪除全部資料？"; icon: "delete_forever"; preferredWidth: 480
        subtitle: "會刪掉 " + Backend.accounts.length + " 個帳號、" + Backend.courses.length + " 個課程網址、所有報表、設定和網路紀錄，命令列版共用的那一份也會一起刪。你匯出過的檔案會留著。沒辦法復原。"
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: wipeDlg.close() }
            FillSpacer {}
            Btn { text: "全部刪除"; icon: "delete_forever"; danger: true; onClicked: { Backend.wipeAll(); wipeDlg.close() } }
        }
    }
}
