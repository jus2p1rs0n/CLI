import QtQuick
import QtQuick.Dialogs
import Cool 1.0
import "../components"

// 帳號：左邊清單、右邊詳細資料。新增表單平常收起來，按「連結新帳號」才展開
Page {
    id: root
    objectName: "pageScroll"
    signal navigate(int page)
    signal notify(string text)
    title: "帳號"
    note: savedCount > 0 ? savedCount + " 組密碼已用 Windows 加密保存" : ""

    property int filter: 0
    property bool adding: false
    property bool fromForm: false                    // 正在進行（或剛失敗）的登入是從表單送出的：進度顯示在表單裡，不是帳號詳細資料裡
    readonly property bool formOpen: adding || Backend.accounts.length === 0
    property int renameTarget: 0
    property int removeTarget: 0
    property int avatarTarget: 0
    readonly property var filterKeys: ["", "valid", "expired", "unknown"]
    readonly property string query: find.text.trim().toLowerCase()
    readonly property var shown: {
        var out = [], key = filterKeys[filter]
        for (var i = 0; i < Backend.accounts.length; i++) {
            var a = Backend.accounts[i]
            if (key !== "" && a.cookie !== key) continue
            if (query !== "" && a.name.toLowerCase().indexOf(query) < 0 && a.email.toLowerCase().indexOf(query) < 0) continue
            out.push(i)
        }
        return out
    }
    readonly property var acc: Backend.accounts.length > 0 ? Backend.accounts[Backend.selected] || null : null
    readonly property int savedCount: Backend.accounts.filter(function (a) { return a.saved }).length
    function countOf(k) { return Backend.accounts.filter(function (a) { return a.cookie === k }).length }
    function stateText(s) { return s === "valid" ? "登入有效" : s === "expired" ? "已過期" : "待檢查" }
    function stateColor(s) { return s === "valid" ? M3.c.success : s === "expired" ? M3.c.error : M3.c.warning }
    function pick(i) {
        if (i !== Backend.selected && !Backend.loginBusy) Backend.clearLoginStatus()      // 上一個帳號的登入結果不要留在這個帳號底下
        Backend.select(i)
    }
    function act(what) {
        if (what !== "add") return
        if (!Backend.loginBusy) { fromForm = false; Backend.clearLoginStatus() }
        adding = true; newEmail.forceInput()
    }
    function submit() {
        if (Backend.loginBusy) { root.notify("已有登入程序在執行，請稍候"); return }
        if (newEmail.text.indexOf("@") < 1) { root.notify("請填入完整的學校 Google 信箱"); newEmail.forceInput(); return }
        if (newPass.text === "") { root.notify("請輸入密碼"); newPass.forceInput(); return }
        fromForm = true
        Backend.addAccount(newEmail.text, newPass.text, newName.text, modeSeg.currentIndex === 0 ? "headed" : "headless")
    }
    Connections {
        target: Backend
        function onLoginChanged() {
            if (!root.fromForm || Backend.loginBusy || Backend.loginStatus === "") return
            newPass.text = ""
            if (Backend.loginStatus.indexOf("成功") < 0) { if (root.formOpen) newPass.forceInput(); return }   // 失敗：信箱留著，只要重打密碼
            newEmail.text = ""; newName.text = ""
            root.adding = false; root.fromForm = false; Qt.callLater(Backend.clearLoginStatus)      // 提示已經說過成功了
        }
    }

    // 登入進度：進行中轉圈，結束後說明成功或哪裡出錯
    component LoginState: Rectangle {
        readonly property bool bad: !Backend.loginBusy && Backend.loginStatus.indexOf("成功") < 0
        width: parent.width; height: words.height + 22; radius: 20
        color: bad ? M3.alpha(M3.c.error, 0.12) : M3.wash
        Icon {
            visible: Backend.loginBusy
            x: 14; anchors.verticalCenter: parent.verticalCenter; size: 20; name: "progress_activity"; color: M3.accent
            RotationAnimator on rotation { from: 0; to: 360; duration: 900; loops: Animation.Infinite; running: Backend.loginBusy }
        }
        Icon { visible: !Backend.loginBusy; x: 14; anchors.verticalCenter: parent.verticalCenter; size: 20; name: parent.bad ? "error" : "check_circle"; color: parent.bad ? M3.c.error : M3.accent }
        Text { id: words; x: 44; width: parent.width - 60; anchors.verticalCenter: parent.verticalCenter; text: Backend.loginStatus; color: M3.ink; font.pixelSize: M3.tLabel; wrapMode: Text.WordWrap; lineHeight: 1.25 }
    }
    function askRemove(i) {
        if (Backend.settings.confirmDestructive === false) Backend.removeAccount(i)
        else { removeTarget = i; removeDlg.open() }
    }

    actions: [
        Search { id: find; hint: "搜尋名稱或電子郵件" },
        Btn { text: root.adding ? "收起表單" : "連結新帳號"; icon: root.adding ? "expand_less" : "person_add"; kind: root.adding ? "tonal" : "filled"; onClicked: root.adding ? root.adding = false : root.act("add") }
    ]

    // ── 連結新帳號 ──
    Unfold {
        shown: root.formOpen
        Sheet {
            width: parent.width; height: form.height + 48
            Column {
                id: form
                x: 28; y: 24; width: parent.width - 56; spacing: 14
                Item {
                    width: parent.width; height: root.slim ? fields.height + 14 + tail.height : fields.height
                    Row {
                        id: fields
                        width: root.slim ? parent.width : parent.width - tail.width - 12; spacing: 12
                        readonly property real room: width - 24
                        enabled: !(root.fromForm && Backend.loginBusy); opacity: enabled ? 1 : 0.55
                        Field { id: newEmail; width: fields.room * 0.42; label: "Cool English 帳號"; hint: "你的學校 Google 信箱"; onAccepted: newPass.forceInput() }
                        Field { id: newPass; width: fields.room * 0.31; label: "密碼"; password: true; onAccepted: newName.forceInput() }
                        Field { id: newName; width: fields.room * 0.27; label: "顯示名稱"; hint: "可以不填"; onAccepted: root.submit() }
                    }
                    Row {
                        id: tail
                        anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.bottomMargin: 1; spacing: 12
                        Seg { id: modeSeg; model: ["有頭", "無頭"]; currentIndex: Backend.settings.defaultLoginMode === "headless" ? 1 : 0; onPicked: (i) => currentIndex = i }
                        Btn { text: root.fromForm && Backend.loginBusy ? "登入中" : "登入並連結"; icon: "login"; enabled: !Backend.loginBusy; onClicked: root.submit() }
                    }
                }
                Text {
                    width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.35
                    text: "有頭會顯示瀏覽器，遇到兩步驟驗證、通行密鑰或圖形驗證時用這個。無頭在背景登入，碰到驗證會自動改成顯示瀏覽器。登入成功後才會保存，命令列版也會看到同一個帳號。"
                    color: M3.dim; font.pixelSize: M3.tLabel
                }
                LoginState { visible: root.fromForm && Backend.loginStatus !== "" }
            }
        }
    }

    Item {
        width: parent.width; height: 42
        visible: Backend.accounts.length > 0
        Seg {
            model: ["全部 " + Backend.accounts.length, "有效 " + root.countOf("valid"), "過期 " + root.countOf("expired"), "待檢查 " + root.countOf("unknown")]
            currentIndex: root.filter
            onPicked: (i) => root.filter = i
        }
        Btn { anchors.right: parent.right; text: "全部移除"; icon: "delete_sweep"; kind: "text"; danger: true; onClicked: clearDlg.open() }
    }

    Item {
        id: body
        visible: Backend.accounts.length > 0
        width: parent.width; height: root.slim ? list.height + M3.gapLg + detail.height : Math.max(list.height, detail.height)

        // ── 清單 ──
        Sheet {
            id: list
            width: root.slim ? parent.width : parent.width - detail.width - M3.gapLg
            height: root.shown.length > 0 ? rows.height + 16 : 260
            Column {
                id: rows
                x: 8; y: 8; width: parent.width - 16; spacing: 2
                Repeater {
                    model: root.shown
                    delegate: Rectangle {
                        id: row
                        required property var modelData
                        readonly property var a: Backend.accounts[modelData] || ({ name: "", email: "", cookie: "", avatar: "", expires: "", last: "" })
                        readonly property bool on: Backend.selected === modelData
                        width: rows.width; height: 70; radius: M3.inner(M3.rXl, 8)
                        color: on ? M3.wash : hit.containsMouse ? M3.well : "transparent"
                        Behavior on color { ColorAnimation { duration: M3.dShort } }
                        MouseArea { id: hit; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.pick(row.modelData) }
                        AvatarView { x: 13; width: 44; height: 44; radius: 22; anchors.verticalCenter: parent.verticalCenter; source: row.a.avatar; name: row.a.name; tint: M3.c.primaryContainer; onTint: M3.c.onPrimaryContainer }
                        Column {
                            x: 70; width: row.width * 0.40 - 74; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                            Text { width: parent.width; elide: Text.ElideRight; text: row.a.name; color: M3.ink; font.pixelSize: M3.tBody + 1; font.weight: Font.Bold }
                            Text { width: parent.width; elide: Text.ElideRight; text: M3.mail(row.a.email); color: M3.dim; font.pixelSize: M3.tMicro }
                        }
                        Row {
                            x: row.width * 0.40; anchors.verticalCenter: parent.verticalCenter; spacing: 7
                            Rectangle { width: 9; height: 9; radius: 5; anchors.verticalCenter: parent.verticalCenter; color: root.stateColor(row.a.cookie) }
                            Text { text: root.stateText(row.a.cookie); color: root.stateColor(row.a.cookie); font.pixelSize: M3.tLabel; anchors.verticalCenter: parent.verticalCenter }
                        }
                        Column {
                            x: row.width * 0.55; width: btns.x - x - 8; anchors.verticalCenter: parent.verticalCenter; spacing: 2
                            Text { width: parent.width; elide: Text.ElideRight; text: /^\d/.test(row.a.expires) ? "到期 " + row.a.expires : row.a.expires || "沒有到期資料"; color: M3.ink; font.pixelSize: M3.tMicro }
                            Text { width: parent.width; elide: Text.ElideRight; text: row.a.last !== "" ? "上次登入 " + row.a.last : "還沒登入過"; color: M3.dim; font.pixelSize: M3.tMicro }
                        }
                        Row {
                            id: btns
                            anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter; spacing: 0
                            IconBtn { icon: "sync"; tip: "檢查登入還有沒有效"; size: 38; iconSize: 19; onClicked: Backend.checkCookie(row.modelData) }
                            IconBtn { icon: "edit"; tip: "重新命名"; size: 38; iconSize: 19; onClicked: { root.renameTarget = row.modelData; renameField.text = row.a.name; renameDlg.open(); renameField.forceInput() } }
                            IconBtn { icon: "delete"; tip: "移除帳號"; size: 38; iconSize: 19; danger: true; onClicked: root.askRemove(row.modelData) }
                        }
                    }
                }
            }
            EmptyState {
                visible: root.shown.length === 0
                anchors.verticalCenter: parent.verticalCenter
                title: "沒有符合的帳號"; desc: "換個關鍵字，或清除篩選條件。"; actionText: "清除篩選"
                onAction: { find.clear(); root.filter = 0 }
            }
        }

        // ── 詳細資料：清單很長時會跟著捲動 ──
        Sheet {
            id: detail
            readonly property real over: root.contentY + M3.top - (root.contentHeight - body.height)
            anchors.right: parent.right
            y: root.slim ? list.height + M3.gapLg : Math.max(0, Math.min(body.height - height, over))
            width: root.slim ? parent.width : 388; height: info.height + 48
            Column {
                id: info
                visible: root.acc !== null
                x: 24; y: 24; width: parent.width - 48; spacing: 14

                Item {
                    width: parent.width; height: 76
                    AvatarView { width: 76; height: 76; radius: 38; source: root.acc ? root.acc.avatar : ""; name: root.acc ? root.acc.name : ""; tint: M3.c.primaryContainer; onTint: M3.c.onPrimaryContainer }
                    Column {
                        x: 92; width: parent.width - 92; anchors.verticalCenter: parent.verticalCenter; spacing: 4
                        Text { width: parent.width; elide: Text.ElideRight; text: root.acc ? root.acc.name : ""; color: M3.ink; font.pixelSize: M3.tTitle; font.weight: Font.Bold }
                        Text { width: parent.width; elide: Text.ElideMiddle; text: root.acc ? M3.mail(root.acc.email) : ""; color: M3.dim; font.pixelSize: M3.tLabel }
                        Row {
                            spacing: 6
                            readonly property string st: root.acc ? root.acc.cookie : ""
                            Rectangle { width: 9; height: 9; radius: 5; anchors.verticalCenter: parent.verticalCenter; color: root.stateColor(parent.st) }
                            Text { text: root.stateText(parent.st); color: root.stateColor(parent.st); font.pixelSize: M3.tLabel }
                        }
                    }
                }

                Column {
                    width: parent.width; spacing: 8
                    Row {
                        id: two
                        width: parent.width; spacing: 8
                        Btn { width: (two.width - 8) / 2; text: "無頭登入"; icon: "login"; enabled: !Backend.loginBusy; onClicked: Backend.loginAccount(Backend.selected, "headless") }
                        Btn { width: (two.width - 8) / 2; text: "有頭登入"; icon: "open_in_new"; kind: "tonal"; enabled: !Backend.loginBusy; onClicked: Backend.loginAccount(Backend.selected, "headed") }
                    }
                    Btn { width: parent.width; text: "檢查 Cookie"; icon: "sync"; kind: "outlined"; onClicked: Backend.checkCookie(Backend.selected) }
                }
                LoginState { visible: Backend.loginStatus !== "" && !(root.fromForm && root.formOpen) }
                Text {
                    visible: root.acc !== null && !root.acc.saved
                    width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.35
                    text: "這個帳號還沒保存密碼。按「連結新帳號」輸入同一個信箱和密碼，就會更新並登入。"
                    color: M3.dim; font.pixelSize: M3.tLabel
                }

                Rectangle {
                    width: parent.width; height: meta.height + 20; radius: M3.inner(M3.rXl, 12); color: M3.well
                    Column {
                        id: meta
                        x: 16; y: 10; width: parent.width - 32
                        Repeater {
                            model: root.acc ? [
                                { k: "到期時間", v: root.acc.expires || "沒有資料" }, { k: "取得時間", v: root.acc.obtained || "沒有資料" },
                                { k: "最後登入", v: root.acc.last || "沒有資料" }, { k: "密碼", v: root.acc.saved ? "已加密保存" : "沒有保存" },
                                { k: "登入方式", v: root.acc.mode === "headed" ? "有頭" : root.acc.mode === "headless" ? "無頭" : "沒有資料" }, { k: "Cookie 位置", v: "cookies 資料夾" }
                            ] : []
                            delegate: Item {
                                required property var modelData
                                width: meta.width; height: 28
                                Text { anchors.verticalCenter: parent.verticalCenter; text: parent.modelData.k; color: M3.dim; font.pixelSize: M3.tLabel }
                                Text { anchors.right: parent.right; width: parent.width - 100; horizontalAlignment: Text.AlignRight; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideMiddle; text: parent.modelData.v; color: M3.ink; font.pixelSize: M3.tLabel; font.weight: Font.Bold }
                            }
                        }
                    }
                }

                Column {
                    width: parent.width; spacing: 8
                    Flow {
                        width: parent.width; spacing: 6
                        Btn {
                            text: "取得 Google 頭像"; icon: "account_circle"; kind: "tonal"; small: true; enabled: !Backend.loginBusy
                            // 有保存密碼就直接重新登入；沒有就先請使用者輸入一次（登入成功後才會保存）
                            onClicked: { if (root.acc !== null && root.acc.saved) Backend.refreshAvatar(Backend.selected); else { avPw.text = ""; avPwDlg.open(); avPw.forceInput() } }
                        }
                        Btn { text: "選擇圖片"; icon: "image"; kind: "outlined"; small: true; onClicked: { if (root.acc === null) return; root.avatarTarget = Backend.selected; avatarDlg.open() } }
                        Btn { visible: root.acc !== null && root.acc.avatar !== ""; text: "移除頭像"; icon: "hide_image"; kind: "text"; small: true; danger: true; onClicked: Backend.clearAvatar(Backend.selected) }
                        Btn { text: "開啟資料夾"; icon: "folder_open"; kind: "outlined"; small: true; onClicked: Backend.openFolder() }
                        Btn { text: "移除帳號"; icon: "delete"; kind: "text"; small: true; danger: true; onClicked: root.askRemove(Backend.selected) }
                    }
                    Text {
                        visible: root.acc !== null && root.acc.avatar === ""
                        width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.35
                        text: "登入成功時會順便抓 Google 頭像。想補抓就按「取得 Google 頭像」，會用保存的密碼再登入一次；也可以自己選一張圖片。"
                        color: M3.dim; font.pixelSize: M3.tMicro
                    }
                }
            }
        }
    }

    Text {
        x: 8; width: parent.width - 16; wrapMode: Text.WordWrap
        text: "帳號、Cookie 和密碼都用 Windows 加密存在這台電腦，和終端機裡的帳號清單同步；在這裡移除帳號，命令列版也會一起移除。"
        color: M3.dim; font.pixelSize: M3.tLabel
    }

    // ── 對話框 ──
    FileDialog {
        id: avatarDlg
        title: "選擇大頭貼圖片"
        nameFilters: ["圖片 (*.png *.jpg *.jpeg *.webp *.gif)"]
        onAccepted: Backend.setAvatarFromFile(root.avatarTarget, selectedFile)
    }
    Dialog {
        id: avPwDlg
        title: "登入以取得 Google 頭像"; icon: "account_circle"
        subtitle: root.acc ? M3.mail(root.acc.email) + " 還沒有保存密碼。頭像只能在登入 Google 的當下取得；密碼只用在這次登入，成功後才會加密保存。" : ""
        function run() {
            if (avPw.text === "" || root.acc === null) return
            Backend.startLogin(root.acc.email, avPw.text, root.acc.name, "headless")
            avPw.text = ""; avPwDlg.close()
        }
        Field { id: avPw; label: "Google 密碼"; password: true; onAccepted: avPwDlg.run() }
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: avPwDlg.close() }
            FillSpacer {}
            Btn { text: "登入並取得頭像"; icon: "login"; onClicked: avPwDlg.run() }
        }
    }
    Dialog {
        id: clearDlg
        title: "移除全部帳號？"; icon: "delete_forever"; preferredWidth: 500
        subtitle: "會清空這台電腦上的帳號清單和登入 Cookie，命令列版也會看到空的清單。這個動作沒辦法復原。"
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: clearDlg.close() }
            FillSpacer {}
            Btn { text: "全部移除"; icon: "delete_sweep"; danger: true; onClicked: { Backend.removeAllAccounts(); clearDlg.close() } }
        }
    }
    Dialog {
        id: renameDlg
        title: "重新命名帳號"; icon: "edit"; preferredWidth: 460
        subtitle: "只改這台電腦上顯示的名稱，不影響 Cool English 帳號。"
        function run() { Backend.renameAccount(root.renameTarget, renameField.text); renameDlg.close() }
        Field { id: renameField; label: "顯示名稱"; onAccepted: renameDlg.run() }
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: renameDlg.close() }
            FillSpacer {}
            Btn { text: "儲存"; icon: "check"; onClicked: renameDlg.run() }
        }
    }
    Dialog {
        id: removeDlg
        title: "移除帳號？"; icon: "delete_forever"; preferredWidth: 460
        subtitle: (Backend.accounts[root.removeTarget] ? "「" + Backend.accounts[root.removeTarget].name + "」" : "這個帳號") + "會從清單移除，登入 Cookie 也會刪掉。這個動作沒辦法復原。"
        Row {
            width: parent.width; spacing: 8
            Btn { text: "取消"; kind: "text"; onClicked: removeDlg.close() }
            FillSpacer {}
            Btn { text: "移除帳號"; icon: "delete"; danger: true; onClicked: { Backend.removeAccount(root.removeTarget); removeDlg.close() } }
        }
    }
}
