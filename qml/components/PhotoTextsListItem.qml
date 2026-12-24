import QtQuick 2.6
import Sailfish.Silica 1.0
import WerkWolf.GTgram 1.0
import "../js/functions.js" as Functions
import "."

ListItem {
    id: chatListViewItem

    property alias primaryText: primaryText //usually chat name
    property alias prologSecondaryText: prologSecondaryText //usually last sender name
    property alias secondaryText: secondaryText //usually last message
    property alias tertiaryText: tertiaryText //usually last message date

    property int unreadCount: 0
    property int unreadMentionCount: 0
    property int unreadReactionCount: 0
    property bool isSecret: false
    property bool isVerified: false
    property bool isMarkedAsUnread: false
    property bool isPinned: false
    property bool isMuted: false
    property alias pictureThumbnail: pictureThumbnail

    readonly property bool iris: IrisTheme.active
    readonly property bool android: AndroidTheme.active
    // Entries of the chat list have the time and the counters at the right edge in
    // the Android look. Other lists have no time, and keep all three lines.
    property bool isChatListEntry: false
    readonly property bool androidChat: android && isChatListEntry
    readonly property color androidBadgeColor: isMuted ? AndroidTheme.badgeMuted : AndroidTheme.badge

    contentHeight: androidChat ? Theme.itemSizeLarge + Theme.paddingSmall : Theme.itemSizeExtraLarge
    contentWidth: parent.width


    ShaderEffectSource {
        id: pictureItem
        height: chatListViewItem.androidChat ? Math.round(Theme.itemSizeLarge * 0.88) : Theme.itemSizeLarge
        width: height
        anchors {
            left: parent.left
            leftMargin: Theme.horizontalPageMargin
            verticalCenter: parent.verticalCenter
        }

        sourceItem: Item {
            width: pictureItem.width
            height: pictureItem.width

            ProfileThumbnail {
                id: pictureThumbnail
                replacementStringHint: primaryText.text
                width: parent.width
                height: parent.width
            }

            Rectangle {
                id: chatPinnedBackground
                color: Theme.rgba(Theme.overlayBackgroundColor, Theme.opacityFaint)
                width: Theme.fontSizeLarge
                height: Theme.fontSizeLarge
                anchors.top: parent.top
                radius: parent.width / 2
                visible: chatListViewItem.isPinned && !chatListViewItem.androidChat
            }

            Icon {
                source: "../../images/icon-s-pin.svg"
                height: Theme.iconSizeExtraSmall
                width: Theme.iconSizeExtraSmall
                highlighted: chatListViewItem.highlighted
                sourceSize: Qt.size(Theme.iconSizeExtraSmall, Theme.iconSizeExtraSmall)
                anchors.centerIn: chatPinnedBackground
                visible: chatListViewItem.isPinned && !chatListViewItem.androidChat
            }

            Rectangle {
                id: chatSecretBackground
                color: Theme.rgba(Theme.overlayBackgroundColor, Theme.opacityFaint)
                width: Theme.fontSizeLarge
                height: Theme.fontSizeLarge
                anchors.bottom: parent.bottom
                radius: parent.width / 2
                visible: chatListViewItem.isSecret
            }

            Icon {
                source: "image://theme/icon-s-secure"
                height: Theme.iconSizeExtraSmall
                width: Theme.iconSizeExtraSmall
                highlighted: chatListViewItem.highlighted
                anchors.centerIn: chatSecretBackground
                visible: chatListViewItem.isSecret
            }

            Rectangle {
                id: chatUnreadMessagesCountBackground
                color: isMuted ? ((Theme.colorScheme === Theme.DarkOnLight) ? "lightgray" : "dimgray") : (chatListViewItem.iris ? IrisTheme.attention : Theme.highlightBackgroundColor)
                width: Theme.fontSizeLarge
                height: Theme.fontSizeLarge
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                radius: parent.width / 2
                visible: (chatListViewItem.unreadCount > 0 || chatListViewItem.isMarkedAsUnread) && !chatListViewItem.androidChat
            }

            Text {
                id: chatUnreadMessagesCount
                font.pixelSize: Theme.fontSizeExtraSmall
                font.bold: true
                font.family: chatListViewItem.android ? AndroidTheme.fontFamily : (chatListViewItem.iris ? IrisTheme.fontFamily : Theme.fontFamily)
                color: chatListViewItem.iris ? IrisTheme.onAttention : Theme.primaryColor
                anchors.centerIn: chatUnreadMessagesCountBackground
                visible: chatListViewItem.unreadCount > 0 && !chatListViewItem.androidChat
                opacity: isMuted ? Theme.opacityHigh : 1.0
                text: Functions.formatUnreadCount(chatListViewItem.unreadCount)
            }

            Rectangle {
                color: isMuted ? ((Theme.colorScheme === Theme.DarkOnLight) ? "lightgray" : "dimgray") : (chatListViewItem.iris ? IrisTheme.attention : Theme.highlightBackgroundColor)
                width: Theme.fontSizeLarge
                height: Theme.fontSizeLarge
                anchors.right: parent.right
                anchors.top: parent.top
                radius: parent.width / 2
                visible: (chatListViewItem.unreadReactionCount > 0 || chatListViewItem.unreadMentionCount > 0) && !chatListViewItem.androidChat

                Icon {
                    source: "image://theme/icon-s-favorite"
                    height: Theme.iconSizeExtraSmall
                    width: Theme.iconSizeExtraSmall
                    highlighted: chatListViewItem.highlighted
                    anchors.centerIn: parent
                    visible: chatListViewItem.unreadReactionCount > 0 && !chatListViewItem.unreadMentionCount
                }

                Text {
                    font {
                        pixelSize: Theme.iconSizeExtraSmall
                        bold: true
                    }
                    color: chatListViewItem.iris ? IrisTheme.onAttention : Theme.primaryColor
                    anchors.centerIn: parent
                    visible: chatListViewItem.unreadMentionCount > 0
                    opacity: isMuted ? Theme.opacityHigh : 1.0
                    text: "@"
                }
            }
        }
    }

    Column {
        id: contentColumn
        anchors {
            verticalCenter: parent.verticalCenter
            left: pictureItem.right
            leftMargin: chatListViewItem.androidChat ? Theme.paddingMedium : Theme.paddingSmall
            right: parent.right
            rightMargin: Theme.horizontalPageMargin
        }
        spacing: Theme.paddingSmall / 2

        Row {
            id: primaryTextRow
            spacing: Theme.paddingMedium

            Label {
                id: primaryText
                textFormat: Text.StyledText
                font.pixelSize: Theme.fontSizeMedium
                font.family: chatListViewItem.android ? AndroidTheme.fontFamily : (chatListViewItem.iris ? IrisTheme.fontFamily : Theme.fontFamily)
                truncationMode: TruncationMode.Fade
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(contentColumn.width - (chatListViewItem.androidChat ? androidDateText.width + primaryTextRow.spacing : 0) - (verifiedImage.visible ? (verifiedImage.width + primaryTextRow.spacing) :  0) - (mutedImage.visible ? (mutedImage.width + primaryTextRow.spacing) :  0), implicitWidth)
                font.bold: chatListViewItem.androidChat || appSettings.highlightUnreadConversations && ( !chatListViewItem.isMuted && (chatListViewItem.unreadCount > 0 || chatListViewItem.isMarkedAsUnread) )
                font.italic: !chatListViewItem.androidChat && appSettings.highlightUnreadConversations  && (chatListViewItem.unreadReactionCount > 0)
                color: chatListViewItem.android ? AndroidTheme.ink : (appSettings.highlightUnreadConversations && (chatListViewItem.unreadCount > 0)) ? (chatListViewItem.iris ? IrisTheme.accent : Theme.highlightColor) : (chatListViewItem.iris ? IrisTheme.ink : Theme.primaryColor)
            }

            Image {
                id: verifiedImage
                anchors.verticalCenter: parent.verticalCenter
                source: chatListViewItem.isVerified ? "../../images/icon-verified.svg" : ""
                sourceSize: Qt.size(Theme.iconSizeExtraSmall, Theme.iconSizeExtraSmall)
                width: Theme.iconSizeSmall
                height: Theme.iconSizeSmall
                visible: status === Image.Ready
            }

            Image {
                id: mutedImage
                anchors.verticalCenter: parent.verticalCenter
                source: chatListViewItem.isMuted ? "../js/emoji/1f507.svg" : ""
                sourceSize: Qt.size(Theme.iconSizeExtraSmall, Theme.iconSizeExtraSmall)
                width: Theme.iconSizeSmall
                height: Theme.iconSizeSmall
                visible: status === Image.Ready
            }
        }

        Row {
            width: parent.width - (androidBadges.width > 0 ? androidBadges.width + Theme.paddingMedium : 0)
            spacing: Theme.paddingSmall
            Label {
                id: prologSecondaryText
                font.pixelSize: Theme.fontSizeExtraSmall
                font.family: chatListViewItem.android ? AndroidTheme.fontFamily : (chatListViewItem.iris ? IrisTheme.fontFamily : Theme.fontFamily)
                width: Math.min(implicitWidth, parent.width)
                color: chatListViewItem.android ? AndroidTheme.accent : (chatListViewItem.iris ? IrisTheme.accent : Theme.highlightColor)
                textFormat: Text.StyledText
                truncationMode: TruncationMode.Fade
            }
            Label {
                id: secondaryText
                font.pixelSize: Theme.fontSizeExtraSmall
                font.family: chatListViewItem.android ? AndroidTheme.fontFamily : (chatListViewItem.iris ? IrisTheme.fontFamily : Theme.fontFamily)
                color: chatListViewItem.android ? AndroidTheme.inkSecondary : (chatListViewItem.iris ? IrisTheme.inkSecondary : Theme.primaryColor)
                width: parent.width - Theme.paddingMedium - prologSecondaryText.width
                truncationMode: TruncationMode.Fade
                textFormat: Text.StyledText
                visible: prologSecondaryText.width < ( parent.width - Theme.paddingLarge )
            }
        }

        Label {
            id: tertiaryText
            visible: !chatListViewItem.androidChat
            width: parent.width
            font.pixelSize: Theme.fontSizeTiny
            font.family: chatListViewItem.android ? AndroidTheme.fontFamily : (chatListViewItem.iris ? IrisTheme.fontFamily : Theme.fontFamily)
            color: chatListViewItem.android ? AndroidTheme.inkSecondary : (chatListViewItem.iris ? IrisTheme.inkSecondary : Theme.secondaryColor)
            truncationMode: TruncationMode.Fade
        }
    }

    Label {
        id: androidDateText
        anchors {
            right: contentColumn.right
            top: contentColumn.top
            topMargin: Math.round((primaryText.height - height) / 2)
        }
        visible: chatListViewItem.androidChat
        text: visible ? tertiaryText.text : ""
        // Names of days come from Qt without a terminating zero, and the parser for
        // styled text would read on into the names of other days
        textFormat: text.indexOf("<") > -1 ? Text.StyledText : Text.PlainText
        font.pixelSize: Theme.fontSizeTiny
        font.family: AndroidTheme.fontFamily
        color: AndroidTheme.inkSecondary
    }

    Row {
        id: androidBadges
        anchors {
            right: contentColumn.right
            bottom: contentColumn.bottom
        }
        visible: chatListViewItem.androidChat
        spacing: Theme.paddingSmall

        Repeater {
            // Same order as in the Android app: mentions, reactions, messages
            model: chatListViewItem.androidChat ? [
                { shown: chatListViewItem.unreadMentionCount > 0, text: "@" },
                { shown: chatListViewItem.unreadReactionCount > 0, text: "\u2665" },
                { shown: chatListViewItem.unreadCount > 0 || chatListViewItem.isMarkedAsUnread,
                  text: chatListViewItem.unreadCount > 0 ? Functions.formatUnreadCount(chatListViewItem.unreadCount) : "" }
            ] : []

            Rectangle {
                visible: modelData.shown
                height: Math.round(Theme.fontSizeExtraSmall * 1.35)
                width: Math.max(height, badgeText.width + Theme.paddingMedium)
                radius: height / 2
                color: chatListViewItem.androidBadgeColor

                Text {
                    id: badgeText
                    anchors.centerIn: parent
                    text: modelData.text
                    font.pixelSize: Theme.fontSizeTiny
                    font.family: AndroidTheme.fontFamily
                    font.bold: true
                    color: AndroidTheme.badgeInk
                }
            }
        }

        Icon {
            // Pinned chats show their pin where others show unread messages
            anchors.verticalCenter: parent.verticalCenter
            visible: chatListViewItem.isPinned && chatListViewItem.unreadCount === 0 && !chatListViewItem.isMarkedAsUnread
            source: chatListViewItem.androidChat ? "../../images/icon-s-pin.svg" : ""
            width: Theme.iconSizeExtraSmall
            height: Theme.iconSizeExtraSmall
            sourceSize: Qt.size(Theme.iconSizeExtraSmall, Theme.iconSizeExtraSmall)
            color: AndroidTheme.inkSecondary
        }
    }

    Rectangle {
        anchors {
            left: contentColumn.left
            right: parent.right
            bottom: parent.bottom
        }
        height: 1
        visible: chatListViewItem.android
        color: AndroidTheme.divider
    }

    Separator {
        id: separator
        visible: !chatListViewItem.android
        anchors {
            bottom: parent.bottom
            bottomMargin: -1
        }

        width: parent.width
        color: chatListViewItem.iris ? IrisTheme.glassBorder : Theme.primaryColor
        horizontalAlignment: Qt.AlignHCenter
    }

}
