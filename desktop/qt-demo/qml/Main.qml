import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window

    width: 960
    height: 600
    minimumWidth: 720
    minimumHeight: 480
    visible: true
    title: qsTr("VisionTouch Qt Demo")
    color: "#f7f8fb"

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 32
        spacing: 24

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 180
            radius: 8
            color: "#ffffff"
            border.color: "#d8dde8"

            RowLayout {
                anchors.fill: parent
                anchors.margins: 28
                spacing: 24

                Rectangle {
                    Layout.preferredWidth: 88
                    Layout.preferredHeight: 88
                    radius: 18
                    color: "#2563eb"

                    Text {
                        anchors.centerIn: parent
                        text: "VT"
                        color: "#ffffff"
                        font.pixelSize: 30
                        font.bold: true
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Label {
                        text: qsTr("VisionTouch 桌面演示")
                        color: "#111827"
                        font.pixelSize: 30
                        font.bold: true
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("这是一个最小 Qt 6.11 + QML 桌面工程，当前用于验证本地 Qt SDK、MinGW、CMake 和 VS Code 开发链路。")
                        color: "#4b5563"
                        wrapMode: Text.WordWrap
                        font.pixelSize: 16
                    }
                }
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: 3
            columnSpacing: 16
            rowSpacing: 16

            Repeater {
                model: [
                    { title: qsTr("Qt 版本"), value: qsTr("6.11 / MinGW 64") },
                    { title: qsTr("页面技术"), value: qsTr("QML + Qt Quick Controls") },
                    { title: qsTr("工程状态"), value: qsTr("最小可运行骨架") }
                ]

                delegate: Rectangle {
                    required property var modelData

                    Layout.fillWidth: true
                    Layout.preferredHeight: 120
                    radius: 8
                    color: "#ffffff"
                    border.color: "#e5e7eb"

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 18
                        spacing: 10

                        Label {
                            text: modelData.title
                            color: "#6b7280"
                            font.pixelSize: 14
                        }

                        Label {
                            Layout.fillWidth: true
                            text: modelData.value
                            color: "#111827"
                            wrapMode: Text.WordWrap
                            font.pixelSize: 18
                            font.bold: true
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 8
            color: "#ffffff"
            border.color: "#e5e7eb"

            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(parent.width - 64, 560)
                spacing: 14

                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("下一步可以在这里接入设备列表、脚本控制和实时画面。")
                    color: "#111827"
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    font.pixelSize: 20
                    font.bold: true
                }

                Button {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("演示按钮")
                    onClicked: statusLabel.text = qsTr("QML 页面响应正常。")
                }

                Label {
                    id: statusLabel

                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("点击按钮测试交互。")
                    color: "#2563eb"
                    font.pixelSize: 15
                }
            }
        }
    }
}
