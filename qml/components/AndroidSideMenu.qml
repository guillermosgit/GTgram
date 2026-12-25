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

// The side menu of the Android look. Offers what the pull-down menu of the
// chat list has, which stays available.

import QtQuick 2.6
import Sailfish.Silica 1.0
import "../js/twemoji.js" as Emoji
import "../js/functions.js" as Functions
import "."

Item {
    id: androidSideMenu

    property bool open: false
    property var userInformation: ({})
    // Objects with name, icon and text. No functions: QML drops them from
    // the objects a view gets as its modelData, so taps are signalled by name.
    property var entries: []

    signal entryClicked(string name)

    anchors.fill: parent
    visible: panel.x > -panel.width

    onOpenChanged: {
        if (open) {
            userInformation = tdLibWrapper.getUserInformation();
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: 0.5 * (1 + panel.x / panel.width)
    }

    MouseArea {
        anchors.fill: parent
        onClicked: androidSideMenu.open = false
    }

    Rectangle {
        id: panel
        width: Math.min(parent.width * 0.8, Theme.itemSizeHuge * 3.5)
        height: parent.height
        x: androidSideMenu.open ? 0 : -width
        Behavior on x { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        color: AndroidTheme.surface

        MouseArea {
            // Taps beside the entries must not close the menu
            anchors.fill: parent
        }

        SilicaFlickable {
            anchors.fill: parent
            contentHeight: menuColumn.height + Theme.paddingLarge
            clip: true

            Column {
                id: menuColumn
                width: parent.width

                Rectangle {
                    width: parent.width
                    height: accountColumn.y + accountColumn.height + Theme.paddingLarge
                    color: AndroidTheme.header

                    ProfileThumbnail {
                        id: accountThumbnail
                        x: Theme.horizontalPageMargin
                        y: Theme.paddingLarge + (Screen.hasCutouts ? Screen.topCutout.height : 0)
                        width: Theme.itemSizeLarge
                        height: width
                        photoData: androidSideMenu.userInformation.profile_photo ? androidSideMenu.userInformation.profile_photo.small : ({})
                        replacementStringHint: accountName.text
                    }

                    Column {
                        id: accountColumn
                        anchors {
                            top: accountThumbnail.bottom
                            topMargin: Theme.paddingMedium
                        }
                        x: Theme.horizontalPageMargin
                        width: parent.width - 2 * x

                        Label {
                            id: accountName
                            width: parent.width
                            text: Emoji.emojify(Functions.getUserName(androidSideMenu.userInformation), font.pixelSize)
                            textFormat: Text.StyledText
                            font.pixelSize: TextSize.medium
                            font.family: AndroidTheme.fontFamily
                            font.bold: true
                            color: AndroidTheme.headerInk
                            truncationMode: TruncationMode.Fade
                        }

                        Label {
                            width: parent.width
                            text: androidSideMenu.userInformation.phone_number ? "+" + androidSideMenu.userInformation.phone_number : ""
                            visible: text !== ""
                            font.pixelSize: TextSize.extraSmall
                            font.family: AndroidTheme.fontFamily
                            color: AndroidTheme.headerInkDimmed
                            truncationMode: TruncationMode.Fade
                        }
                    }
                }

                Item {
                    width: 1
                    height: Theme.paddingMedium
                }

                Repeater {
                    model: androidSideMenu.entries

                    BackgroundItem {
                        width: menuColumn.width
                        height: Theme.itemSizeSmall
                        onClicked: {
                            androidSideMenu.open = false;
                            androidSideMenu.entryClicked(modelData.name);
                        }

                        Image {
                            id: entryIcon
                            x: Theme.horizontalPageMargin
                            anchors.verticalCenter: parent.verticalCenter
                            source: "image://theme/" + modelData.icon + "?" + AndroidTheme.inkSecondary
                        }

                        Label {
                            anchors {
                                left: entryIcon.right
                                leftMargin: Theme.paddingLarge
                                right: parent.right
                                rightMargin: Theme.horizontalPageMargin
                                verticalCenter: parent.verticalCenter
                            }
                            text: modelData.text
                            font.pixelSize: TextSize.small
                            font.family: AndroidTheme.fontFamily
                            color: AndroidTheme.ink
                            truncationMode: TruncationMode.Fade
                        }
                    }
                }
            }
        }
    }
}
