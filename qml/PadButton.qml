// SPDX-License-Identifier: GPL-2.0-only
// What a button of the pad looks like. The touches are the business of main.qml, for a finger may slide from one to the next.
import QtQuick 2.0

Item {
    id: button
    property int bit: 0
    property string label
    property bool round: false
    property int held: 0
    property bool down: (held & bit) !== 0

    Rectangle {
        anchors.fill: parent
        radius: button.round ? width / 2 : height / 2
        gradient: Gradient {
            GradientStop { position: 0; color: button.down ? "#8ab8da" : "#383838" }
            GradientStop { position: 1; color: button.down ? "#4f7896" : "#121212" }
        }
        border.width: 2; border.color: button.down ? "#ffffff" : "#959595"
    }
    Text { anchors.centerIn: parent; text: button.label; color: "#ffffff"; font.pixelSize: button.round ? 48 : 20 }
}
