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

#include "chatmodel.h"

#include <QListIterator>
#include <QByteArray>
#include <QBitArray>

#define DEBUG_MODULE ChatModel
#include "debuglog.h"

namespace {
    const QString ID("id");
    const QString CONTENT("content");
    const QString CHAT_ID("chat_id");
    const QString DATE("date");
    const QString PHOTO("photo");
    const QString SMALL("small");
    const QString UNREAD_COUNT("unread_count");
    const QString LAST_READ_INBOX_MESSAGE_ID("last_read_inbox_message_id");
    const QString LAST_READ_OUTBOX_MESSAGE_ID("last_read_outbox_message_id");
    const QString SENDER_ID("sender_id");
    const QString USER_ID("user_id");
    const QString MESSAGE_ID("message_id");
    const QString PINNED_MESSAGE_ID("pinned_message_id");
    const QString REPLY_MARKUP("reply_markup");
    const QString EDIT_DATE("edit_date");
    const QString _TYPE("@type");

    // "interaction_info": {
    //     "@type": "messageInteractionInfo",
    //     "forward_count": 0,
    //     "view_count": 47
    // }
    const QString TYPE_MESSAGE_INTERACTION_INFO("messageInteractionInfo");
    const QString MEDIA_ALBUM_ID("media_album_id");
    const QString INTERACTION_INFO("interaction_info");
    const QString VIEW_COUNT("view_count");
    const QString REACTIONS("reactions");
    const QString SCHEDULING_STATE("scheduling_state");

    const QString TYPE_SPONSORED_MESSAGE("sponsoredMessage");

    // "topic_id": {
    //     "@type": "messageTopicForum",
    //     "forum_topic_id": 123
    // }
    const QString TOPIC_ID("topic_id");
    const QString FORUM_TOPIC_ID("forum_topic_id");
    const QString NOTIFICATION_SETTINGS("notification_settings");
    const int GENERAL_FORUM_TOPIC_ID = 1;

    // Older TDLib sent "reactions" as the list of messageReaction objects itself.
    // Newer versions, including the bundled 1.8.62, wrap that list in an object:
    //
    // "reactions": {
    //     "@type": "messageReactions",
    //     "reactions": [ { "@type": "messageReaction", "type": { ... }, "total_count": 1, "is_chosen": true } ],
    //     "are_tags": false
    // }
    const QString TYPE_MESSAGE_REACTIONS("messageReactions");

    QVariantList reactionList(const QVariantMap &interactionInfo)
    {
        const QVariant reactions(interactionInfo.value(REACTIONS));
        const QVariantMap wrapper(reactions.toMap());
        return (wrapper.value(_TYPE).toString() == TYPE_MESSAGE_REACTIONS) ?
            wrapper.value(REACTIONS).toList() : reactions.toList();
    }
}

class ChatModel::MessageData
{
public:
    enum Role {
        RoleDisplay = Qt::DisplayRole,
        RoleMessageId,
        RoleMessageContentType,
        RoleMessageViewCount,
        RoleMessageReactions,
        RoleMessageAlbumEntryFilter,
        RoleMessageAlbumMessageIds,
    };

    enum RoleFlag {
        RoleFlagDisplay = 0x01,
        RoleFlagMessageId = 0x02,
        RoleFlagMessageContentType = 0x04,
        RoleFlagMessageViewCount = 0x08,
        RoleFlagMessageReactions = 0x10,
        RoleFlagMessageAlbumEntryFilter = 0x20,
        RoleFlagMessageAlbumMessageIds = 0x40
    };

    MessageData(const QVariantMap &data, qlonglong msgid);

    static bool lessThan(const MessageData *message1, const MessageData *message2);
    static QVector<int> flagsToRoles(uint flags);

    uint updateMessageData(const QVariantMap &data);
    uint updateContent(const QVariantMap &content);
    uint updateContentType(const QVariantMap &content);
    uint updateEdited(int editDate, const QVariantMap &replyMarkup);
    uint updateViewCount(const QVariantMap &interactionInfo);
    uint updateInteractionInfo(const QVariantMap &interactionInfo);
    uint updateReactions(const QVariantMap &interactionInfo);
    uint updateAlbumEntryFilter(const bool isAlbumChild);
    uint updateAlbumEntryMessageIds(const QVariantList &newAlbumMessageIds);

    QVector<int> diff(const MessageData *message) const;
    QVector<int> setMessageData(const QVariantMap &data);
    QVector<int> setContent(const QVariantMap &content);
    QVector<int> setEdited(int editDate, const QVariantMap &replyMarkup);
    QVector<int> setInteractionInfo(const QVariantMap &interactionInfo);
    QVector<int> setAlbumEntryFilter(bool isAlbumChild);
    QVector<int> setAlbumEntryMessageIds(const QVariantList &newAlbumMessageIds);

    qlonglong senderUserId() const;
    qlonglong senderChatId() const;
    bool senderIsChat() const;

public:
    QVariantMap messageData;
    const qlonglong messageId;
    QString messageType;
    QString messageContentType;
    int viewCount;
    QVariantList reactions;
    bool albumEntryFilter;
    QVariantList albumMessageIds;
};

ChatModel::MessageData::MessageData(const QVariantMap &data, qlonglong msgid) :
    messageData(data),
    messageId(msgid),
    messageType(data.value(_TYPE).toString()),
    messageContentType(data.value(CONTENT).toMap().value(_TYPE).toString()),
    viewCount(data.value(INTERACTION_INFO).toMap().value(VIEW_COUNT).toInt()),
    reactions(reactionList(data.value(INTERACTION_INFO).toMap())),
    albumEntryFilter(false),
    albumMessageIds(QVariantList())
{
}

QVector<int> ChatModel::MessageData::flagsToRoles(uint flags)
{
    QVector<int> roles;
    if (flags & RoleFlagDisplay) {
        roles.append(RoleDisplay);
    }
    if (flags & RoleFlagMessageId) {
        roles.append(RoleMessageId);
    }
    if (flags & RoleFlagMessageContentType) {
        roles.append(RoleMessageContentType);
    }
    if (flags & RoleFlagMessageViewCount) {
        roles.append(RoleMessageViewCount);
    }
    if (flags & RoleFlagMessageReactions) {
        roles.append(RoleMessageReactions);
    }
    if (flags & RoleFlagMessageAlbumEntryFilter) {
        roles.append(RoleMessageAlbumEntryFilter);
    }
    if (flags & RoleFlagMessageAlbumMessageIds) {
        roles.append(RoleMessageAlbumMessageIds);
    }
    return roles;
}

