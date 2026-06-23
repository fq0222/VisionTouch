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

    ScreenCastController {
        id: screenCastController

        onActiveSerialChanged: castView.serial = activeSerial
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
                anchors.margins: 18
                spacing: 12

                Label {
                    text: qsTr("投屏设置")
                    color: "#111827"
                    font.pixelSize: 22
                    font.bold: true
                }

                Label {
                    Layout.fillWidth: true
                    text: screenCastController.statusText
                    color: "#2563eb"
                    wrapMode: Text.WordWrap
                    font.pixelSize: 14
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    ComboBox {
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

                    Button {
                        text: qsTr("刷新设备")
                        onClicked: screenCastController.refreshDevices()
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    ComboBox {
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
                        currentIndex: 1
                        onActivated: screenCastController.maxSize = currentValue
                    }

                    Button {
                        text: qsTr("USB 连接")
                        onClicked: screenCastController.connectUsb()
                    }

                    Button {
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
                    font.pixelSize: 16
                    font.bold: true
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    TextField {
                        Layout.fillWidth: true
                        text: screenCastController.wifiIp
                        placeholderText: qsTr("设备 IP")
                        selectByMouse: true
                        onEditingFinished: screenCastController.wifiIp = text
                    }

                    TextField {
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
                    spacing: 10

                    Button {
                        Layout.fillWidth: true
                        text: qsTr("获取 IP")
                        onClicked: screenCastController.getWifiIp()
                    }

                    Button {
                        Layout.fillWidth: true
                        text: qsTr("开启 adbd")
                        onClicked: screenCastController.startAdbd()
                    }

                    Button {
                        Layout.fillWidth: true
                        text: qsTr("WiFi 连接")
                        onClicked: screenCastController.connectWifi()
                    }
                }

                Label {
                    text: qsTr("运行日志")
                    color: "#374151"
                    font.pixelSize: 16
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
        screenCastController.refreshDevices()
    }
}
