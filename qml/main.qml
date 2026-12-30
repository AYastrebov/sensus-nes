// SPDX-License-Identifier: GPL-2.0-only
// NES Player. The unit has Qt 5.1: QtQuick 2.0 and ES5 JavaScript only.
// The window covers the whole screen and is see-through; the kit's host/tile.cpp says which part of it is ours, and draws the game's picture over this page,
// into the place that is left for it at the top. So nothing of the page may be there during a game.
import QtQuick 2.0

Item {
    id: root
    width: 768
    height: 1024

    // set by the host
    property int placeX: 0
    property int placeY: 0
    property int placeWidth: 0
    property int placeHeight: 0
    property int banner: 0                  // the height above the place where the unit takes the touches
    property int full: 0
    property int phase: 0                   // 0 the list, 1 a game is being read, 2 a game, 3 games are being copied
    property int paused: 0
    property int driving: 0
    property int asking: 0                  // 1 the car is asked whether it drives, 2 it says nothing: a person is asked
    property int mouseOnly: 0               // 1: this unit reports a finger as a mouse
    property int sound: 0
    property int unit: 32                   // 30: an IHU 3.0, 0: not known. Then the driving signal and the car's sound are left out,
    property int carCalls: 1                // unless somebody lets the app try them
    property int trouble: 0
    property int copied: 0                  // of toCopy, while all are copied
    property int toCopy: 0
    property int removing: -1               // the row that asks whether it is meant
    property string games: ""               // the list's number, then "name TAB folder TAB 1 if on the unit" on lines of their own; "" until the sticks were looked at

    signal wantsFullScreen()
    signal pad(int bits, int fingers)       // 1 A, 2 B, 4 Select, 8 Start, 16 up, 32 down, 64 left, 128 right
    signal play(int number, int list)
    signal copy(int number, int list)       // to the unit; -1 all
    signal remove(int number, int list)     // from the unit
    signal act(int what)                    // 1 pause, 2 go on, 3 back to the list, 4 the reset button, 5 the car is parked, 6 it is not

    property var rows: games === "" ? [] : games.split("\n").slice(1)
    property int listNumber: games === "" ? 0 : +games.split("\n")[0].split("\t")[0]
    property bool more: +games.split("\n")[0].split("\t")[1] === 1       // than have room
    property int onSticks: { var n = 0; for (var i = 0; i < rows.length; i++) if (rows[i].split("\t")[2] === "0") n++; return n; }
    property bool still: phase === 0 && !driving && !asking              // the list takes taps
    property bool playing: phase === 2 && full !== 0 && !paused && !driving
    property int held: 0
    property int most: 0

    onPlayingChanged: refresh([])
    onGamesChanged: removing = -1

    function reason(n) {
        if (n === 1) return "The file cannot be read. Is the stick still in?";
        if (n === 2) return "The file is too large for a game";
        if (n === 3) return "This is not a game for the NES";
        if (n === 4) return "This kind of cartridge is not supported";
        if (n === 5) return "The file is damaged: a part is missing";
        if (n === 6 || n === 7) return "The unit has no memory left";
        if (n === 8) return "The unit's screen cannot show games";
        if (n === 9) return "The unit's disk has no room left";
        if (n === 10) return "The unit's disk does not take it";
        if (n === 11) return "Some files were left out: not games, or too large";
        return "";
    }

    // ---- the pad. After each change the held buttons are worked out anew from all fingers, so that none can stay stuck ----

    function near(item, x, y, reach) {
        var p = item.mapFromItem(controls, x, y), dx = p.x - item.width / 2, dy = p.y - item.height / 2;
        return dx * dx + dy * dy < reach * reach;
    }
    function over(item, x, y, more) {
        var p = item.mapFromItem(controls, x, y);
        return p.x >= -more && p.y >= -more && p.x < item.width + more && p.y < item.height + more;
    }
    function bitsAt(f) {
        var bits = 0;
        // what began on the cross stays there, wherever the thumb goes
        if (near(cross, f.startX, f.startY, cross.width / 2 + 14)) {
            var p = cross.mapFromItem(controls, f.x, f.y), dx = p.x - cross.width / 2, dy = p.y - cross.height / 2, far = Math.sqrt(dx * dx + dy * dy);
            if (far < cross.width * 0.1) return 0;
            if (dy < -0.4 * far) bits |= 16;
            if (dy > 0.4 * far) bits |= 32;
            if (dx < -0.4 * far) bits |= 64;
            if (dx > 0.4 * far) bits |= 128;
            return bits;
        }
        // between A and B a thumb holds both: run and jump
        if (near(buttonA, f.x, f.y, buttonA.width * 0.72)) bits |= 1;
        if (near(buttonB, f.x, f.y, buttonB.width * 0.72)) bits |= 2;
        if (over(select, f.x, f.y, 6)) bits |= 4;
        if (over(start, f.x, f.y, 6)) bits |= 8;
        return bits;
    }
    function begun(fingers) {
        refresh([]);
        for (var i = 0; i < fingers.length; i++) if (over(pause, fingers[i].x, fingers[i].y, 6)) act(1);
    }
    // gone: fingers that have just been lifted, which Qt may still call pressed at that moment
    function refresh(gone) {
        var all = [f0, f1, f2, f3, f4, single], bits = 0, fingers = 0;
        for (var i = 0; i < all.length; i++) {
            var lifted = !all[i].pressed;
            for (var k = 0; k < gone.length; k++) if (gone[k] === all[i]) lifted = true;
            if (lifted) continue;
            fingers++;
            bits |= bitsAt(all[i]);
        }
        if (!playing) { bits = 0; single.pressed = false; }
        if (bits === held && fingers <= most) return;
        held = bits;
        most = Math.max(most, fingers);
        pad(bits, fingers);
    }

    Rectangle {
        x: root.placeX; y: root.placeY - root.banner
        width: root.placeWidth; height: root.banner
        visible: root.banner > 0
        // as the unit's own tiles: fine lines under a light edge
        gradient: Gradient { GradientStop { position: 0; color: "#1b1b1b" } GradientStop { position: 0.6; color: "#0a0a0a" } }
        Image { anchors.fill: parent; source: "pics/shade.png"; fillMode: Image.Tile }
        Rectangle { width: parent.width; height: 1; color: "#3d3d3d" }
        Image { id: logo; x: 32; anchors.verticalCenter: parent.verticalCenter; source: "logo.png" }
        Text { anchors.left: logo.right; anchors.leftMargin: 26; anchors.verticalCenter: logo.verticalCenter; text: "NES Player"; color: "#ffffff"; font.pixelSize: 36 }
    }

    Rectangle {
        id: page
        x: root.placeX; y: root.placeY
        width: root.placeWidth; height: root.placeHeight
        color: "#000000"
        clip: true
        Image { y: controls.visible ? controls.y : 0; width: parent.width; height: parent.height - y; source: "pics/lines.png"; fillMode: Image.Tile; smooth: false }

        // ---- the games ----
        Item {
            anchors.fill: parent
            visible: root.phase !== 2
            Item {
                id: head
                width: parent.width; height: 88
                Column {
                    x: 28; anchors.verticalCenter: parent.verticalCenter
                    Text { text: "Games"; color: "#ffffff"; font.pixelSize: 32 }
                    Text { objectName: "under"; text: root.more ? "Only " + root.rows.length + " are shown, there are more" : "Play only while parked"; color: "#959595"; font.pixelSize: 22 }
                }
                Button {
                    objectName: "copyAll"
                    anchors.right: parent.right; anchors.rightMargin: 10; y: 8; width: 270
                    visible: root.full && root.onSticks > 0 && root.phase !== 3
                    live: root.still
                    label: "Copy all (" + root.onSticks + ")"
                    onTapped: root.copy(-1, root.listNumber)
                }
                Button { objectName: "fullScreen"; anchors.right: parent.right; anchors.rightMargin: 10; y: 8; width: 84; visible: !root.full; picture: "pics/full.png"; onTapped: root.wantsFullScreen() }
            }
            ListView {
                id: list
                objectName: "rows"
                anchors.top: head.bottom; anchors.bottom: other.visible ? other.top : parent.bottom
                width: parent.width
                clip: true
                model: root.rows.length
                delegate: Image {
                    id: line
                    property var row: (root.rows[index] || "\t\t").split("\t")
                    property bool here: row[2] === "1"
                    property bool sure: root.removing === index
                    width: ListView.view.width; height: 80
                    smooth: false
                    source: touch.pressed ? "pics/row80_down.png" : "pics/row80.png"
                    Column {
                        x: 28; width: parent.width - 56 - 180
                        anchors.verticalCenter: parent.verticalCenter
                        Text { width: parent.width; text: line.row[0]; textFormat: Text.PlainText; elide: Text.ElideMiddle; color: "#ffffff"; font.pixelSize: 30 }
                        Text { width: parent.width; text: line.here ? "On the unit" : line.row[1] ? "USB, " + line.row[1] : "USB"; textFormat: Text.PlainText; elide: Text.ElideMiddle; color: line.here ? "#739fbf" : "#959595"; font.pixelSize: 20 }
                    }
                    MouseArea { id: touch; anchors.fill: parent; onClicked: if (root.still) root.play(index, root.listNumber) }
                    Button {
                        objectName: "row" + index
                        anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter
                        width: 170; height: 64
                        live: root.still
                        label: !line.here ? "Copy" : line.sure ? "Sure?" : "Remove"
                        danger: line.sure
                        onTapped: {
                            if (!line.here) root.copy(index, root.listNumber);
                            else if (line.sure) root.remove(index, root.listNumber);
                            else root.removing = index;
                        }
                    }
                }
            }
            Bar { view: list }
            // a unit that is not of the 3.2's kind: what was only read in a 3.2's firmware is left out until somebody says otherwise
            Rectangle {
                id: other
                objectName: "otherUnit"
                visible: root.unit !== 32 && root.phase === 0
                anchors.bottom: parent.bottom
                width: parent.width; height: 96
                color: "#141414"
                Rectangle { width: parent.width; height: 1; color: "#3d3d3d" }
                Text {
                    x: 20; width: parent.width - 250; anchors.verticalCenter: parent.verticalCenter
                    wrapMode: Text.Wrap; color: "#e8d9b0"; font.pixelSize: 20
                    text: (root.unit === 30 ? "This is an IHU 3.0. " : "This unit is not known. ") + (root.carCalls
                        ? "The app asks the car whether it drives and for its sound, as on a 3.2. Nobody has tried that here."
                        : "The app does not ask the car whether it drives, or for its sound: that was only tried for a 3.2.")
                }
                Button {
                    objectName: "tryCar"
                    anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter; width: 210
                    live: root.still
                    label: root.carCalls ? "Leave out" : "Try them"
                    onTapped: root.act(root.carCalls ? 8 : 7)
                }
            }
            Text {
                objectName: "empty"
                anchors.centerIn: list
                width: parent.width - 80
                visible: root.rows.length === 0
                horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
                text: root.trouble >= 6 && root.trouble <= 8 ? root.reason(root.trouble) : root.games === "" ? "Reading..." : "No games found.\n\nPut your own .nes files on a USB stick, at the top or in a folder. Zip files must be unpacked first.\n\nThen play them from the stick, or copy them to the unit."
                color: "#959595"; font.pixelSize: 28
            }
            Button {
                objectName: "stop"
                anchors.right: parent.right; anchors.rightMargin: 10; y: 8; width: 180
                visible: root.full && root.phase === 3 && root.toCopy > 1
                label: "Stop"; onTapped: root.act(3)
            }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom; anchors.bottomMargin: 14
                width: Math.min(note.implicitWidth + 48, parent.width - 40); height: 60
                visible: note.text !== ""
                color: "#262626"; border.width: 1; border.color: "#484848"
                Text {
                    id: note
                    objectName: "note"
                    anchors.centerIn: parent
                    width: Math.min(implicitWidth, page.width - 88); elide: Text.ElideRight
                    text: root.driving ? "You can play when the car is parked" : root.phase === 1 ? "Reading the game..." : root.phase === 3 ? (root.toCopy ? "Copying " + Math.min(root.copied + 1, root.toCopy) + " of " + root.toCopy : "One moment...") : root.rows.length ? root.reason(root.trouble) : ""
                    color: "#ffffff"; font.pixelSize: 24
                }
            }
        }

        // ---- a game waits in the small tile ----
        Column {
            anchors.centerIn: parent
            spacing: 26
            visible: root.phase === 2 && !root.full
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: root.driving ? "You can go on when the car is parked" : "The game waits"; color: "#ffffff"; font.pixelSize: 32 }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 20
                Button { objectName: "tileLeave"; width: 200; label: "Other game"; onTapped: root.act(3) }
                Button { objectName: "tileGoOn"; width: 200; live: !root.driving; label: "Go on"; onTapped: root.act(2) }
            }
        }

        // ---- a game, under its picture ----
        Item {
            id: controls
            y: Math.floor(root.placeWidth * 49 / 64)            // as put_picture() in host/play.cpp
            width: parent.width; height: parent.height - y
            visible: root.phase === 2 && root.full

            Item {
                visible: root.playing
                anchors.fill: parent
                Item {
                    id: cross
                    objectName: "cross"
                    x: 18; anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(250, parent.height - 20); height: width
                    property real part: width / 3
                    Image { anchors.fill: parent; source: "pics/cross.png" }
                    Rectangle { visible: (root.held & 16) !== 0; x: cross.part; width: cross.part; height: cross.part; radius: 2; opacity: 0.6; color: "#8ab8da" }
                    Rectangle { visible: (root.held & 32) !== 0; x: cross.part; y: 2 * cross.part; width: cross.part; height: cross.part; radius: 2; opacity: 0.6; color: "#8ab8da" }
                    Rectangle { visible: (root.held & 64) !== 0; y: cross.part; width: cross.part; height: cross.part; radius: 2; opacity: 0.6; color: "#8ab8da" }
                    Rectangle { visible: (root.held & 128) !== 0; x: 2 * cross.part; y: cross.part; width: cross.part; height: cross.part; radius: 2; opacity: 0.6; color: "#8ab8da" }
                }
                PadButton { id: pause; objectName: "pause"; label: "PAUSE"; x: 319; y: 24; width: 150; height: 60 }
                PadButton { id: select; objectName: "select"; bit: 4; label: "SELECT"; held: root.held; x: 276; y: parent.height - height - 34; width: 92; height: 64 }
                PadButton { id: start; objectName: "start"; bit: 8; label: "START"; held: root.held; x: 374; y: parent.height - height - 34; width: 92; height: 64 }
                PadButton { id: buttonB; objectName: "b"; bit: 2; label: "B"; round: true; held: root.held; x: parent.width - 252; y: parent.height / 2 - 8; width: 124; height: 124 }
                PadButton { id: buttonA; objectName: "a"; bit: 1; label: "A"; round: true; held: root.held; x: parent.width - 138; y: parent.height / 2 - 116; width: 124; height: 124 }
            }

            // The one finger of a unit that reports touches as a mouse. Only one of the two areas may live: Qt 5.1's MultiPointTouchArea takes a mouse and tells nobody
            QtObject {
                id: single
                property bool pressed: false
                property real x: 0
                property real y: 0
                property real startX: 0
                property real startY: 0
            }
            MouseArea {
                objectName: "mouseArea"
                anchors.fill: parent
                enabled: root.playing && root.mouseOnly === 1
                onPressed: { single.x = single.startX = mouse.x; single.y = single.startY = mouse.y; single.pressed = true; root.begun([single]); }
                onPositionChanged: { single.x = mouse.x; single.y = mouse.y; root.refresh([]); }
                onReleased: { single.pressed = false; root.refresh([]); }
                onCanceled: { single.pressed = false; root.refresh([]); }
            }
            MultiPointTouchArea {
                objectName: "touchArea"
                anchors.fill: parent
                enabled: root.playing && root.mouseOnly !== 1
                minimumTouchPoints: 1; maximumTouchPoints: 5
                touchPoints: [TouchPoint { id: f0 }, TouchPoint { id: f1 }, TouchPoint { id: f2 }, TouchPoint { id: f3 }, TouchPoint { id: f4 }]
                onPressed: root.begun(touchPoints)
                onUpdated: root.refresh([])
                onReleased: root.refresh(touchPoints)
                onCanceled: root.refresh(touchPoints)
            }
        }

        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            y: controls.y + (controls.height - height) / 2
            spacing: 24
            visible: controls.visible && !root.playing
            Text {
                objectName: "why"
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.driving ? "You can go on when the car is parked" : "Pause"
                color: "#ffffff"; font.pixelSize: 32
            }
            Row {
                spacing: 20
                Button { objectName: "leave"; width: 200; label: "Other game"; onTapped: root.act(3) }
                Button { objectName: "reset"; width: 200; live: !root.driving; label: "Reset"; onTapped: root.act(4) }
                Button { objectName: "goOn"; width: 200; live: !root.driving; label: "Go on"; onTapped: root.act(2) }
            }
            Text { anchors.horizontalCenter: parent.horizontalCenter; objectName: "kept"; text: "Your place is kept: the game goes on from here next time"; color: "#959595"; font.pixelSize: 22 }
        }

        // ---- is the car parked? Under the picture of a game, which would cover it ----
        Rectangle {
            objectName: "question"
            y: controls.visible ? controls.y : 0
            width: parent.width; height: parent.height - y
            visible: root.asking !== 0
            color: "#000000"
            Image { anchors.fill: parent; source: "pics/lines.png"; fillMode: Image.Tile; smooth: false }
            MouseArea { anchors.fill: parent }              // nothing behind it is to be tapped
            Column {
                anchors.centerIn: parent
                spacing: 22
                Text { objectName: "ask"; anchors.horizontalCenter: parent.horizontalCenter; text: root.asking === 1 ? "Asking the car..." : "Is the car parked?"; color: "#ffffff"; font.pixelSize: 36 }
                Text { anchors.horizontalCenter: parent.horizontalCenter; visible: root.asking === 2; text: "It does not tell the app. Never play while driving."; color: "#959595"; font.pixelSize: 24 }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: root.asking === 2
                    spacing: 20
                    Button { objectName: "notParked"; width: 200; label: "No"; onTapped: root.act(6) }
                    Button { objectName: "parked"; width: 260; label: "Yes, it is parked"; onTapped: root.act(5) }
                }
            }
        }
    }
}
