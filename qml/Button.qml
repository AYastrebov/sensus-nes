// SPDX-License-Identifier: MIT
import QtQuick 2.0

Rectangle {
    id: button
    property string label
    property string picture: ""             // instead of the label
    property color base: "#404040"
    property bool live: true
    signal tapped()

    width: 160
    height: 72
    radius: 10
    color: area.pressed && live ? Qt.darker(base, 1.4) : base
    opacity: live ? 1 : 0.4

    Text {
        anchors.centerIn: parent
        visible: button.picture === ""
        text: button.label
        textFormat: Text.PlainText
        color: "#ffffff"
        font.pixelSize: 28
    }
    Image { anchors.centerIn: parent; visible: button.picture !== ""; source: button.picture }
    MouseArea { id: area; anchors.fill: parent; onClicked: if (button.live) button.tapped() }
}