qlonglong ChatModel::MessageData::senderUserId() const
{
    return messageData.value(SENDER_ID).toMap().value(USER_ID).toLongLong();
}

qlonglong ChatModel::MessageData::senderChatId() const
{
    return messageData.value(SENDER_ID).toMap().value(CHAT_ID).toLongLong();
}

bool ChatModel::MessageData::senderIsChat() const
{
    return messageData.value(SENDER_ID).toMap().value(_TYPE).toString() == "messageSenderChat";
}

QVector<int> ChatModel::MessageData::diff(const MessageData *message) const
{
    QVector<int> roles;
    if (message != this) {
        roles.append(RoleDisplay);
        if (message->messageId != messageId) {
            roles.append(RoleMessageId);
        }
        if (message->messageContentType != messageContentType) {
            roles.append(RoleMessageContentType);
        }
        if (message->viewCount != viewCount) {
            roles.append(RoleMessageViewCount);
        }
        if (message->reactions != reactions) {
            roles.append(RoleMessageReactions);
        }
        if (message->albumEntryFilter != albumEntryFilter) {
            roles.append(RoleMessageAlbumEntryFilter);
        }
        if (message->albumMessageIds != albumMessageIds) {
            roles.append(RoleMessageAlbumMessageIds);
        }
    }
    return roles;
}

uint ChatModel::MessageData::updateMessageData(const QVariantMap &data)
{
    messageData = data;
    messageType = data.value(_TYPE).toString();
    return RoleFlagDisplay |
        updateContentType(data.value(CONTENT).toMap()) |
        updateInteractionInfo(data.value(INTERACTION_INFO).toMap());
}

QVector<int> ChatModel::MessageData::setMessageData(const QVariantMap &data)
{
    return flagsToRoles(updateMessageData(data));
}

uint ChatModel::MessageData::updateContentType(const QVariantMap &content)
{
    const QString oldContentType(messageContentType);
    messageContentType = content.value(_TYPE).toString();
    return (oldContentType == messageContentType) ? 0 : RoleFlagMessageContentType;
}

uint ChatModel::MessageData::updateContent(const QVariantMap &content)
{
    messageData.insert(CONTENT, content);
    return RoleFlagDisplay | updateContentType(content);
}

QVector<int> ChatModel::MessageData::setContent(const QVariantMap &content)
{
    return flagsToRoles(updateContent(content));
}

uint ChatModel::MessageData::updateEdited(int editDate, const QVariantMap &replyMarkup)
{
    messageData.insert(EDIT_DATE, editDate);
    messageData.insert(REPLY_MARKUP, replyMarkup);
    return RoleFlagDisplay;
}

QVector<int> ChatModel::MessageData::setEdited(int editDate, const QVariantMap &replyMarkup)
{
    return flagsToRoles(updateEdited(editDate, replyMarkup));
}

uint ChatModel::MessageData::updateViewCount(const QVariantMap &interactionInfo)
{
    const int oldViewCount = viewCount;
    viewCount = interactionInfo.value(VIEW_COUNT).toInt();
    return (viewCount == oldViewCount) ? 0 : RoleFlagMessageViewCount;
}

uint ChatModel::MessageData::updateInteractionInfo(const QVariantMap &interactionInfo)
{
    messageData.insert(INTERACTION_INFO, interactionInfo);
    return RoleFlagDisplay | updateViewCount(interactionInfo) | updateReactions(interactionInfo);
}

uint ChatModel::MessageData::updateReactions(const QVariantMap &interactionInfo)
{
    LOG("Updating reactions...");
    const QVariantList oldReactions = reactions;
    reactions = reactionList(interactionInfo);
    return (reactions == oldReactions) ? 0 : RoleFlagMessageReactions;
}

uint ChatModel::MessageData::updateAlbumEntryFilter(const bool isAlbumChild)
{
    LOG("Updating album filter... for id " << messageId << " value:" << isAlbumChild << "previously" << albumEntryFilter);
    const bool oldAlbumFiltered = albumEntryFilter;
    albumEntryFilter = isAlbumChild;
    return (isAlbumChild == oldAlbumFiltered) ? 0 : RoleFlagMessageAlbumEntryFilter;
}


QVector<int> ChatModel::MessageData::setAlbumEntryFilter(bool isAlbumChild)
{
    LOG("setAlbumEntryFilter");
    return flagsToRoles(updateAlbumEntryFilter(isAlbumChild));
}

uint ChatModel::MessageData::updateAlbumEntryMessageIds(const QVariantList &newAlbumMessageIds)
{
    LOG("Updating albumMessageIds... id" << messageId);
    LOG("  Updating albumMessageIds..." << newAlbumMessageIds << "previously" << albumMessageIds << "same?" << (newAlbumMessageIds == albumMessageIds));
    const QVariantList oldAlbumMessageIds = albumMessageIds;
    albumMessageIds = newAlbumMessageIds;

    LOG("  Updating albumMessageIds... same again?" << (newAlbumMessageIds == oldAlbumMessageIds));
    return (newAlbumMessageIds == oldAlbumMessageIds) ? 0 : RoleFlagMessageAlbumMessageIds;
}

QVector<int> ChatModel::MessageData::setAlbumEntryMessageIds(const QVariantList &newAlbumMessageIds)
{
    return flagsToRoles(updateAlbumEntryMessageIds(newAlbumMessageIds));
}

QVector<int> ChatModel::MessageData::setInteractionInfo(const QVariantMap &info)
{
    return flagsToRoles(updateInteractionInfo(info));
}

bool ChatModel::MessageData::lessThan(const MessageData *message1, const MessageData *message2)
{
    bool message1Sponsored = message1->messageType == TYPE_SPONSORED_MESSAGE;
    bool message2Sponsored = message2->messageType == TYPE_SPONSORED_MESSAGE;
    if (message1Sponsored && message2Sponsored) {
        return message1->messageId < message2->messageId;
    }
    if (message1Sponsored && !message2Sponsored) {
        return false;
    }
    if (!message1Sponsored && message2Sponsored) {
        return true;
    }
    return message1->messageId < message2->messageId;
}

