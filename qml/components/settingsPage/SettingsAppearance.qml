/*
    Copyright (C) 2021 Sebastian J. Wolf and other contributors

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

import QtQuick 2.6
import Sailfish.Silica 1.0
import WerkWolf.GTgram 1.0

AccordionItem {
    text: qsTr("Appearance")
    clip: heightBehavior.enabled || heightAnimation.running

    // One-shot behavior
    Behavior on height {
        id: heightBehavior
        enabled: false
        SequentialAnimation {
            id: heightAnimation
            SmoothedAnimation { duration: 200 }
            ScriptAction { script: heightBehavior.enabled = false }
        }
    }

    Component {
        ResponsiveGrid {
            bottomPadding: Theme.paddingMedium

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.androidLook
                text: qsTr("Look like Telegram for Android")
                description: qsTr("Blue title bar, side menu and chat bubbles as in the Android app. Follows the light or dark ambience.")
                automaticCheck: false
                onClicked: {
                    appSettings.androidLook = !checked
                }
            }

            ComboBox {
                id: themeComboBox
                // The Android look brings its own colors
                enabled: !appSettings.androidLook
                width: parent.columnWidth
                label: qsTr("Theme")
                description: qsTr("Iris: indigo and sand, set in JetBrains Mono")
                menu: ContextMenu {
                    id: themeMenu
                    x: 0
                    width: themeComboBox.width

                    MenuItem {
                        readonly property int value: AppSettings.ThemeDefault
                        text: qsTr("Default (system ambience)")
                        onClicked: {
                            appSettings.appTheme = value
                        }
                    }
                    MenuItem {
                        readonly property int value: AppSettings.ThemeIris
                        text: qsTr("Iris")
                        onClicked: {
                            appSettings.appTheme = value
                        }
                    }
                }

                Component.onCompleted: updateThemeSelection()

                function updateThemeSelection() {
                    var menuItems = themeMenu.children
                    var n = menuItems.length
                    for (var i=0; i<n; i++) {
                        if (menuItems[i].value === appSettings.appTheme) {
                            currentIndex = i
                            return
                        }
                    }
                }

                Connections {
                    target: appSettings
                    onAppThemeChanged: {
                        themeComboBox.updateThemeSelection()
                    }
                }
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.smallerText
                text: qsTr("Smaller text")
                description: qsTr("Shows chats and messages in slightly smaller text than the system's text size")
                automaticCheck: false
                onClicked: {
                    appSettings.smallerText = !checked
                }
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.showStickersAsEmojis
                text: qsTr("Show stickers as emojis")
                description: qsTr("Only display emojis instead of the actual stickers")
                automaticCheck: false
                onClicked: {
                    heightBehavior.enabled = true
                    appSettings.showStickersAsEmojis = !checked
                }
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.showStickersAsImages
                text: qsTr("Show stickers as images")
                description: qsTr("Show background for stickers and align them centrally like images")
                automaticCheck: false
                onClicked: {
                    appSettings.showStickersAsImages = !checked
                }
                visible: !appSettings.showStickersAsEmojis
                opacity: visible ? 1 : 0
                Behavior on opacity { FadeAnimation  { } }
            }

            Item {
                // Placeholder to move the next switch to the second column
                visible: parent.columns === 2
                width: 1
                height: 1
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.animateStickers
                text: qsTr("Animate stickers")
                automaticCheck: false
                onClicked: {
                    appSettings.animateStickers = !checked
                }
                visible: !appSettings.showStickersAsEmojis
                opacity: visible ? 1 : 0
                Behavior on opacity { FadeAnimation  { } }
            }
        }
    }
}
