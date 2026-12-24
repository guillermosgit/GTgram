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

// Title bar of the chat list in the Android look

import QtQuick 2.6
import Sailfish.Silica 1.0
import "."

Item {
    id: androidMainHeader

    property alias title: titleLabel.text

    signal menuClicked()
    signal searchClicked()

    MouseArea {
        anchors.fill: parent
        onClicked: androidMainHeader.searchClicked()
    }

    IconButton {
        id: menuButton
        anchors {
            left: parent.left
            leftMargin: Theme.paddingMedium
            bottom: parent.bottom
            bottomMargin: Theme.paddingSmall
        }
        // Not every theme has a menu icon, the lines take its place
        width: Theme.itemSizeSmall
        height: width
        onClicked: androidMainHeader.menuClicked()

        Column {
            anchors.centerIn: parent
            spacing: Math.round(Theme.iconSizeMedium * 0.13)
            Repeater {
                model: 3
                Rectangle {
                    width: Math.round(Theme.iconSizeMedium * 0.55)
                    height: Math.max(2, Math.round(Theme.iconSizeMedium * 0.06))
                    color: AndroidTheme.headerInk
                }
            }
        }
    }

    Label {
        id: titleLabel
        anchors {
            left: menuButton.right
            leftMargin: Theme.paddingLarge
            right: searchButton.left
            verticalCenter: menuButton.verticalCenter
        }
        font.pixelSize: Theme.fontSizeLarge
        font.family: AndroidTheme.fontFamily
        font.bold: true
        color: AndroidTheme.headerInk
        truncationMode: TruncationMode.Fade
    }

    IconButton {
        id: searchButton
        anchors {
            right: parent.right
            rightMargin: Theme.paddingMedium
            verticalCenter: menuButton.verticalCenter
        }
        icon.source: "image://theme/icon-m-search?" + AndroidTheme.headerInk
        onClicked: androidMainHeader.searchClicked()
    }
}
