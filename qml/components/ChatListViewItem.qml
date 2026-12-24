import QtQuick 2.6
import Sailfish.Silica 1.0
import WerkWolf.GTgram 1.0

import "../js/twemoji.js" as Emoji
import "../js/functions.js" as Functions
import "."

PhotoTextsListItem {
    id: listItem
    pictureThumbnail {
        photoData: photo_small || ({})
        highlighted: listItem.highlighted && !listItem.menuOpen
    }
    property double ownUserId
    // The chat list this item is shown in, pinning a chat applies to that list only
    property int chatList: TelegramAPI.ChatListMain
    // The Android look shows the check marks before a time instead of the time elapsed
    function getAndroidDateText() {
        if (showDraft) {
            return AndroidTheme.formatListDate(draft_message_date);
        }
        if (!last_message_date || last_message_date.length === 0) {
            return "";
        }
        var statusImage = AndroidTheme.statusImage(last_message_status, tertiaryText.font.pixelSize);
        return statusImage + AndroidTheme.formatListDate(last_message_date);
    }
    property bool showDraft: !!draft_message_text && draft_message_date > last_message_date
    property string previewText: showDraft ? draft_message_text : Functions.adFreePreview(display ? display.last_message : null, last_message_text)

    // chat title
    primaryText.text: title ? Emoji.emojify(title, Theme.fontSizeMedium) : qsTr("Unknown")
    // last user
    prologSecondaryText.text: showDraft ? "<i>"+qsTr("Draft")+"</i>" : (is_channel || (AndroidTheme.active && chat_type === TelegramAPI.ChatTypePrivate) ? "" : ( last_message_sender_id ? ( last_message_sender_id !== ownUserId ? Emoji.emojify(Functions.getUserName(tdLibWrapper.getUserInformation(last_message_sender_id)), Theme.fontSizeExtraSmall) : qsTr("You") ) : "" ))
    // last message
    secondaryText.text: previewText ? Emoji.emojify(Functions.enhanceHtmlEntities(previewText), Theme.fontSizeExtraSmall) : "<i>" + qsTr("No message in this chat.") + "</i>"
    // message date
    tertiaryText.text: AndroidTheme.active ? getAndroidDateText() : showDraft ? Functions.getDateTimeElapsed(draft_message_date) : ( last_message_date ? ( last_message_date.length === 0 ? "" : Functions.getDateTimeElapsed(last_message_date) + Emoji.emojify(last_message_status, tertiaryText.font.pixelSize) ) : "" )
    prologSecondaryText.color: AndroidTheme.active ? (showDraft ? AndroidTheme.draft : AndroidTheme.accent)
                                                   : (IrisTheme.active ? IrisTheme.accent : Theme.highlightColor)
    unreadCount: unread_count
    unreadReactionCount: unread_reaction_count
    unreadMentionCount: unread_mention_count
    isChatListEntry: true
    isSecret: ( chat_type === TelegramAPI.ChatTypeSecret )
    isMarkedAsUnread: is_marked_as_unread
    isPinned: is_pinned
    isMuted: display.notification_settings.mute_for > 0

    ChatActivity {
        id: chatActivity
        chatId: chat_id
        showSender: chat_type !== TelegramAPI.ChatTypePrivate && !listItem.isSecret
        pixelSize: Theme.fontSizeExtraSmall
    }

    // While someone is typing, that replaces the last message
    StateGroup {
        states: State {
            when: chatActivity.text !== ""
            PropertyChanges {
                target: listItem.prologSecondaryText
                text: chatActivity.text
            }
            PropertyChanges {
                target: listItem.secondaryText
                text: ""
            }
        }
    }

    openMenuOnPressAndHold: true//chat_id != overviewPage.ownUserId

    onPressAndHold: {
        contextMenuLoader.active = true;
    }

    Loader {
        id: contextMenuLoader
        active: false
        asynchronous: true
        onStatusChanged: {
            if(status === Loader.Ready) {
                listItem.menu = item;
                listItem.openMenu();
            }
        }
        sourceComponent: Component {
            ContextMenu {
                MenuItem {
                    visible: unread_count > 0 || unread_reaction_count > 0 || unread_mention_count > 0
                    onClicked: {
                        tdLibWrapper.viewMessage(chat_id, display.last_message.id, true);
                        tdLibWrapper.readAllChatMentions(chat_id);
                        tdLibWrapper.readAllChatReactions(chat_id);
                        tdLibWrapper.toggleChatIsMarkedAsUnread(chat_id, false);
                    }
                    text: qsTr("Mark all messages as read")
                }

                MenuItem {
                    visible: unread_count === 0 && unread_reaction_count === 0 && unread_mention_count === 0
                    onClicked: {
                        tdLibWrapper.toggleChatIsMarkedAsUnread(chat_id, !is_marked_as_unread);
                    }
                    text: is_marked_as_unread ? qsTr("Mark chat as read") : qsTr("Mark chat as unread")
                }

                MenuItem {
                    onClicked: {
                        tdLibWrapper.toggleChatIsPinned(chat_id, !is_pinned, listItem.chatList);
                    }
                    text: is_pinned ? qsTr("Unpin chat") : qsTr("Pin chat")
                }

                MenuItem {
                    // Saved Messages and Telegram's own service chat can't be archived
                    visible: chat_id != listItem.ownUserId && chat_id != 777000
                    onClicked: {
                        tdLibWrapper.addChatToList(chat_id, is_archived ? TelegramAPI.ChatListMain : TelegramAPI.ChatListArchive);
                    }
                    text: is_archived ? qsTr("Unarchive chat") : qsTr("Archive chat")
                }

                MenuItem {
                    visible: chat_id != listItem.ownUserId
                    onClicked: {
                        var newNotificationSettings = display.notification_settings;
                        if (newNotificationSettings.mute_for > 0) {
                            newNotificationSettings.mute_for = 0;
                        } else {
                            newNotificationSettings.mute_for = 6666666;
                        }
                        newNotificationSettings.use_default_mute_for = false;
                        tdLibWrapper.setChatNotificationSettings(chat_id, newNotificationSettings);
                    }
                    text: display.notification_settings.mute_for > 0 ? qsTr("Unmute chat") : qsTr("Mute chat")
                }

                MenuItem {
                    onClicked: {
                        if(pageStack.depth > 2) {
                            pageStack.pop(pageStack.find( function(page){ return(page._depth === 0)} ), PageStackAction.Immediate);
                        }

                        pageStack.push(Qt.resolvedUrl("../pages/ChatInformationPage.qml"), { "chatInformation" : display});
                    }
                    text: model.display.type['@type'] === "chatTypePrivate" ? qsTr("User Info") : qsTr("Group Info")
                }
            }
        }
    }

}
