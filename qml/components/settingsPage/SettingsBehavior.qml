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

import ".."
import "../../js/translation.js" as Translation

AccordionItem {
    text: qsTr("Behavior")
    Component {
        ResponsiveGrid {
            bottomPadding: Theme.paddingMedium
            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.sendByEnter
                text: qsTr("Send message by enter")
                description: qsTr("Send your message by pressing the enter key")
                automaticCheck: false
                onClicked: {
                    appSettings.sendByEnter = !checked
                }
            }

            Column {
                width: parent.columnWidth
                TextSwitch {
                    width: parent.width
                    checked: appSettings.keepRunningInBackground
                    text: qsTr("Keep running in the background")
                    description: qsTr("GTgram keeps receiving notifications after you close it on the home screen. After restarting the phone, open GTgram once.")
                    automaticCheck: false
                    onClicked: {
                        appSettings.keepRunningInBackground = !checked
                    }
                }
                Button {
                    x: Theme.itemSizeExtraSmall + Theme.paddingLarge
                    visible: appSettings.keepRunningInBackground
                    text: qsTr("Quit GTgram")
                    onClicked: backgroundManager.quit()
                }
            }

            // Notifications through UnifiedPush/Foghorn while the app is closed (BETA):
            // see src/unifiedpushmanager.h and the instructions page.
            Column {
                width: parent.columnWidth
                TextSwitch {
                    width: parent.width
                    checked: unifiedPushManager.enabled
                    text: qsTr("Notifications via UnifiedPush (BETA)")
                    description: qsTr("Receive notifications while GTgram is closed: the Foghorn app wakes GTgram up when a message arrives. Requires the Foghorn app - read the instructions first.")
                    automaticCheck: false
                    onClicked: unifiedPushManager.setEnabled(!checked)
                }
                Label {
                    x: Theme.itemSizeExtraSmall + Theme.paddingLarge
                    width: parent.width - x - Theme.horizontalPageMargin
                    visible: unifiedPushManager.enabled
                    wrapMode: Text.Wrap
                    font.pixelSize: TextSize.extraSmall
                    color: unifiedPushManager.status === "registered" ? Theme.highlightColor : Theme.errorColor
                    text: {
                        switch (unifiedPushManager.status) {
                        case "registered":
                            return qsTr("Active: Telegram wakes GTgram through %1.").arg(unifiedPushManager.endpointHost);
                        case "registering":
                            return qsTr("Connecting to Foghorn...");
                        case "noDistributor":
                            return qsTr("No distributor found: install Foghorn and start it.");
                        case "error":
                            return qsTr("It didn't work: %1").arg(unifiedPushManager.errorText);
                        }
                        return "";
                    }
                }
                Row {
                    x: Theme.itemSizeExtraSmall + Theme.paddingLarge
                    spacing: Theme.paddingMedium
                    topPadding: Theme.paddingSmall
                    Button {
                        text: qsTr("Instructions")
                        onClicked: pageStack.push(Qt.resolvedUrl("../../pages/UnifiedPushHelpPage.qml"))
                    }
                    Button {
                        visible: unifiedPushManager.enabled && unifiedPushManager.status !== "registered"
                        text: qsTr("Try again")
                        onClicked: unifiedPushManager.refresh()
                    }
                }
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.focusTextAreaOnChatOpen
                text: qsTr("Focus text input on chat open")
                description: qsTr("Focus the text input area when entering a chat")
                automaticCheck: false
                onClicked: {
                    appSettings.focusTextAreaOnChatOpen = !checked
                }
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.focusTextAreaAfterSend
                text: qsTr("Focus text input area after send")
                description: qsTr("Focus the text input area after sending a message")
                automaticCheck: false
                onClicked: {
                    appSettings.focusTextAreaAfterSend = !checked
                }
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.delayMessageRead
                text: qsTr("Delay before marking messages as read")
                description: qsTr("GTgram will wait a bit before messages are marked as read")
                automaticCheck: false
                onClicked: {
                    appSettings.delayMessageRead = !checked
                }
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.highlightUnreadConversations
                text: qsTr("Highlight unread messages")
                description: qsTr("Highlight Conversations with unread messages")
                automaticCheck: false
                onClicked: {
                    appSettings.highlightUnreadConversations = !checked
                }
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.useOpenWith
                text: qsTr("Open-with menu integration")
                description: qsTr("Integrate GTgram into open-with menu of Sailfish OS")
                automaticCheck: false
                onClicked: {
                    appSettings.useOpenWith = !checked
                }
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.showDeleteChat
                text: qsTr("Show chat deletion menu item")
                description: qsTr("Deleting a chat is irreversible and rarely needed. Turn this off to keep the entry out of the pulley menu.")
                automaticCheck: false
                onClicked: {
                    appSettings.showDeleteChat = !checked
                }
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.notificationAlwaysShowPreview
                text: qsTr("Always append message preview to notifications")
                description: qsTr("In addition to showing the number of unread messages, the latest message will also be appended to notifications.")
                automaticCheck: false
                onClicked: {
                    appSettings.notificationAlwaysShowPreview = !checked
                }
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.goToQuotedMessage
                text: qsTr("Go to quoted message")
                description: qsTr("When tapping a quoted message, open it in chat instead of showing it in an overlay.")
                automaticCheck: false
                onClicked: {
                    appSettings.goToQuotedMessage = !checked
                }
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.autoplayAnimatedGifs
                text: qsTr("Autoplay animations")
                description: qsTr("Automatically play animated GIFs. On some devices, this has been known to cause crashes in the media subsystem; turn this off if you experience that.")
                automaticCheck: false
                onClicked: {
                    appSettings.autoplayAnimatedGifs = !checked
                }
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.sponsoredMess !== AppSettings.SponsoredMessIgnore
                text: qsTr("Ads")
                description: qsTr("Show the sponsored messages (ads) that Telegram adds to some channels. Turned off by default.")
                automaticCheck: false
                onClicked: {
                    appSettings.sponsoredMess = checked ? AppSettings.SponsoredMessIgnore : AppSettings.SponsoredMessHandle
                }
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.stripChannelAds
                text: qsTr("Hide ad footers in channel posts")
                description: qsTr("Hide advertising lines at the end of channel posts, such as casino or betting promos, \"via @…bot\" credits and bare lists of @channels. The post itself is not changed. Reopen a chat to apply.")
                automaticCheck: false
                onClicked: {
                    appSettings.stripChannelAds = !checked
                }
            }

            TextField {
                width: parent.columnWidth
                visible: appSettings.stripChannelAds
                text: appSettings.adFilterKeywords
                label: qsTr("Also hide lines containing (comma separated)")
                placeholderText: qsTr("Extra ad words or @handles, comma separated")
                inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                EnterKey.iconSource: "image://theme/icon-m-enter-close"
                EnterKey.onClicked: focus = false
                onActiveFocusChanged: {
                    if (!activeFocus) {
                        appSettings.adFilterKeywords = text.trim()
                    }
                }
            }

            TextSwitch {
                width: parent.columnWidth
                checked: appSettings.showReactionButton
                text: qsTr("Show reaction button on tap")
                description: qsTr("The reaction button may appear when you tap the message bubble, to make access to the reactions even easier.")
                automaticCheck: false
                onClicked: {
                    appSettings.showReactionButton = !checked
                }

                ReactionButton {
                    Behavior on opacity { FadeAnimation {} }
                    opacity: appSettings.showReactionButton ? 1 : 0
                    visible: opacity > 0
                    anchors {
                        right: parent.right
                        rightMargin: parent.rightMargin
                        verticalCenter: parent.verticalCenter
                    }
                    onClicked: {
                        appSettings.showReactionButton = !parent.checked
                    }
                }
            }

            ComboBox {
                id: translationLanguageComboBox
                width: parent.columnWidth
                label: qsTr("Translate messages to")
                currentIndex: Translation.getLanguageIndex(appSettings.translationLanguage) + 1
                menu: ContextMenu {
                    x: 0
                    width: translationLanguageComboBox.width

                    MenuItem {
                        text: qsTr("Language of the phone")
                        onClicked: appSettings.translationLanguage = ""
                    }
                    Repeater {
                        model: Translation.languages
                        MenuItem {
                            text: modelData.name
                            onClicked: appSettings.translationLanguage = modelData.code
                        }
                    }
                }
            }

            ComboBox {
                id: feedbackComboBox
                width: parent.columnWidth
                label: qsTr("Notification feedback")
                description: qsTr("Use non-graphical feedback (sound, vibration) for notifications")
                menu: ContextMenu {
                    id: feedbackMenu
                    x: 0
                    width: feedbackComboBox.width

                    MenuItem {
                        readonly property int value: AppSettings.NotificationFeedbackAll
                        text: qsTr("All events")
                        onClicked: {
                            appSettings.notificationFeedback = value
                        }
                    }
                    MenuItem {
                        readonly property int value: AppSettings.NotificationFeedbackNew
                        text: qsTr("Only new events")
                        onClicked: {
                            appSettings.notificationFeedback = value
                        }
                    }
                    MenuItem {
                        readonly property int value: AppSettings.NotificationFeedbackNone
                        text: qsTr("None")
                        onClicked: {
                            appSettings.notificationFeedback = value
                        }
                    }
                }

                Component.onCompleted: updateFeedbackSelection()

                function updateFeedbackSelection() {
                    var menuItems = feedbackMenu.children
                    var n = menuItems.length
                    for (var i=0; i<n; i++) {
                        if (menuItems[i].value === appSettings.notificationFeedback) {
                            currentIndex = i
                            return
                        }
                    }
                }

                Connections {
                    target: appSettings
                    onNotificationFeedbackChanged: {
                        feedbackComboBox.updateFeedbackSelection()
                    }
                }
            }

            Item {
                // Occupies one grid cell so that the column ends up under the combo box
                // in the landscape layout
                visible: parent.columns === 2
                width: 1
                height: 1
            }

            Column {
                enabled: appSettings.notificationFeedback !== AppSettings.NotificationFeedbackNone
                width: parent.columnWidth
                height: enabled ? implicitHeight: 0
                clip: height < implicitHeight
                visible: height > 0

                Behavior on height { SmoothedAnimation { duration: 200 } }

                TextSwitch {
                    checked: appSettings.notificationOncePerHour && enabled
                    text: qsTr("Notify once per hour per person")
                    description: qsTr("Further messages from the same person in the same chat arrive silently for an hour. If they are still unread 20 minutes after the last one, you get a reminder.")
                    enabled: parent.enabled
                    automaticCheck: false
                    onClicked: {
                        appSettings.notificationOncePerHour = !checked
                    }
                }

                TextSwitch {
                    checked: appSettings.notificationSuppressContent && enabled
                    text: qsTr("Hide content in notifications")
                    enabled: parent.enabled
                    automaticCheck: false
                    onClicked: {
                        appSettings.notificationSuppressContent = !checked
                    }
                }

                TextSwitch {
                    checked: appSettings.notificationTurnsDisplayOn && enabled
                    text: qsTr("Notification turns on the display")
                    enabled: parent.enabled
                    automaticCheck: false
                    onClicked: {
                        appSettings.notificationTurnsDisplayOn = !checked
                    }
                }

                TextSwitch {
                    checked: appSettings.notificationSoundsEnabled && enabled
                    text: qsTr("Enable notification sounds")
                    description: qsTr("When sounds are enabled, GTgram will use the current Sailfish OS notification sound for chats, which can be configured in the system settings.")
                    enabled: parent.enabled
                    automaticCheck: false
                    onClicked: {
                        appSettings.notificationSoundsEnabled = !checked
                    }
                }
            }
        }
    }
}
