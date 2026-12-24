/*
    This file is part of GTgram.

    GTgram is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    GTgram is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with GTgram. If not, see <http://www.gnu.org/licenses/>.
*/

// The round button in the corner of the chat list in the Android look

import QtQuick 2.6
import Sailfish.Silica 1.0
import "."

MouseArea {
    id: androidFloatingButton

    width: Theme.itemSizeMedium
    height: width

    Rectangle {
        // A soft edge below the button instead of a blurred shadow
        anchors.centerIn: parent
        anchors.verticalCenterOffset: Math.round(Theme.paddingSmall / 2)
        width: parent.width + 2
        height: width
        radius: width / 2
        color: "#30000000"
    }

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: androidFloatingButton.pressed ? Qt.darker(AndroidTheme.floatingButton, 1.15) : AndroidTheme.floatingButton
    }

    Image {
        anchors.centerIn: parent
        source: "image://theme/icon-m-edit?#ffffff"
    }
}
