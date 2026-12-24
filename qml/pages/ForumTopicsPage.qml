/*
    Copyright (C) 2026 Guillermo Torres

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
import "../components"
import "../js/debug.js" as Debug
import "../js/functions.js" as Functions
import "../js/twemoji.js" as Emoji

// The topics of a group that is split into topics. Takes the same properties and
// function calls as ChatPage, so that it can be opened in its place, and hands them
// on to the ChatPage of the chosen topic.
Page {
    id: forumTopicsPage
    allowedOrientations: Orientation.All

    property var chatInformation
    property var chatPicture
    property var messageToShow
    property string messageIdToShow
    // Open this topic, or the one this message is in, right away
    property int topicIdToOpen: 0
    property string messageIdInTopicToOpen
    // Things that need a topic to be chosen first
    property var pendingSharedResources: []
    property var pendingForward: null
    property string pendingText

    readonly property var chatId: chatInformation.id
    readonly property var myUserId: tdLibWrapper.getUserInformation().id
    readonly property bool isChoosingTopic: !!pendingForward || pendingText !== ""
                                            || (!!pendingSharedResources && pendingSharedResources.length > 0)
    property int groupMuteFor: chatInformation.notification_settings ? chatInformation.notification_settings.mute_for : 0

    // Topic id -> forumTopic. The list model only has the ids in the order to be shown.
    property var topicsById: ({})
    property bool loading: true
    property bool requestPending: false
    property bool isLoadingMore: false
    property bool allTopicsLoaded: false
    property var nextOffset: ({})
    property int nextPinnedPosition: 0
    property var topicIdsToRefresh: ({})
    property int requestedTopicId: 0
    property var requestedTopicProperties: ({})
    property bool initialized: false

    // Same as in ChatPage
    function forwardMessages(fromChatId, messageIds, silently) {
        pendingForward = { fromChatId: fromChatId, messageIds: messageIds, silently: !!silently };
    }

    // Same as in ChatPage
    function setMessageText(text) {
        pendingText = text;
    }

    function topicIdOfMessage(message) {
        // Whatever isn't in a topic is part of "General", which always has the id 1
        return (message && message.topic_id && message.topic_id.forum_topic_id) || 1;
    }

    function isMuted(topic) {
        var settings = topic.notification_settings;
        return !!settings && (settings.use_default_mute_for ? groupMuteFor : settings.mute_for) > 0;
    }

    function reload() {
        if (!requestPending) {
            requestPending = true;
            isLoadingMore = false;
            nextPinnedPosition = 0;
            tdLibWrapper.getForumTopics(chatId);
        }
    }

    function loadMore() {
        if (!requestPending && !allTopicsLoaded) {
            requestPending = true;
            isLoadingMore = true;
            tdLibWrapper.getForumTopics(chatId, nextOffset);
        }
    }

    // Returns true if the topic wasn't known before
    function storeTopic(topic) {
        var topicId = topic.info.forum_topic_id;
        var known = topicsById[topicId];
        if (known) {
            topic.last_read_inbox_message_id = Math.max(topic.last_read_inbox_message_id, known.last_read_inbox_message_id);
            topic.pinnedPosition = known.pinnedPosition;
        }
        if (topic.last_message && topic.last_message.id <= topic.last_read_inbox_message_id) {
            // The server may have answered before it noticed that we have read everything
            topic.unread_count = 0;
        }
        topicsById[topicId] = topic;
        return !known;
    }

    function keepOnlyTopics(topicIds) {
        for (var topicId in topicsById) {
            if (topicIds.indexOf(Number(topicId)) === -1) {
                delete topicsById[topicId];
            }
        }
    }

    // 64 bit numbers, which TDLib sends as strings because JavaScript can't represent them
    function compareOrder(first, second) {
        var firstOrder = String(first.order);
        var secondOrder = String(second.order);
        if (firstOrder.length !== secondOrder.length) {
            return secondOrder.length - firstOrder.length;
        }
        return firstOrder === secondOrder ? 0 : (firstOrder < secondOrder ? 1 : -1);
    }

    function updateList(changedTopicIds) {
        var topicIds = Object.keys(topicsById).filter(function(topicId) {
            return !topicsById[topicId].info.is_hidden;
        });
        topicIds.sort(function(firstId, secondId) {
            var first = topicsById[firstId];
            var second = topicsById[secondId];
            if (!!first.is_pinned !== !!second.is_pinned) {
                return first.is_pinned ? -1 : 1;
            }
            if (first.is_pinned && first.pinnedPosition !== second.pinnedPosition) {
                return (first.pinnedPosition || 0) - (second.pinnedPosition || 0);
            }
            return compareOrder(first, second);
        });
        for (var i = 0; i < topicIds.length; i++) {
            var topicId = Number(topicIds[i]);
            var oldIndex = -1;
            for (var j = i; j < topicsModel.count; j++) {
                if (topicsModel.get(j).topicId === topicId) {
                    oldIndex = j;
                    break;
                }
            }
            if (oldIndex === -1) {
                topicsModel.insert(i, { topicId: topicId, revision: 0 });
            } else {
                if (oldIndex !== i) {
                    topicsModel.move(oldIndex, i, 1);
                }
                if (changedTopicIds.indexOf(topicId) !== -1) {
                    topicsModel.setProperty(i, "revision", topicsModel.get(i).revision + 1);
                }
            }
        }
        if (topicsModel.count > topicIds.length) {
            topicsModel.remove(topicIds.length, topicsModel.count - topicIds.length);
        }
    }

    function markTopicAsRead(topic) {
        if (topic.last_message && (topic.unread_count > 0 || topic.last_message.id > topic.last_read_inbox_message_id)) {
            tdLibWrapper.viewForumTopicMessage(chatId, topic.last_message.id);
        }
    }

    function markAllTopicsAsRead() {
        for (var topicId in topicsById) {
            markTopicAsRead(topicsById[topicId]);
        }
    }

    // The group has an unread counter of its own, which doesn't change when its topics are read
    function clearGroupUnreadCount() {
        if (!allTopicsLoaded || forumTopicsPage.status !== PageStatus.Active) {
            return;
        }
        var lastMessageId = 0;
        for (var topicId in topicsById) {
            var topic = topicsById[topicId];
            if (topic.unread_count > 0) {
                return;
            }
            if (topic.last_message) {
                lastMessageId = Math.max(lastMessageId, topic.last_message.id);
            }
        }
        if (lastMessageId > 0 && chatListModel.getById(chatId).unread_count > 0) {
            Debug.log("[ForumTopicsPage] All topics are read, so the group is as well");
            tdLibWrapper.viewMessage(chatId, lastMessageId, true);
        }
    }

    function refreshTopic(topicId) {
        topicIdsToRefresh[topicId] = true;
        if (!refreshTimer.running) {
            refreshTimer.start();
        }
    }

    function openTopic(topic, properties) {
        // ChatPage and the chat model work with a chat's information, so the values
        // that each topic has on its own replace those of the group
        var topicChatInformation = {};
        for (var key in chatInformation) {
            topicChatInformation[key] = chatInformation[key];
        }
        topicChatInformation.forum_topic_id = topic.info.forum_topic_id;
        topicChatInformation.forum_topic_info = topic.info;
        topicChatInformation.unread_count = topic.unread_count;
        topicChatInformation.last_read_inbox_message_id = topic.last_read_inbox_message_id;
        topicChatInformation.last_read_outbox_message_id = topic.last_read_outbox_message_id;
        topicChatInformation.notification_settings = topic.notification_settings;
        topicChatInformation.draft_message = topic.draft_message;

        var pageProperties = properties || {};
        pageProperties.chatInformation = topicChatInformation;
        pageProperties.groupMuteFor = groupMuteFor;
        if (chatPicture) {
            pageProperties.chatPicture = chatPicture;
        }
        var sharedResources = pendingSharedResources;
        if (sharedResources && sharedResources.length > 0) {
            pageProperties.pendingSharedResources = sharedResources;
        }
        var forward = pendingForward;
        var text = pendingText;
        pendingSharedResources = [];
        pendingForward = null;
        pendingText = "";

        pageStack.completeAnimation();
        var page = pageStack.push(Qt.resolvedUrl("ChatPage.qml"), pageProperties);
        if (forward) {
            page.forwardMessages(forward.fromChatId, forward.messageIds, forward.silently);
        }
        if (text !== "") {
            page.setMessageText(text);
        }
    }

    function openTopicById(topicId, properties) {
        // Always ask for it, to have the current read position to start at
        requestedTopicId = topicId;
        requestedTopicProperties = properties;
        tdLibWrapper.getForumTopic(chatId, topicId);
    }

    function openRequestedTopic() {
        if (topicIdToOpen > 0) {
            openTopicById(topicIdToOpen, messageToShow ? { messageToShow: messageToShow } : {});
        } else if (messageToShow) {
            openTopicById(topicIdOfMessage(messageToShow), { messageToShow: messageToShow });
        } else if (messageIdToShow !== "" || messageIdInTopicToOpen !== "") {
            tdLibWrapper.getMessage(chatId, messageIdToShow !== "" ? messageIdToShow : messageIdInTopicToOpen);
        }
    }

    function openAllMessages() {
        pageStack.replace(Qt.resolvedUrl("ChatPage.qml"), { "chatInformation": tdLibWrapper.getChat(chatId) });
    }

    Component.onCompleted: tdLibWrapper.openChat(chatId)
    Component.onDestruction: tdLibWrapper.closeChat(chatId)

    onStatusChanged: {
        if (status === PageStatus.Active) {
            // The topic's messages would otherwise still count as being looked at
            chatModel.clear();
            reload();
            if (!initialized) {
                initialized = true;
                openRequestedTopic();
            }
        } else if (status === PageStatus.Deactivating) {
            // The user went elsewhere before the requested topic arrived
            requestedTopicId = 0;
        }
    }

    Timer {
        id: refreshTimer
        // Collects the changes, a busy group could have many of them per second
        interval: 2000
        onTriggered: {
            var topicIds = Object.keys(forumTopicsPage.topicIdsToRefresh);
            forumTopicsPage.topicIdsToRefresh = {};
            // Coming back to this page reloads the list anyway
            if (forumTopicsPage.status === PageStatus.Active) {
                topicIds.forEach(function(topicId) {
                    tdLibWrapper.getForumTopic(forumTopicsPage.chatId, Number(topicId));
                });
            }
        }
    }

    // In the handlers, chatId is the signal's argument, hence the page's own id is spelled out
    Connections {
        target: tdLibWrapper
        onForumTopicsReceived: {
            if (String(chatId) !== String(forumTopicsPage.chatId)) {
                return;
            }
            if (totalCount < 0) {
                // The request failed
                forumTopicsPage.requestPending = false;
                forumTopicsPage.loading = false;
                return;
            }
            var changedTopicIds = [];
            var hasNewTopics = false;
            for (var i = 0; i < topics.length; i++) {
                var topic = topics[i];
                hasNewTopics = forumTopicsPage.storeTopic(topic) || hasNewTopics;
                if (topic.is_pinned) {
                    topic.pinnedPosition = forumTopicsPage.nextPinnedPosition++;
                }
                changedTopicIds.push(topic.info.forum_topic_id);
            }
            if (!forumTopicsPage.isLoadingMore && topics.length > 0 && topics.length >= totalCount) {
                // That's all of them, so the others we know were deleted
                forumTopicsPage.keepOnlyTopics(changedTopicIds);
            }
            if (hasNewTopics || forumTopicsPage.isLoadingMore) {
                forumTopicsPage.nextOffset = nextOffset;
            }
            if (Object.keys(forumTopicsPage.topicsById).length >= totalCount || (forumTopicsPage.isLoadingMore && topics.length === 0)) {
                forumTopicsPage.allTopicsLoaded = true;
            }
            forumTopicsPage.requestPending = false;
            forumTopicsPage.loading = false;
            forumTopicsPage.updateList(changedTopicIds);
            forumTopicsPage.clearGroupUnreadCount();
        }
        onForumTopicReceived: {
            if (String(chatId) !== String(forumTopicsPage.chatId)) {
                return;
            }
            var topicId = topic.info.forum_topic_id;
            forumTopicsPage.storeTopic(topic);
            forumTopicsPage.updateList([topicId]);
            if (topicId === forumTopicsPage.requestedTopicId) {
                forumTopicsPage.requestedTopicId = 0;
                forumTopicsPage.openTopic(topic, forumTopicsPage.requestedTopicProperties);
            } else {
                forumTopicsPage.clearGroupUnreadCount();
            }
        }
        onForumTopicUpdated: {
            var topic = String(chatId) === String(forumTopicsPage.chatId) ? forumTopicsPage.topicsById[topicId] : undefined;
            if (!topic) {
                return;
            }
            // The update has neither the unread count nor the last message
            if (update.last_read_inbox_message_id > topic.last_read_inbox_message_id) {
                topic.last_read_inbox_message_id = update.last_read_inbox_message_id;
                if (topic.last_message && topic.last_message.id <= topic.last_read_inbox_message_id) {
                    topic.unread_count = 0;
                } else {
                    forumTopicsPage.refreshTopic(topicId);
                }
            }
            topic.last_read_outbox_message_id = update.last_read_outbox_message_id;
            topic.is_pinned = update.is_pinned;
            topic.unread_mention_count = update.unread_mention_count;
            topic.unread_reaction_count = update.unread_reaction_count;
            topic.notification_settings = update.notification_settings;
            topic.draft_message = update.draft_message;
            forumTopicsPage.updateList([topicId]);
            forumTopicsPage.clearGroupUnreadCount();
        }
        onForumTopicInfoUpdated: {
            if (String(chatId) !== String(forumTopicsPage.chatId)) {
                return;
            }
            var topic = forumTopicsPage.topicsById[topicInfo.forum_topic_id];
            if (topic) {
                topic.info = topicInfo;
                forumTopicsPage.updateList([topicInfo.forum_topic_id]);
            }
        }
        onNewMessageReceived: {
            if (String(chatId) === String(forumTopicsPage.chatId) && forumTopicsPage.status === PageStatus.Active) {
                forumTopicsPage.refreshTopic(forumTopicsPage.topicIdOfMessage(message));
            }
        }
        onChatNotificationSettingsUpdated: {
            if (chatId === String(forumTopicsPage.chatId)) {
                forumTopicsPage.groupMuteFor = chatNotificationSettings.mute_for;
            }
        }
        onReceivedMessage: {
            if (String(chatId) !== String(forumTopicsPage.chatId)) {
                return;
            }
            var receivedId = String(messageId);
            if (forumTopicsPage.messageIdToShow === receivedId) {
                forumTopicsPage.messageIdToShow = "";
                forumTopicsPage.openTopicById(forumTopicsPage.topicIdOfMessage(message), { messageIdToShow: receivedId });
            } else if (forumTopicsPage.messageIdInTopicToOpen === receivedId) {
                forumTopicsPage.messageIdInTopicToOpen = "";
                forumTopicsPage.openTopicById(forumTopicsPage.topicIdOfMessage(message), {});
            }
        }
    }

    ListModel {
        id: topicsModel
    }

    IrisBackground {}
    AndroidBackground {}

    SilicaListView {
        id: topicsListView
        anchors.fill: parent
        clip: true
        model: topicsModel

        header: PageHeader {
            title: forumTopicsPage.isChoosingTopic ? qsTr("Choose a topic") : (forumTopicsPage.chatInformation.title || "")
            description: forumTopicsPage.isChoosingTopic ? (forumTopicsPage.chatInformation.title || "") : ""
        }

        PullDownMenu {
            MenuItem {
                text: qsTr("Group Info")
                onClicked: pageStack.push(Qt.resolvedUrl("ChatInformationPage.qml"), { "chatInformation": tdLibWrapper.getChat(forumTopicsPage.chatId) })
            }
            MenuItem {
                visible: !forumTopicsPage.isChoosingTopic
                text: qsTr("Mark all topics as read")
                onClicked: forumTopicsPage.markAllTopicsAsRead()
            }
            MenuItem {
                visible: !forumTopicsPage.isChoosingTopic
                text: qsTr("Show all messages in one chat")
                onClicked: forumTopicsPage.openAllMessages()
            }
        }

        onContentYChanged: {
            if (!forumTopicsPage.loading && contentHeight > 0 && contentY - originY + 2 * height > contentHeight) {
                forumTopicsPage.loadMore();
            }
        }

        delegate: PhotoTextsListItem {
            id: topicItem
            // The revision makes this look up the topic again after it has changed
            readonly property var topic: model.revision >= 0 ? forumTopicsPage.topicsById[model.topicId] : undefined
            readonly property var lastMessage: topic.last_message
            readonly property string draftText: Functions.getDraftText(topic.draft_message)
            readonly property bool showDraft: draftText !== "" && (!lastMessage || topic.draft_message.date > lastMessage.date)
            readonly property bool lastMessageFromUser: !!lastMessage && lastMessage.sender_id["@type"] === "messageSenderUser"

            width: topicsListView.width
            pictureThumbnail {
                replacementStringHint: topic.info.is_general ? "#" : topic.info.name
                hasOwnColor: true
                replacementColor: Functions.getForumTopicColor(topic.info)
                highlighted: topicItem.highlighted && !topicItem.menuOpen
            }
            primaryText.text: Emoji.emojify(Functions.enhanceHtmlEntities(topic.info.name) + (topic.info.is_closed ? " 🔒" : ""), Theme.fontSizeMedium)
            prologSecondaryText.text: {
                if (showDraft) {
                    return "<i>" + qsTr("Draft") + "</i>";
                }
                if (!lastMessageFromUser) {
                    return "";
                }
                return String(lastMessage.sender_id.user_id) === String(forumTopicsPage.myUserId)
                        ? qsTr("You")
                        : Emoji.emojify(Functions.enhanceHtmlEntities(Functions.getUserName(tdLibWrapper.getUserInformation(lastMessage.sender_id.user_id))), Theme.fontSizeExtraSmall);
            }
            secondaryText.text: {
                var text = showDraft ? draftText : (lastMessage ? Functions.getMessageText(lastMessage, true, forumTopicsPage.myUserId, false) : "");
                return text !== "" ? Emoji.emojify(Functions.enhanceHtmlEntities(text), Theme.fontSizeExtraSmall)
                                   : "<i>" + qsTr("No message in this topic.") + "</i>";
            }
            isChatListEntry: true
            tertiaryText.text: AndroidTheme.active ? (showDraft ? AndroidTheme.formatListDate(topic.draft_message.date)
                                                                : lastMessage ? AndroidTheme.formatListDate(lastMessage.date) : "")
                             : showDraft ? Functions.getDateTimeElapsed(topic.draft_message.date)
                                         : (lastMessage ? Functions.getDateTimeElapsed(lastMessage.date) : "")
            unreadCount: topic.unread_count
            unreadMentionCount: topic.unread_mention_count
            unreadReactionCount: topic.unread_reaction_count
            isPinned: !!topic.is_pinned
            isMuted: forumTopicsPage.groupMuteFor >= 0 && forumTopicsPage.isMuted(topic)

            menu: ContextMenu {
                MenuItem {
                    visible: topicItem.unreadCount > 0
                    text: qsTr("Mark topic as read")
                    onClicked: forumTopicsPage.markTopicAsRead(topicItem.topic)
                }
                MenuItem {
                    text: topicItem.isMuted ? qsTr("Unmute topic") : qsTr("Mute topic")
                    onClicked: {
                        var notificationSettings = topicItem.topic.notification_settings;
                        notificationSettings.mute_for = topicItem.isMuted ? 0 : 6666666;
                        notificationSettings.use_default_mute_for = false;
                        tdLibWrapper.setForumTopicNotificationSettings(forumTopicsPage.chatId, topicItem.topic.info.forum_topic_id, notificationSettings);
                    }
                }
            }

            onClicked: forumTopicsPage.openTopic(topic)
        }

        ViewPlaceholder {
            enabled: !forumTopicsPage.loading && topicsListView.count === 0
            text: qsTr("No topics found.")
        }

        VerticalScrollDecorator {}
    }

    BusyIndicator {
        anchors.centerIn: parent
        size: BusyIndicatorSize.Large
        running: forumTopicsPage.loading
    }
}