ChatModel::ChatModel(TDLibWrapper *tdLibWrapper) :
    chatId(0),
    forumTopicId(0),
    inReload(false),
    inIncrementalUpdate(false),
    searchModeActive(false)
{
    this->tdLibWrapper = tdLibWrapper;
    connect(this->tdLibWrapper, SIGNAL(messagesReceived(QVariantList, int)), this, SLOT(handleMessagesReceived(QVariantList, int)));
    connect(this->tdLibWrapper, SIGNAL(sponsoredMessageReceived(qlonglong, QVariantMap)), this, SLOT(handleSponsoredMessageReceived(qlonglong, QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(newMessageReceived(qlonglong, QVariantMap)), this, SLOT(handleNewMessageReceived(qlonglong, QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(receivedMessage(qlonglong, qlonglong, QVariantMap)), this, SLOT(handleMessageReceived(qlonglong, qlonglong, QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(chatReadInboxUpdated(QString, QString, int)), this, SLOT(handleChatReadInboxUpdated(QString, QString, int)));
    connect(this->tdLibWrapper, SIGNAL(chatReadOutboxUpdated(QString, QString)), this, SLOT(handleChatReadOutboxUpdated(QString, QString)));
    connect(this->tdLibWrapper, SIGNAL(messageSendSucceeded(qlonglong, qlonglong, QVariantMap)), this, SLOT(handleMessageSendSucceeded(qlonglong, qlonglong, QVariantMap)));
    // A failed message gets a new ID as well, and its sending state changes
    connect(this->tdLibWrapper, SIGNAL(messageSendFailed(qlonglong, qlonglong, QVariantMap, QString)), this, SLOT(handleMessageSendSucceeded(qlonglong, qlonglong, QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(chatNotificationSettingsUpdated(QString, QVariantMap)), this, SLOT(handleChatNotificationSettingsUpdated(QString, QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(chatPhotoUpdated(qlonglong, QVariantMap)), this, SLOT(handleChatPhotoUpdated(qlonglong, QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(chatPinnedMessageUpdated(qlonglong, qlonglong)), this, SLOT(handleChatPinnedMessageUpdated(qlonglong, qlonglong)));
    connect(this->tdLibWrapper, SIGNAL(messageContentUpdated(qlonglong, qlonglong, QVariantMap)), this, SLOT(handleMessageContentUpdated(qlonglong, qlonglong, QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(messageEditedUpdated(qlonglong, qlonglong, int, QVariantMap)), this, SLOT(handleMessageEditedUpdated(qlonglong, qlonglong, int, QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(messageInteractionInfoUpdated(qlonglong, qlonglong, QVariantMap)), this, SLOT(handleMessageInteractionInfoUpdated(qlonglong, qlonglong, QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(messagesDeleted(qlonglong, QList<qlonglong>)), this, SLOT(handleMessagesDeleted(qlonglong, QList<qlonglong>)));
    connect(this->tdLibWrapper, SIGNAL(forumTopicUpdated(qlonglong, int, QVariantMap)), this, SLOT(handleForumTopicUpdated(qlonglong, int, QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(forumTopicReceived(qlonglong, QVariantMap)), this, SLOT(handleForumTopicReceived(qlonglong, QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(forumTopicInfoUpdated(qlonglong, QVariantMap)), this, SLOT(handleForumTopicInfoUpdated(qlonglong, QVariantMap)));

    forumTopicRefreshTimer.setSingleShot(true);
    forumTopicRefreshTimer.setInterval(1000);
    connect(&forumTopicRefreshTimer, SIGNAL(timeout()), this, SLOT(refreshForumTopic()));
}

ChatModel::~ChatModel()
{
    LOG("Destroying myself...");
    qDeleteAll(messages);
}

QHash<int,QByteArray> ChatModel::roleNames() const
{
    QHash<int,QByteArray> roles;
    roles.insert(MessageData::RoleDisplay, "display");
    roles.insert(MessageData::RoleMessageId, "message_id");
    roles.insert(MessageData::RoleMessageContentType, "content_type");
    roles.insert(MessageData::RoleMessageViewCount, "view_count");
    roles.insert(MessageData::RoleMessageReactions, "reactions");
    roles.insert(MessageData::RoleMessageAlbumEntryFilter, "album_entry_filter");
    roles.insert(MessageData::RoleMessageAlbumMessageIds, "album_message_ids");
    return roles;
}

int ChatModel::rowCount(const QModelIndex &) const
{
    return messages.size();
}

QVariant ChatModel::data(const QModelIndex &index, int role) const
{
    const int row = index.row();
    if (row >= 0 && row < messages.size()) {
        const MessageData *message = messages.at(row);
        switch ((MessageData::Role)role) {
        case MessageData::RoleDisplay: return message->messageData;
        case MessageData::RoleMessageId: return message->messageId;
        case MessageData::RoleMessageContentType: return message->messageContentType;
        case MessageData::RoleMessageViewCount: return message->viewCount;
        case MessageData::RoleMessageReactions: return message->reactions;
        case MessageData::RoleMessageAlbumEntryFilter: return message->albumEntryFilter;
        case MessageData::RoleMessageAlbumMessageIds: return message->albumMessageIds;
        }
    }
    return QVariant();
}

void ChatModel::clear(bool contentOnly)
{
    LOG("Clearing chat model");
    inReload = false;
    inIncrementalUpdate = false;
    searchModeActive = false;
    searchQuery.clear();
    if (!messages.isEmpty()) {
        beginResetModel();
        qDeleteAll(messages);
        messages.clear();
        messageIndexMap.clear();
        albumMessageMap.clear();
        endResetModel();
    }

    if (!contentOnly) {
        forumTopicId = 0;
        forumTopicRefreshTimer.stop();
        if (!chatInformation.isEmpty()) {
            chatInformation.clear();
            emit smallPhotoChanged();
        }
        if (chatId) {
            chatId = 0;
            emit chatIdChanged();
        }
    }
}

void ChatModel::initialize(const QVariantMap &chatInformation)
{
    const qlonglong chatId = chatInformation.value(ID).toLongLong();
    LOG("Initializing chat model..." << chatId);
    // Opening a chat straight from another one (e.g. "Next unread chat") skips the
    // clear() that going back through the overview does. A load still in flight for
    // the previous chat would otherwise leave these flags set, so the first history
    // reply of the new chat is treated as an incremental update and the chat page
    // never leaves its loading state.
    inReload = false;
    inIncrementalUpdate = false;
    searchModeActive = false;
    beginResetModel();
    qDeleteAll(messages);
    this->chatInformation = chatInformation;
    this->chatId = chatId;
    // Set by ForumTopicsPage, which also puts the topic's unread count, read positions,
    // draft and notification settings in place of the chat's own ones
    this->forumTopicId = chatInformation.value(FORUM_TOPIC_ID).toInt();
    forumTopicRefreshTimer.stop();
    this->messages.clear();
    this->messageIndexMap.clear();
    this->albumMessageMap.clear();
    this->searchQuery.clear();
    endResetModel();
    emit chatIdChanged();
    emit smallPhotoChanged();
    requestHistory(this->chatInformation.value(LAST_READ_INBOX_MESSAGE_ID).toLongLong());
}

void ChatModel::requestHistory(qlonglong fromMessageId, int offset)
{
    if (forumTopicId) {
        tdLibWrapper->getForumTopicHistory(chatId, forumTopicId, fromMessageId, offset);
    } else {
        tdLibWrapper->getChatHistory(chatId, fromMessageId, offset);
    }
}

bool ChatModel::isInOpenedTopic(const QVariantMap &message) const
{
    if (!forumTopicId) {
        return true;
    }
    const QVariantMap topic(message.value(TOPIC_ID).toMap());
    // Whatever isn't in a topic is part of "General"
    return (topic.contains(FORUM_TOPIC_ID) ? topic.value(FORUM_TOPIC_ID).toInt() : GENERAL_FORUM_TOPIC_ID) == forumTopicId;
}

bool ChatModel::isShowingChat(qlonglong chatId, const QVariantMap &message) const
{
    return this->chatId == chatId && (message.isEmpty() || isInOpenedTopic(message));
}

void ChatModel::triggerLoadHistoryForMessage(qlonglong messageId)
{
    if (!this->inIncrementalUpdate && !messages.isEmpty()) {
        LOG("Trigger loading message with id..." << messageId);
        this->inIncrementalUpdate = true;
        this->requestHistory(messageId);
    }
}

void ChatModel::triggerLoadMoreHistory()
{
    if (!this->inIncrementalUpdate && !messages.isEmpty()) {
        if (searchModeActive) {
            LOG("Trigger loading older found messages...");
            this->inIncrementalUpdate = true;
            this->tdLibWrapper->searchChatMessages(chatId, searchQuery, messages.first()->messageId);
        } else {
            LOG("Trigger loading older history...");
            this->inIncrementalUpdate = true;
            this->requestHistory(messages.first()->messageId);
        }
    }
}

void ChatModel::triggerLoadMoreFuture()
{
    if (!this->inIncrementalUpdate && !messages.isEmpty() && !searchModeActive) {
        LOG("Trigger loading newer future...");
        this->inIncrementalUpdate = true;
        this->requestHistory(messages.last()->messageId, -49);
    }
}

QVariantMap ChatModel::getChatInformation()
{
    return this->chatInformation;
}

QVariantMap ChatModel::getMessage(int index)
{
    if (index >= 0 && index < messages.size()) {
        return messages.at(index)->messageData;
    }
    return QVariantMap();
}

int ChatModel::getMessageIndex(qlonglong messageId)
{
    if (messages.size() == 0) {
        return -1;
    }
    if (messageIndexMap.contains(messageId)) {
        return messageIndexMap.value(messageId);
    }
    return -1;
}

QVariantList ChatModel::getMessageIdsForAlbum(qlonglong albumId)
{
    QVariantList foundMessages;
    if(albumMessageMap.contains(albumId)) { // there should be only one in here
        QHash< qlonglong,  QVariantList >::iterator i = albumMessageMap.find(albumId);
        return i.value();
    }
    return foundMessages;
}

QVariantList ChatModel::getMessagesForAlbum(qlonglong albumId, int startAt)
{
    LOG("getMessagesForAlbumId" << albumId);
    QVariantList messageIds = getMessageIdsForAlbum(albumId);
    int count = messageIds.size();
    if ( count == 0) {
        return messageIds;
    }
    QVariantList foundMessages;
    for (int messageNum = startAt; messageNum < count; ++messageNum) {
        const int position = messageIndexMap.value(messageIds.at(messageNum).toLongLong(), -1);
        if(position >= 0 && position < messages.size()) {
            foundMessages.append(messages.at(position)->messageData);
        } else {
            LOG("Not found in messages: #"<< messageNum);
        }
    }
    return foundMessages;
}

int ChatModel::getLastReadMessageIndex()
{
    LOG("Obtaining last read message index");
    return this->calculateLastKnownMessageId();
}

void ChatModel::setSearchQuery(const QString newSearchQuery)
{
    if (this->searchQuery != newSearchQuery) {
        this->clear(true);
        this->searchQuery = newSearchQuery;
        this->searchModeActive = !this->searchQuery.isEmpty();
        if (this->searchModeActive) {
            this->tdLibWrapper->searchChatMessages(this->chatId, this->searchQuery);
        } else {
            this->requestHistory(this->chatInformation.value(LAST_READ_INBOX_MESSAGE_ID).toLongLong());
        }
    }
}

QVariantMap ChatModel::smallPhoto() const
{
    return chatInformation.value(PHOTO).toMap().value(SMALL).toMap();
}

qlonglong ChatModel::getChatId() const
{
    return chatId;
}

void ChatModel::handleMessagesReceived(const QVariantList &messages, int totalCount)
{
    LOG("Receiving new messages :)" << messages.size());
    LOG("Received while search mode is" << searchModeActive);

    if (messages.size() == 0) {
        LOG("No additional messages loaded, notifying chat UI...");
        this->inReload = false;
        int listInboxPosition = this->calculateLastKnownMessageId();
        int listOutboxPosition = this->calculateLastReadSentMessageId();
        listInboxPosition = this->calculateScrollPosition(listInboxPosition);
        if (this->inIncrementalUpdate) {
            this->inIncrementalUpdate = false;
            emit messagesIncrementalUpdate(listInboxPosition, listOutboxPosition);
        } else {
            emit messagesReceived(listInboxPosition, listOutboxPosition, totalCount);
        }
    } else {
        if (this->isMostRecentMessageLoaded() || this->inIncrementalUpdate) {
            QList<MessageData*> messagesToBeAdded;
            QListIterator<QVariant> messagesIterator(messages);

            while (messagesIterator.hasNext()) {
                const QVariantMap messageData = messagesIterator.next().toMap();
                const qlonglong messageId = messageData.value(ID).toLongLong();
                if (messageId && messageData.value(CHAT_ID).toLongLong() == chatId && isInOpenedTopic(messageData) && !messageIndexMap.contains(messageId)) {
                    LOG("New message will be added:" << messageId);
                    MessageData* message = new MessageData(messageData, messageId);
                    messagesToBeAdded.append(message);
                }
            }

            std::sort(messagesToBeAdded.begin(), messagesToBeAdded.end(), MessageData::lessThan);

            if (!messagesToBeAdded.isEmpty()) {
                insertMessages(messagesToBeAdded);
                setMessagesAlbum(messagesToBeAdded);
            }

            // First call only returns a few messages, we need to get a little more than that...
            if (!messagesToBeAdded.isEmpty() && (messagesToBeAdded.size() + messages.size()) < 10 && !inReload) {
                LOG("Only a few messages received in first call, loading more...");
                this->inReload = true;
                if (this->searchModeActive) {
                    this->tdLibWrapper->searchChatMessages(chatId, searchQuery, messagesToBeAdded.first()->messageId);
                } else {
                    this->requestHistory(messagesToBeAdded.first()->messageId, 0);
                }
            } else {
                LOG("Messages loaded, notifying chat UI...");
                this->inReload = false;
                int listInboxPosition = this->calculateLastKnownMessageId();
                int listOutboxPosition = this->calculateLastReadSentMessageId();
                listInboxPosition = this->calculateScrollPosition(listInboxPosition);
                if (this->inIncrementalUpdate) {
                    this->inIncrementalUpdate = false;
                    emit messagesIncrementalUpdate(listInboxPosition, listOutboxPosition);
                } else {
                    emit messagesReceived(listInboxPosition, listOutboxPosition, totalCount);
                }
            }
        } else {
            // Cleanup... Is that really needed? Well, let's see...
            this->inReload = false;
            this->inIncrementalUpdate = false;
            LOG("New messages in this chat, but not relevant as less recent messages need to be loaded first!");
        }
    }

}

void ChatModel::handleSponsoredMessageReceived(qlonglong chatId, const QVariantMap &sponsoredMessage)
{
    LOG("Handling sponsored message" << chatId);
    if (chatId != this->chatId) {
        // The user has moved on to another chat in the meantime
        return;
    }
    const qlonglong messageId = sponsoredMessage.value(MESSAGE_ID).toLongLong();
    if (messageId && !messageIndexMap.contains(messageId)) {
        LOG("New sponsored message will be added:" << messageId);
        QList<MessageData*> messagesToBeAdded;
        messagesToBeAdded.append(new MessageData(sponsoredMessage, messageId));
        appendMessages(messagesToBeAdded);
    }
}

void ChatModel::handleNewMessageReceived(qlonglong chatId, const QVariantMap &message)
{
    const qlonglong messageId = message.value(ID).toLongLong();
    if (chatId == this->chatId && isInOpenedTopic(message) && !messageIndexMap.contains(messageId)) {
        if (!message.value(SCHEDULING_STATE).toMap().isEmpty()) {
            // A scheduled message is announced like a new one, but only joins the chat once it
            // is actually sent - TDLib then deletes this copy and adds the real message
            LOG("Ignoring scheduled message" << messageId);
            return;
        }
        if (forumTopicId && !message.value("is_outgoing").toBool()) {
            // For topics, TDLib doesn't announce a new unread count
            const int unreadCount = chatInformation.value(UNREAD_COUNT).toInt() + 1;
            chatInformation.insert(UNREAD_COUNT, unreadCount);
            emit unreadCountUpdated(unreadCount, chatInformation.value(LAST_READ_INBOX_MESSAGE_ID).toString());
        }
        if (this->isMostRecentMessageLoaded() && !this->searchModeActive) {
            LOG("New message received for this chat");
            QList<MessageData*> messagesToBeAdded;
            messagesToBeAdded.append(new MessageData(message, messageId));
            insertMessages(messagesToBeAdded);
            setMessagesAlbum(messagesToBeAdded);
            emit newMessageReceived(message);
        } else {
            LOG("New message in this chat, but not relevant as less recent messages need to be loaded first!");
        }
    }
}

void ChatModel::handleMessageReceived(qlonglong chatId, qlonglong messageId, const QVariantMap &message)
{
    if (chatId == this->chatId && messageIndexMap.contains(messageId)) {
        LOG("Received a message that we already know, let's update it!");
        const int position = messageIndexMap.value(messageId);
        const QVector<int> changedRoles(messages.at(position)->setMessageData(message));
        LOG("Message was updated at index" << position);
        const QModelIndex messageIndex(index(position));
        emit dataChanged(messageIndex, messageIndex, changedRoles);
    }
}

void ChatModel::handleChatReadInboxUpdated(const QString &id, const QString &lastReadInboxMessageId, int unreadCount)
{
    if (id.toLongLong() == chatId && !forumTopicId) {
        LOG("Updating chat unread count, unread messages" << unreadCount << ", last read message ID:" << lastReadInboxMessageId);
        this->chatInformation.insert("unread_count", unreadCount);
        this->chatInformation.insert(LAST_READ_INBOX_MESSAGE_ID, lastReadInboxMessageId);
        emit unreadCountUpdated(unreadCount, lastReadInboxMessageId);
    }
}

void ChatModel::handleChatReadOutboxUpdated(const QString &id, const QString &lastReadOutboxMessageId)
{
    if (id.toLongLong() == chatId && !forumTopicId) {
        this->chatInformation.insert(LAST_READ_OUTBOX_MESSAGE_ID, lastReadOutboxMessageId);
        int sentIndex = calculateLastReadSentMessageId();
        LOG("Updating sent message ID, new index" << sentIndex);
        emit lastReadSentMessageUpdated(sentIndex);
    }
}

void ChatModel::handleMessageSendSucceeded(qlonglong messageId, qlonglong oldMessageId, const QVariantMap &message)
{
    LOG("Message send succeeded, new message ID" << messageId << "old message ID" << oldMessageId << ", chat ID" << message.value(CHAT_ID).toString());
    LOG("index map:" << messageIndexMap.contains(oldMessageId) << ", index count:" << messageIndexMap.size() << ", message count:" << messages.size());
    if (this->messageIndexMap.contains(oldMessageId)) {
        LOG("Message was successfully sent" << oldMessageId);
        const int pos = messageIndexMap.take(oldMessageId);
        MessageData* oldMessage = messages.at(pos);
        MessageData* newMessage = new MessageData(message, messageId);
        // Keep the album state of the pending message until the album is rebuilt below,
        // otherwise every photo of a just-sent album pops up as a separate (empty) bubble
        newMessage->albumEntryFilter = oldMessage->albumEntryFilter;
        newMessage->albumMessageIds = oldMessage->albumMessageIds;
        const qlonglong oldAlbumId = oldMessage->messageData.value(MEDIA_ALBUM_ID).toLongLong();
        messages.replace(pos, newMessage);
        messageIndexMap.remove(oldMessageId);
        messageIndexMap.insert(messageId, pos);
        const QVector<int> changedRoles(newMessage->diff(oldMessage));
        delete oldMessage;
        LOG("Message was replaced at index" << pos);
        const QModelIndex messageIndex(index(pos));
        emit dataChanged(messageIndex, messageIndex, changedRoles);
        // The album now knows the message by its new ID (and TDLib may also have
        // given it the server's album ID), so drop the old ID and regroup
        setMessagesAlbum(newMessage);
        if (oldAlbumId != 0) {
            updateAlbumMessages(oldAlbumId, true);
        }
        emit lastReadSentMessageUpdated(calculateLastReadSentMessageId());
        tdLibWrapper->viewMessage(this->chatId, messageId, false);
    }
}

void ChatModel::handleChatNotificationSettingsUpdated(const QString &id, const QVariantMap &chatNotificationSettings)
{
    if (id.toLongLong() == chatId && !forumTopicId) {
        this->chatInformation.insert(NOTIFICATION_SETTINGS, chatNotificationSettings);
        LOG("Notification settings updated");
        emit notificationSettingsUpdated();
    }
}

void ChatModel::handleChatPhotoUpdated(qlonglong id, const QVariantMap &photo)
{
    if (id == chatId) {
        LOG("Chat photo updated" << chatId);
        chatInformation.insert(PHOTO, photo);
        emit smallPhotoChanged();
    }
}

void ChatModel::handleChatPinnedMessageUpdated(qlonglong id, qlonglong pinnedMessageId)
{
    if (id == chatId) {
        LOG("Pinned message updated" << chatId);
        if (forumTopicId) {
            // It may have been pinned in another topic, so look up this topic's own ones
            tdLibWrapper->getChatPinnedMessages(chatId);
            return;
        }
        chatInformation.insert(PINNED_MESSAGE_ID, pinnedMessageId);
        emit pinnedMessageChanged();
    }
}

void ChatModel::handleMessageContentUpdated(qlonglong chatId, qlonglong messageId, const QVariantMap &newContent)
{
    LOG("Message content updated" << chatId << messageId);
    if (chatId == this->chatId && messageIndexMap.contains(messageId)) {
        LOG("We know the message that was updated" << messageId);
        const int pos = messageIndexMap.value(messageId, -1);
        if (pos >= 0) {
            MessageData* messageData = messages.at(pos);
            const QVector<int> changedRoles(messageData->setContent(newContent));
            LOG("Message was updated at index" << pos);
            const QModelIndex messageIndex(index(pos));
            emit dataChanged(messageIndex, messageIndex, changedRoles);
            emit messageUpdated(pos);
        }
    }
}

void ChatModel::handleMessageInteractionInfoUpdated(qlonglong chatId, qlonglong messageId, const QVariantMap &updatedInfo)
{
    if (chatId == this->chatId && messageIndexMap.contains(messageId)) {
        const int pos = messageIndexMap.value(messageId, -1);
        if (pos >= 0) {
            LOG("Message interaction info was updated at index" << pos);
            const QVector<int> changedRoles(messages.at(pos)->setInteractionInfo(updatedInfo));
            const QModelIndex messageIndex(index(pos));
            emit dataChanged(messageIndex, messageIndex, changedRoles);
        }
    }
}

void ChatModel::handleMessageEditedUpdated(qlonglong chatId, qlonglong messageId, int editDate, const QVariantMap &replyMarkup)
{
    LOG("Message edited updated" << chatId << messageId);
    if (chatId == this->chatId && messageIndexMap.contains(messageId)) {
        LOG("We know the message that was updated" << messageId);
        const int pos = messageIndexMap.value(messageId, -1);
        if (pos >= 0) {
            MessageData* messageData = messages.at(pos);
            const QVector<int> changedRoles(messageData->setEdited(editDate, replyMarkup));
            LOG("Message was edited at index" << pos);
            const QModelIndex messageIndex(index(pos));
            emit dataChanged(messageIndex, messageIndex, changedRoles);
            emit messageUpdated(pos);
        }
    }
}

void ChatModel::handleMessagesDeleted(qlonglong chatId, const QList<qlonglong> &messageIds)
{
    LOG("Messages were deleted in a chat" << chatId);
    if (chatId == this->chatId) {
        LOG(messageIds.size() << "messages in this chat were deleted...");

        // The message ids don't have to be sorted, and we may not know all of them
        QList<int> positions;
        for (int i = 0; i < messageIds.size(); i++) {
            const int position = messageIndexMap.value(messageIds.at(i), -1);
            if (position >= 0) {
                positions.append(position);
            }
        }
        std::sort(positions.begin(), positions.end());
        positions.erase(std::unique(positions.begin(), positions.end()), positions.end());

        // Remove contiguous ranges from the end, so that the remaining positions stay valid
        int last = positions.size() - 1;
        while (last >= 0) {
            int first = last;
            while (first > 0 && positions.at(first - 1) == positions.at(first) - 1) {
                first--;
            }
            removeRange(positions.at(first), positions.at(last));
            last = first - 1;
        }
    }
}


void ChatModel::handleForumTopicUpdated(qlonglong chatId, int topicId, const QVariantMap &update)
{
    if (!forumTopicId || chatId != this->chatId || topicId != forumTopicId) {
        return;
    }
    const qlonglong lastReadInboxMessageId = update.value(LAST_READ_INBOX_MESSAGE_ID).toLongLong();
    if (lastReadInboxMessageId > chatInformation.value(LAST_READ_INBOX_MESSAGE_ID).toLongLong()) {
        chatInformation.insert(LAST_READ_INBOX_MESSAGE_ID, lastReadInboxMessageId);
        emit unreadCountUpdated(chatInformation.value(UNREAD_COUNT).toInt(), QString::number(lastReadInboxMessageId));
        // The update doesn't contain the unread count, it has to be asked for. Not each
        // time though, as this happens all the time while scrolling through messages.
        forumTopicRefreshTimer.start();
    }
    const qlonglong lastReadOutboxMessageId = update.value(LAST_READ_OUTBOX_MESSAGE_ID).toLongLong();
    if (lastReadOutboxMessageId > chatInformation.value(LAST_READ_OUTBOX_MESSAGE_ID).toLongLong()) {
        chatInformation.insert(LAST_READ_OUTBOX_MESSAGE_ID, lastReadOutboxMessageId);
        emit lastReadSentMessageUpdated(calculateLastReadSentMessageId());
    }
    const QVariantMap notificationSettings(update.value(NOTIFICATION_SETTINGS).toMap());
    if (!notificationSettings.isEmpty() && notificationSettings != chatInformation.value(NOTIFICATION_SETTINGS).toMap()) {
        chatInformation.insert(NOTIFICATION_SETTINGS, notificationSettings);
        emit notificationSettingsUpdated();
    }
}

void ChatModel::handleForumTopicReceived(qlonglong chatId, const QVariantMap &topic)
{
    if (!forumTopicId || chatId != this->chatId || topic.value("info").toMap().value(FORUM_TOPIC_ID).toInt() != forumTopicId) {
        return;
    }
    const qlonglong lastReadInboxMessageId = qMax(topic.value(LAST_READ_INBOX_MESSAGE_ID).toLongLong(),
        chatInformation.value(LAST_READ_INBOX_MESSAGE_ID).toLongLong());
    const qlonglong lastMessageId = topic.value("last_message").toMap().value(ID).toLongLong();
    // The server may have answered before it noticed that we have read everything
    const int unreadCount = (lastMessageId && lastMessageId <= lastReadInboxMessageId) ? 0 : topic.value(UNREAD_COUNT).toInt();
    LOG("Updating topic unread count" << forumTopicId << unreadCount << lastReadInboxMessageId);
    chatInformation.insert(LAST_READ_INBOX_MESSAGE_ID, lastReadInboxMessageId);
    chatInformation.insert(UNREAD_COUNT, unreadCount);
    emit unreadCountUpdated(unreadCount, QString::number(lastReadInboxMessageId));
}

void ChatModel::handleForumTopicInfoUpdated(qlonglong chatId, const QVariantMap &topicInfo)
{
    if (forumTopicId && chatId == this->chatId && topicInfo.value(FORUM_TOPIC_ID).toInt() == forumTopicId) {
        chatInformation.insert("forum_topic_info", topicInfo);
        emit forumTopicInfoChanged(topicInfo);
    }
}

void ChatModel::refreshForumTopic()
{
    if (forumTopicId) {
        tdLibWrapper->getForumTopic(chatId, forumTopicId);
    }
}

void ChatModel::removeRange(int firstDeleted, int lastDeleted)
{
    if (firstDeleted >= 0 && firstDeleted <= lastDeleted) {
        LOG("Removing range" << firstDeleted << "..." << lastDeleted << "| current messages size" << messages.size());
        beginRemoveRows(QModelIndex(), firstDeleted, lastDeleted);
        QList<qlonglong> rescanAlbumIds;
        for (int i = firstDeleted; i <= lastDeleted; i++) {
            MessageData *message = messages.at(i);
            messageIndexMap.remove(message->messageId);

            qlonglong albumId = message->messageData.value(MEDIA_ALBUM_ID).toLongLong();
            if(albumId != 0 && albumMessageMap.contains(albumId)) {
                rescanAlbumIds.append(albumId);
            }
            delete message;
        }
        messages.erase(messages.begin() + firstDeleted, messages.begin() + (lastDeleted + 1));
        // rebuild following messageIndexMap
        for(int i = firstDeleted; i < messages.size(); ++i) {
            messageIndexMap.insert(messages.at(i)->messageId, i);
        }
        endRemoveRows();

        updateAlbumMessages(rescanAlbumIds, true);
    }
}

void ChatModel::insertMessages(const QList<MessageData*> newMessages)
{
    // Caller ensures that newMessages is not empty
    if (messages.isEmpty()) {
        appendMessages(newMessages);
    } else if (!newMessages.isEmpty()) {
        // There is only an append or a prepend, tertium non datur! (probably ;))
        qlonglong lastKnownId = -1;
        for (int i = (messages.size() - 1); i >= 0; i-- ) {
            const MessageData* message = messages.at(i);
            if (message->messageType != TYPE_SPONSORED_MESSAGE) {
                lastKnownId = message->messageId;
            }
        }
        const qlonglong firstNewId = newMessages.first()->messageId;
        LOG("Inserting messages, last known ID:" << lastKnownId << ", first new ID:" << firstNewId);
        if (lastKnownId < firstNewId) {
            appendMessages(newMessages);
        } else {
            prependMessages(newMessages);
        }
    }
}

void ChatModel::appendMessages(const QList<MessageData*> newMessages)
{
    const int oldSize = messages.size();
    const int count = newMessages.size();
    LOG("Appending" << count << "new messages...");

    beginInsertRows(QModelIndex(), oldSize, oldSize + count - 1);
    messages.append(newMessages);
    for (int i = 0; i < count; i++) {
        // Append new indices to the map
        messageIndexMap.insert(newMessages.at(i)->messageId, oldSize + i);
    }
    endInsertRows();
}

void ChatModel::prependMessages(const QList<MessageData*> newMessages)
{
    const int insertCount = newMessages.size();
    const int totalCount = messages.size() + insertCount;
    LOG("Prepending" << insertCount << "messages...");

    beginInsertRows(QModelIndex(), 0, insertCount - 1);
    // Too bad there's no bulk insert
    messages.reserve(totalCount);
    int i;
    for (i = 0; i < insertCount; i++) {
        MessageData* message = newMessages.at(i);
        messages.insert(i, message);
        messageIndexMap.insert(message->messageId, i);
    }
    // The rest of the map has been damaged too
    for (; i < totalCount; i++) {
        messageIndexMap.insert(messages.at(i)->messageId, i);
    }
    endInsertRows();
}

void ChatModel::updateAlbumMessages(qlonglong albumId, bool checkDeleted)
{
    if(albumMessageMap.contains(albumId)) {
        const QVariantList empty;
        QHash< qlonglong,  QVariantList >::iterator album = albumMessageMap.find(albumId);
        QVariantList messageIds = album.value();
        std::sort(messageIds.begin(), messageIds.end());
        int count;
        // first: clear deleted messageIds:
        if(checkDeleted) {
            QVariantList::iterator it = messageIds.begin();
            while (it != messageIds.end()) {
              if (!messageIndexMap.contains(it->toLongLong())) {
                it = messageIds.erase(it);
              }
              else {
                ++it;
              }
            }
        }
        // second: remaining ones still exist
        count = messageIds.size();
        if(count == 0) {
            albumMessageMap.remove(albumId);
            return;
        } else {
            for (int i = 0; i < count; i++) {
                const int position = messageIndexMap.value(messageIds.at(i).toLongLong(), -1);
                if(position > -1) {
                    // set list for first entry, empty for all others
                    QVector<int> changedRolesFilter;
                    QVector<int> changedRolesIds;

                    QModelIndex messageIndex(index(position));
                    if(i == 0) {
                        changedRolesFilter = messages.at(position)->setAlbumEntryFilter(false);
                        changedRolesIds = messages.at(position)->setAlbumEntryMessageIds(messageIds);
                    } else {
                        changedRolesFilter = messages.at(position)->setAlbumEntryFilter(true);
                        changedRolesIds = messages.at(position)->setAlbumEntryMessageIds(empty);
                    }
                    emit dataChanged(messageIndex, messageIndex, changedRolesIds);
                    emit dataChanged(messageIndex, messageIndex, changedRolesFilter);
                }
            }
        }
        albumMessageMap.insert(albumId, messageIds);
    }
}

void ChatModel::updateAlbumMessages(QList<qlonglong> albumIds, bool checkDeleted)
{
    const int albumsCount = albumIds.size();
    for (int i = 0; i < albumsCount; i++) {
        updateAlbumMessages(albumIds.at(i), checkDeleted);
    }
}

void ChatModel::setMessagesAlbum(const QList<MessageData *> newMessages)
{
    const int count = newMessages.size();
    for (int i = 0; i < count; i++) {
        setMessagesAlbum(newMessages.at(i));
    }
}

void ChatModel::setMessagesAlbum(MessageData *message)
{
    qlonglong albumId = message->messageData.value(MEDIA_ALBUM_ID).toLongLong();
    if (albumId > 0 && (message->messageContentType != "messagePhoto" || message->messageContentType != "messageVideo")) {
        qlonglong messageId = message->messageId;

        if(albumMessageMap.contains(albumId)) {
            // find message id within album:
            QHash< qlonglong,  QVariantList >::iterator i = albumMessageMap.find(albumId);
            if(!i.value().contains(messageId)) {
                i.value().append(messageId);
            }
        } else { // new album id
            albumMessageMap.insert(albumId, QVariantList() << messageId);
        }
        updateAlbumMessages(albumId, false);
    }
}

QVariantMap ChatModel::enhanceMessage(const QVariantMap &message)
{
    QVariantMap enhancedMessage = message;
    if (enhancedMessage.value(CONTENT).toMap().value(_TYPE).toString() == "messageVoiceNote" ) {
        QVariantMap contentMap = enhancedMessage.value(CONTENT).toMap();
        QVariantMap voiceNoteMap = contentMap.value("voice_note").toMap();
        QByteArray waveBytes = QByteArray::fromBase64(voiceNoteMap.value("waveform").toByteArray());
        QBitArray waveBits(waveBytes.count() * 8);

        for (int i = 0; i < waveBytes.count(); i++) {
            for (int b = 0; b < 8; b++) {
                waveBits.setBit( i * 8 + b, waveBytes.at(i) & (1 << (7 - b)) );
            }
        }
        int waveSize = 10;
        int waveformSets = waveBits.size() / waveSize;
        QVariantList decodedWaveform;
        for (int i = 0; i < waveformSets; i++) {
            int waveformHeight = 0;
            for (int j = 0; j < waveSize; j++) {
                waveformHeight = waveformHeight + ( waveBits.at(i * waveSize + j) * (2 ^ (j)) );
            }
            decodedWaveform.append(waveformHeight);
        }
        voiceNoteMap.insert("decoded_voice_note", decodedWaveform);
        contentMap.insert("voice_note", voiceNoteMap);
        enhancedMessage.insert(CONTENT, contentMap);
    }
    return enhancedMessage;
}

int ChatModel::calculateLastKnownMessageId()
{
    LOG("calculateLastKnownMessageId");
    const qlonglong lastKnownMessageId = this->chatInformation.value(LAST_READ_INBOX_MESSAGE_ID).toLongLong();
    LOG("lastKnownMessageId" << lastKnownMessageId);
    const qlonglong myUserId = tdLibWrapper->getUserInformation().value(ID).toLongLong();
    qlonglong lastOwnMessageId = 0;
    for (int i = (messages.size() - 1); i >= 0; i--) {
        MessageData *currentMessage = messages.at(i);
        if (currentMessage->senderUserId() == myUserId) {
            lastOwnMessageId = currentMessage->messageId;
            break;
        }
    }
    LOG("size messageIndexMap" << messageIndexMap.size());
    LOG("contains last read ID?" << messageIndexMap.contains(lastKnownMessageId));
    LOG("contains last own ID?" << messageIndexMap.contains(lastOwnMessageId));
    int listInboxPosition = messageIndexMap.value(lastKnownMessageId, messages.size() - 1);
    int listOwnPosition = messageIndexMap.value(lastOwnMessageId, -1);
    if (listInboxPosition > this->messages.size() - 1 ) {
        listInboxPosition = this->messages.size() - 1;
    }
    if (listOwnPosition > this->messages.size() - 1 ) {
        listOwnPosition = -1;
    }
    LOG("Last known message is at position" << listInboxPosition);
    LOG("Last own message is at position" << listOwnPosition);
    return (listInboxPosition > listOwnPosition) ? listInboxPosition : listOwnPosition;
}

int ChatModel::calculateLastReadSentMessageId()
{
    LOG("calculateLastReadSentMessageId");
    const qlonglong lastReadSentMessageId = this->chatInformation.value(LAST_READ_OUTBOX_MESSAGE_ID).toLongLong();
    LOG("lastReadSentMessageId" << lastReadSentMessageId);
    LOG("size messageIndexMap" << messageIndexMap.size());
    LOG("contains ID?" << messageIndexMap.contains(lastReadSentMessageId));
    const int listOutboxPosition = messageIndexMap.value(lastReadSentMessageId, -1);
    LOG("Last read sent message is at position" << listOutboxPosition);
    emit lastReadSentMessageUpdated(listOutboxPosition);
    return listOutboxPosition;
}

int ChatModel::calculateScrollPosition(int listInboxPosition)
{
    LOG("Calculating new scroll position, current:" << listInboxPosition << ", list size:" << this->messages.size());
    if ((this->messages.size() - 1) > listInboxPosition) {
        return listInboxPosition + 1;
    } else {
        return listInboxPosition;
    }
}

bool ChatModel::isMostRecentMessageLoaded()
{
    // Need to check if we can actually add messages (only possible if the previously latest messages are loaded)
    // Trying with half of the size of an initial list to ensure that everything is there...
    return this->getLastReadMessageIndex() >= this->messages.size() - 25;
}
