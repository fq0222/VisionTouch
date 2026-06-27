import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import VisionTouch.ScreenCast
import VisionTouch.Script

ApplicationWindow {
    id: window

    width: 1180
    height: 760
    minimumWidth: 960
    minimumHeight: 640
    visible: true
    title: qsTr("VisionTouch 投屏控制")
    color: "#f6f7fb"
    readonly property int compactControlHeight: 22
    readonly property int compactControlFontSize: 11
    readonly property int compactHorizontalSpacing: 6
    readonly property int compactVerticalSpacing: 4
    property bool applyingPhoneConfig: false
    property int currentPhoneIndex: 0

    ScreenCastController {
        id: screenCastController

        onActiveSerialChanged: window.syncPhoneConnections()
        onConnectedSerialsChanged: window.syncPhoneConnections()
    }

    GameScriptController {
        id: gameScriptController
    }

    ListModel {
        id: phoneConfigModel

        ListElement {
            title: "手机 1"
            selectedSerial: ""
            activeSerial: ""
            maxSize: 1080
            bitRate: 16000000
            wifiIp: ""
            wifiPort: "5555"
        }
        ListElement {
            title: "手机 2"
            selectedSerial: ""
            activeSerial: ""
            maxSize: 1080
            bitRate: 16000000
            wifiIp: ""
            wifiPort: "5555"
        }
        ListElement {
            title: "手机 3"
            selectedSerial: ""
            activeSerial: ""
            maxSize: 1080
            bitRate: 16000000
            wifiIp: ""
            wifiPort: "5555"
        }
        ListElement {
            title: "手机 4"
            selectedSerial: ""
            activeSerial: ""
            maxSize: 1080
            bitRate: 16000000
            wifiIp: ""
            wifiPort: "5555"
        }
        ListElement {
            title: "手机 5"
            selectedSerial: ""
            activeSerial: ""
            maxSize: 1080
            bitRate: 16000000
            wifiIp: ""
            wifiPort: "5555"
        }
    }

    /**
     * @brief 判断配置索引是否位于 5 个手机槽内。
     * @param index 待检查的配置索引。
     * @returns true 表示可以安全读写 phoneConfigModel。
     */
    function isValidPhoneIndex(index) {
        return index >= 0 && index < phoneConfigModel.count
    }

    /**
     * @brief 将当前控制器状态保存到正在编辑的手机配置。
     *
     * 切换 tab 前先落盘当前输入，避免用户在多个手机之间切换时丢失 WiFi 地址、
     * 码率或分辨率。运行日志不在这里保存，始终由同一个 ScreenCastController 共享。
     */
    function syncCurrentConfigFromController() {
        if (!isValidPhoneIndex(window.currentPhoneIndex)) {
            return
        }

        const config = phoneConfigModel.get(window.currentPhoneIndex)
        const selectedSerial = screenCastController.selectedSerial
        const activeSerial = screenCastController.connectedSerials.indexOf(selectedSerial) >= 0
                             ? selectedSerial
                             : ""

        phoneConfigModel.setProperty(window.currentPhoneIndex, "selectedSerial", selectedSerial)
        phoneConfigModel.setProperty(window.currentPhoneIndex, "activeSerial", activeSerial)
        phoneConfigModel.setProperty(window.currentPhoneIndex, "maxSize", screenCastController.maxSize)
        phoneConfigModel.setProperty(window.currentPhoneIndex, "bitRate", screenCastController.bitRate)
        phoneConfigModel.setProperty(window.currentPhoneIndex, "wifiIp", screenCastController.wifiIp)
        phoneConfigModel.setProperty(window.currentPhoneIndex, "wifiPort", screenCastController.wifiPort)
    }

    /**
     * @brief 更新当前手机配置中的单个字段。
     * @param role phoneConfigModel 中的字段名。
     * @param value 需要保存的字段值。
     */
    function updateCurrentConfigProperty(role, value) {
        if (window.applyingPhoneConfig || !isValidPhoneIndex(window.currentPhoneIndex)) {
            return
        }

        phoneConfigModel.setProperty(window.currentPhoneIndex, role, value)
    }

    /**
     * @brief 按设备序列号同步五个手机槽位的连接和脚本绑定。
     *
     * 设备连接回调可能晚于 tab 切换，因此不能把回调结果直接写入 currentPhoneIndex；
     * 必须使用每个槽位保存的 selectedSerial 与 connectedSerials 做稳定匹配。
     */
    function syncPhoneConnections() {
        for (let index = 0; index < phoneConfigModel.count; ++index) {
            const config = phoneConfigModel.get(index)
            const serial = screenCastController.connectedSerials.indexOf(config.selectedSerial) >= 0
                           ? config.selectedSerial
                           : ""
            phoneConfigModel.setProperty(index, "activeSerial", serial)
            gameScriptController.setDeviceSerial(index + 1, serial)
        }

        if (isValidPhoneIndex(window.currentPhoneIndex)) {
            castView.serial = phoneConfigModel.get(window.currentPhoneIndex).activeSerial
        }
    }

    /**
     * @brief 查找 ComboBox 中匹配文本的索引。
     * @param combo 待查找的下拉框。
     * @param text 目标文本。
     * @returns 匹配索引；未找到时返回 -1。
     */
    function comboIndexOfText(combo, text) {
        for (let index = 0; index < combo.count; ++index) {
            if (combo.textAt(index) === text) {
                return index
            }
        }

        return -1
    }

    /**
     * @brief 将设备下拉框移动到当前配置保存的序列号。
     *
     * 设备列表来自 ADB 刷新，可能晚于 tab 初始化；未找到时不强行覆盖配置，
     * 避免用户保存的 WiFi ADB 地址被临时 USB 列表清空。
     */
    function reconcileDeviceComboForCurrentConfig() {
        if (!isValidPhoneIndex(window.currentPhoneIndex)) {
            return
        }

        const serial = phoneConfigModel.get(window.currentPhoneIndex).selectedSerial
        const foundIndex = comboIndexOfText(deviceCombo, serial)
        if (foundIndex >= 0) {
            deviceCombo.currentIndex = foundIndex
        } else if (deviceCombo.count > 0 && serial.length === 0) {
            deviceCombo.currentIndex = 0
            screenCastController.selectedSerial = deviceCombo.currentText
            phoneConfigModel.setProperty(window.currentPhoneIndex, "selectedSerial", deviceCombo.currentText)
        }
    }

    /**
     * @brief 按指定字段值移动参数下拉框。
     * @param combo 待更新的 ComboBox。
     * @param value 目标 valueRole 值。
     */
    function setComboIndexByValue(combo, value) {
        const foundIndex = combo.indexOfValue(value)
        if (foundIndex >= 0) {
            combo.currentIndex = foundIndex
        }
    }

    /**
     * @brief 把指定手机配置应用到共享投屏控制器。
     * @param index 手机配置索引。
     *
     * 页面当前只渲染一个 ScreenCastItem，因此 tab 切换只切换控制器参数和后续操作目标；
     * 真正多路投屏接入后，可继续用 activeSerial 字段决定左上画面显示哪一路。
     */
    function applyPhoneConfig(index) {
        if (!isValidPhoneIndex(index)) {
            return
        }

        const config = phoneConfigModel.get(index)
        window.applyingPhoneConfig = true
        screenCastController.selectedSerial = config.selectedSerial
        screenCastController.maxSize = config.maxSize
        screenCastController.bitRate = config.bitRate
        screenCastController.wifiIp = config.wifiIp
        screenCastController.wifiPort = config.wifiPort
        setComboIndexByValue(resolutionCombo, config.maxSize)
        setComboIndexByValue(bitRateCombo, config.bitRate)
        reconcileDeviceComboForCurrentConfig()
        castView.serial = config.activeSerial
        window.applyingPhoneConfig = false
    }

    /**
     * @brief 切换当前编辑的手机配置。
     * @param index 新的配置索引。
     */
    function switchPhoneConfig(index) {
        if (!isValidPhoneIndex(index) || index === window.currentPhoneIndex) {
            return
        }

        syncCurrentConfigFromController()
        window.currentPhoneIndex = index
        applyPhoneConfig(index)
    }

    component CompactButton: Button {
        id: compactButton

        Layout.minimumHeight: window.compactControlHeight
        Layout.preferredHeight: window.compactControlHeight
        Layout.maximumHeight: window.compactControlHeight
        implicitHeight: window.compactControlHeight
        leftPadding: 8
        rightPadding: 8
        topPadding: 0
        bottomPadding: 0
        font.pixelSize: window.compactControlFontSize

        contentItem: Text {
            text: compactButton.text
            color: compactButton.enabled ? "#111827" : "#9ca3af"
            font: compactButton.font
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }

        background: Rectangle {
            implicitHeight: window.compactControlHeight
            radius: 2
            color: compactButton.down ? "#e5e7eb" : compactButton.hovered ? "#f9fafb" : "#ffffff"
            border.color: compactButton.activeFocus ? "#2563eb" : "#bfc5cf"
        }
    }

    component CompactTextField: TextField {
        id: compactTextField

        Layout.minimumHeight: window.compactControlHeight
        Layout.preferredHeight: window.compactControlHeight
        Layout.maximumHeight: window.compactControlHeight
        implicitHeight: window.compactControlHeight
        leftPadding: 5
        rightPadding: 5
        topPadding: 0
        bottomPadding: 0
        verticalAlignment: TextInput.AlignVCenter
        font.pixelSize: window.compactControlFontSize
        color: "#111827"
        placeholderTextColor: "#6b7280"

        background: Rectangle {
            implicitHeight: window.compactControlHeight
            radius: 1
            color: "#ffffff"
            border.color: compactTextField.activeFocus ? "#2563eb" : "#aeb4bf"
        }
    }

    component CompactComboBox: ComboBox {
        id: compactComboBox

        Layout.minimumHeight: window.compactControlHeight
        Layout.preferredHeight: window.compactControlHeight
        Layout.maximumHeight: window.compactControlHeight
        implicitHeight: window.compactControlHeight
        leftPadding: 5
        rightPadding: 18
        topPadding: 0
        bottomPadding: 0
        font.pixelSize: window.compactControlFontSize

        contentItem: Text {
            leftPadding: compactComboBox.leftPadding
            rightPadding: compactComboBox.rightPadding
            text: compactComboBox.displayText
            color: compactComboBox.enabled ? "#111827" : "#9ca3af"
            font: compactComboBox.font
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }

        indicator: Text {
            x: compactComboBox.width - width - 5
            y: 0
            width: 12
            height: compactComboBox.height
            text: "▾"
            color: "#374151"
            font.pixelSize: 10
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }

        background: Rectangle {
            implicitHeight: window.compactControlHeight
            radius: 1
            color: "#ffffff"
            border.color: compactComboBox.activeFocus ? "#2563eb" : "#aeb4bf"
        }
    }

    GridLayout {
        anchors.fill: parent
        anchors.margins: 18
        columns: 2
        rows: 2
        columnSpacing: 14
        rowSpacing: 14

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.row: 0
            Layout.column: 0
            radius: 8
            color: "#111827"
            border.color: "#1f2937"
            clip: true

            ScreenCastItem {
                id: castView

                anchors.fill: parent
                anchors.margins: 10

                onControlLogRequested: message => screenCastController.appendUiLog(message)

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                    hoverEnabled: true
                    preventStealing: true

                    onPressed: mouse => {
                        if (mouse.button === Qt.RightButton) {
                            mouse.accepted = true
                            castOrientationMenu.popup(mouse.x, mouse.y)
                            return
                        }

                        castView.handlePointerEvent(0, mouse.x, mouse.y, mouse.button, mouse.buttons, mouse.modifiers)
                    }

                    onPositionChanged: mouse => {
                        // 悬停移动不代表触控输入，避免未投屏时划过画面区域产生误导日志。
                        if (mouse.buttons === Qt.NoButton) {
                            return
                        }

                        if ((mouse.buttons & Qt.RightButton) !== 0) {
                            mouse.accepted = true
                            return
                        }

                        castView.handlePointerEvent(1, mouse.x, mouse.y, mouse.button, mouse.buttons, mouse.modifiers)
                    }

                    onReleased: mouse => {
                        if (mouse.button === Qt.RightButton) {
                            mouse.accepted = true
                            return
                        }

                        castView.handlePointerEvent(2, mouse.x, mouse.y, mouse.button, mouse.buttons, mouse.modifiers)
                    }
                }

                Menu {
                    id: castOrientationMenu

                    MenuItem {
                        text: qsTr("竖屏")
                        checkable: true
                        checked: screenCastController.captureOrientation === 0
                        onTriggered: screenCastController.setPortraitOrientation()
                    }

                    MenuItem {
                        text: qsTr("横屏")
                        checkable: true
                        checked: screenCastController.captureOrientation === 270
                        onTriggered: screenCastController.setLandscapeOrientation()
                    }
                }
            }

            Label {
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.margins: 14
                padding: 6
                text: phoneConfigModel.get(window.currentPhoneIndex).activeSerial.length > 0
                      ? qsTr("投屏中：%1").arg(phoneConfigModel.get(window.currentPhoneIndex).activeSerial)
                      : qsTr("左上：投屏画面")
                color: "#e5e7eb"
                background: Rectangle {
                    color: "#66000000"
                    radius: 6
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.row: 0
            Layout.column: 1
            radius: 8
            color: "#ffffff"
            border.color: "#d9dee8"

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: window.compactVerticalSpacing

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    Label {
                        text: qsTr("投屏设置")
                        color: "#111827"
                        font.pixelSize: 20
                        font.bold: true
                        Layout.alignment: Qt.AlignVCenter
                    }

                    TabBar {
                        id: phoneConfigTabs

                        Layout.fillWidth: true
                        Layout.preferredHeight: 30
                        currentIndex: window.currentPhoneIndex

                        onCurrentIndexChanged: window.switchPhoneConfig(currentIndex)

                        Repeater {
                            model: phoneConfigModel

                            TabButton {
                                text: title
                                implicitHeight: 28
                                font.pixelSize: 11
                                leftPadding: 8
                                rightPadding: 8
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: window.compactHorizontalSpacing

                    CompactComboBox {
                        id: deviceCombo

                        Layout.fillWidth: true
                        model: screenCastController.devices
                        onActivated: {
                            screenCastController.selectedSerial = currentText
                            updateCurrentConfigProperty("selectedSerial", currentText)
                        }

                        Connections {
                            target: screenCastController
                            function onDevicesChanged() {
                                reconcileDeviceComboForCurrentConfig()
                            }

                            function onSelectedSerialChanged() {
                                reconcileDeviceComboForCurrentConfig()
                                updateCurrentConfigProperty("selectedSerial", screenCastController.selectedSerial)
                            }
                        }
                    }

                    CompactButton {
                        text: qsTr("刷新设备")
                        onClicked: screenCastController.refreshDevices()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: window.compactHorizontalSpacing

                    CompactComboBox {
                        id: resolutionCombo

                        Layout.fillWidth: true
                        textRole: "label"
                        valueRole: "value"
                        model: [
                            { label: qsTr("640p"), value: 640 },
                            { label: qsTr("720p"), value: 720 },
                            { label: qsTr("1080p"), value: 1080 },
                            { label: qsTr("1280p"), value: 1280 },
                            { label: qsTr("原始分辨率"), value: 0 }
                        ]
                        currentIndex: 2
                        onActivated: {
                            screenCastController.maxSize = currentValue
                            updateCurrentConfigProperty("maxSize", currentValue)
                        }
                    }

                    CompactComboBox {
                        id: bitRateCombo

                        Layout.preferredWidth: 92
                        textRole: "label"
                        valueRole: "value"
                        model: [
                            { label: qsTr("8 Mbps"), value: 8000000 },
                            { label: qsTr("16 Mbps"), value: 16000000 },
                            { label: qsTr("24 Mbps"), value: 24000000 },
                            { label: qsTr("32 Mbps"), value: 32000000 }
                        ]
                        currentIndex: 1
                        onActivated: {
                            screenCastController.bitRate = currentValue
                            updateCurrentConfigProperty("bitRate", currentValue)
                        }
                    }

                    CompactButton {
                        text: qsTr("USB 连接")
                        onClicked: screenCastController.connectUsb()
                    }

                    CompactButton {
                        text: qsTr("停止")
                        onClicked: screenCastController.stopMirror()
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    height: 1
                    color: "#e5e7eb"
                }

                Label {
                    text: qsTr("WiFi 连接")
                    color: "#374151"
                    font.pixelSize: 13
                    font.bold: true
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: window.compactHorizontalSpacing

                    CompactTextField {
                        Layout.fillWidth: true
                        text: screenCastController.wifiIp
                        placeholderText: qsTr("设备 IP")
                        selectByMouse: true
                        onEditingFinished: {
                            screenCastController.wifiIp = text
                            updateCurrentConfigProperty("wifiIp", screenCastController.wifiIp)
                        }
                    }

                    CompactTextField {
                        Layout.preferredWidth: 96
                        text: screenCastController.wifiPort
                        placeholderText: qsTr("端口")
                        selectByMouse: true
                        inputMethodHints: Qt.ImhDigitsOnly
                        onEditingFinished: {
                            screenCastController.wifiPort = text
                            updateCurrentConfigProperty("wifiPort", screenCastController.wifiPort)
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: window.compactHorizontalSpacing

                    CompactButton {
                        Layout.fillWidth: true
                        text: qsTr("获取 IP")
                        onClicked: screenCastController.getWifiIp()
                    }

                    CompactButton {
                        Layout.fillWidth: true
                        text: qsTr("开启 adbd")
                        onClicked: screenCastController.startAdbd()
                    }

                    CompactButton {
                        Layout.fillWidth: true
                        text: qsTr("WiFi 连接")
                        onClicked: screenCastController.connectWifi()
                    }
                }

                Label {
                    text: qsTr("运行日志")
                    color: "#374151"
                    font.pixelSize: 13
                    font.bold: true
                }

                ScrollView {
                    id: logScrollView

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true

                    function scrollToEnd() {
                        Qt.callLater(function() {
                            if (logScrollView.contentItem && logScrollView.contentItem.contentHeight !== undefined) {
                                logScrollView.contentItem.contentY = Math.max(
                                    0,
                                    logScrollView.contentItem.contentHeight - logScrollView.contentItem.height
                                )
                            }
                        })
                    }

                    TextArea {
                        id: logTextArea

                        readOnly: true
                        selectByMouse: true
                        persistentSelection: true
                        text: screenCastController.logText
                        color: "#111827"
                        wrapMode: TextArea.Wrap
                        font.pixelSize: 13
                        background: Rectangle {
                            color: "#f9fafb"
                            border.color: "#e5e7eb"
                            radius: 6
                        }

                        onTextChanged: {
                            cursorPosition = length
                            logScrollView.scrollToEnd()
                        }

                        TapHandler {
                            acceptedButtons: Qt.RightButton
                            onTapped: logContextMenu.popup()
                        }

                        Menu {
                            id: logContextMenu

                            MenuItem {
                                text: qsTr("复制")
                                enabled: logTextArea.selectedText.length > 0
                                onTriggered: logTextArea.copy()
                            }
                        }
                    }
                }
            }
        }

        Rectangle {
            id: reservedPanelLeft

            objectName: "reservedPanel"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.row: 1
            Layout.column: 0
            radius: 8
            color: "#ffffff"
            border.color: "#e5e7eb"

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: window.compactVerticalSpacing

                Label {
                    Layout.fillWidth: true
                    text: qsTr("脚本控制")
                    color: "#111827"
                    font.pixelSize: 20
                    font.bold: true
                    elide: Text.ElideRight
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: window.compactHorizontalSpacing

                    CompactComboBox {
                        id: taskPlanCombo

                        Layout.fillWidth: true
                        model: gameScriptController.taskOptions
                        textRole: "displayName"
                        currentIndex: gameScriptController.selectedTaskIndex
                        onActivated: gameScriptController.selectedTaskIndex = currentIndex
                    }

                    ToolButton {
                        Layout.minimumWidth: window.compactControlHeight
                        Layout.preferredWidth: window.compactControlHeight
                        Layout.maximumWidth: window.compactControlHeight
                        Layout.minimumHeight: window.compactControlHeight
                        Layout.preferredHeight: window.compactControlHeight
                        Layout.maximumHeight: window.compactControlHeight
                        text: "\u21bb"
                        font.pixelSize: 15
                        Accessible.name: qsTr("刷新任务列表")
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("刷新任务列表")
                        onClicked: gameScriptController.refreshTaskOptions()
                    }
                }

                GridLayout {
                    Layout.fillWidth: true
                    columns: 4
                    columnSpacing: window.compactHorizontalSpacing
                    rowSpacing: window.compactVerticalSpacing

                    CompactButton {
                        Layout.fillWidth: true
                        text: qsTr("加载任务")
                        enabled: gameScriptController.selectedTaskIndex >= 0
                        onClicked: gameScriptController.loadSelectedTask()
                    }

                    CompactButton {
                        Layout.fillWidth: true
                        text: qsTr("启动")
                        enabled: gameScriptController.taskLoaded
                        onClicked: gameScriptController.start()
                    }

                    CompactButton {
                        Layout.fillWidth: true
                        text: qsTr("暂停")
                        enabled: gameScriptController.taskLoaded
                        onClicked: gameScriptController.pause()
                    }

                    CompactButton {
                        Layout.fillWidth: true
                        text: qsTr("停止")
                        enabled: gameScriptController.taskLoaded
                        onClicked: gameScriptController.stop()
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("当前任务：%1").arg(
                              gameScriptController.currentTaskName.length > 0
                              ? gameScriptController.currentTaskName
                              : qsTr("未加载"))
                    color: "#111827"
                    font.pixelSize: 13
                    font.bold: true
                    elide: Text.ElideRight
                }

                Label {
                    Layout.fillWidth: true
                    text: gameScriptController.selectedTaskSummary
                    color: "#4b5563"
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }

                Label {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    text: gameScriptController.statusText
                    color: "#374151"
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                    verticalAlignment: Text.AlignTop
                }
            }
        }

        Rectangle {
            id: reservedPanelRight

            objectName: "reservedPanel"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.row: 1
            Layout.column: 1
            radius: 8
            color: "#ffffff"
            border.color: "#e5e7eb"

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 14
                spacing: window.compactVerticalSpacing

                Label {
                    Layout.fillWidth: true
                    text: qsTr("角色状态")
                    color: "#111827"
                    font.pixelSize: 20
                    font.bold: true
                    elide: Text.ElideRight
                }

                TextArea {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 112
                    readOnly: true
                    selectByMouse: true
                    persistentSelection: true
                    text: gameScriptController.deviceStatusText
                    color: "#111827"
                    wrapMode: TextArea.Wrap
                    font.pixelSize: 12
                    background: Rectangle {
                        color: "#f9fafb"
                        border.color: "#e5e7eb"
                        radius: 6
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("运行日志")
                    color: "#374151"
                    font.pixelSize: 12
                    font.bold: true
                }

                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true

                    TextArea {
                        readOnly: true
                        selectByMouse: true
                        persistentSelection: true
                        text: gameScriptController.logText
                        color: "#111827"
                        wrapMode: TextArea.Wrap
                        font.pixelSize: 13
                        background: Rectangle {
                            color: "#f9fafb"
                            border.color: "#e5e7eb"
                            radius: 6
                        }
                    }
                }
            }
        }
    }

    Component.onCompleted: {
        applyPhoneConfig(window.currentPhoneIndex)
        screenCastController.refreshDevices()
    }
}
