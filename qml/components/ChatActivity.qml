/*
    Copyright (C) 2020 Sebastian J. Wolf and other contributors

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
import "../js/twemoji.js" as Emoji
import "../js/functions.js" as Functions

// What others are doing in a chat right now ("typing..."), empty most of the time.
QtObject {
    id: chatActivity

    property var chatId
    // Only what happens in this topic, if the page shows a single topic of a group
    property int forumTopicId: 0
    // Name who is typing, for chats with more than one other person
    property bool showSender: false
    // Size of the emojis in names
    property int pixelSize

    property var chatActions: []
    // Styled text
    readonly property string text: chatActions.length > 0
        ? Emoji.emojify(Functions.enhanceHtmlEntities(Functions.getChatActionsText(chatActions, showSender)), pixelSize) : ""

    function setChatActions(newChatActions) {
        chatActions = forumTopicId > 0 ? newChatActions.filter(function(chatAction) {
            return chatAction.forum_topic_id === forumTopicId;
        }) : newChatActions;
    }

    function reload() {
        setChatActions(chatId ? tdLibWrapper.getChatActions(String(chatId)) : []);
    }

    onChatIdChanged: reload()
    onForumTopicIdChanged: reload()

    property var _tdLibConnections: Connections {
        target: tdLibWrapper
        // chatId and chatActions are the signal's arguments here
        onChatActionsUpdated: {
            if (chatId === String(chatActivity.chatId)) {
                chatActivity.setChatActions(chatActions);
            }
        }
    }
}
