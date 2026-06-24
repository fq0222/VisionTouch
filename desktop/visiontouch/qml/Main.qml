import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import VisionTouch.ScreenCast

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

    ScreenCastController {
        id: screenCastController

        onActiveSerialChanged: castView.serial = activeSerial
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
                text: screenCastController.activeSerial.length > 0
                      ? qsTr("投屏中：%1").arg(screenCastController.activeSerial)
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

                Label {
                    text: qsTr("投屏设置")
                    color: "#111827"
                    font.pixelSize: 20
                    font.bold: true
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: window.compactHorizontalSpacing

                    CompactComboBox {
                        id: deviceCombo

                        Layout.fillWidth: true
                        model: screenCastController.devices
                        onActivated: screenCastController.selectedSerial = currentText

                        Connections {
                            target: screenCastController
                            function onDevicesChanged() {
                                if (deviceCombo.count > 0) {
                                    deviceCombo.currentIndex = 0
                                    screenCastController.selectedSerial = deviceCombo.currentText
                                }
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
                        onActivated: screenCastController.maxSize = currentValue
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
                        onActivated: screenCastController.bitRate = currentValue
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
                        onEditingFinished: screenCastController.wifiIp = text
                    }

                    CompactTextField {
                        Layout.preferredWidth: 96
                        text: screenCastController.wifiPort
                        placeholderText: qsTr("端口")
                        selectByMouse: true
                        inputMethodHints: Qt.ImhDigitsOnly
                        onEditingFinished: screenCastController.wifiPort = text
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
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 420)
                spacing: 8

                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("左下：后续功能预留")
                    color: "#111827"
                    font.pixelSize: 20
                    font.bold: true
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("后续可以接入脚本动作、动作队列或设备控制模式。")
                    color: "#6b7280"
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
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
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 420)
                spacing: 8

                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("右下：后续功能预留")
                    color: "#111827"
                    font.pixelSize: 20
                    font.bold: true
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("后续可以接入图像识别结果、脚本状态或运行指标。")
                    color: "#6b7280"
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }
            }
        }
    }

    Component.onCompleted: {
        screenCastController.maxSize = resolutionCombo.currentValue
        screenCastController.bitRate = bitRateCombo.currentValue
        screenCastController.refreshDevices()
    }
}
