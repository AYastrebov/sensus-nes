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
        color: button.down ? "#ffa348" : button.round ? "#c25a00" : "#484848"
        border.width: 2; border.color: button.down ? "#ffffff" : "#707070"
    }
    Text { anchors.centerIn: parent; text: button.label; color: "#ffffff"; font.pixelSize: button.round ? 48 : 20; font.bold: button.round }
}
