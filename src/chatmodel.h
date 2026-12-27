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

#ifndef CHATMODEL_H
#define CHATMODEL_H

#include <QAbstractListModel>
#include <QTimer>
#include "tdlibwrapper.h"

class ChatModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(qlonglong chatId READ getChatId NOTIFY chatIdChanged)
    Q_PROPERTY(QVariantMap smallPhoto READ smallPhoto NOTIFY smallPhotoChanged)

public:
    ChatModel(TDLibWrapper *tdLibWrapper);
    ~ChatModel() override;

    virtual QHash<int,QByteArray> roleNames() const override;
    virtual int rowCount(const QModelIndex&) const override;
    virtual QVariant data(const QModelIndex &index, int role) const override;

    Q_INVOKABLE void clear(bool contentOnly = false);
    Q_INVOKABLE void initialize(const QVariantMap &chatInformation);
    Q_INVOKABLE void triggerLoadMoreHistory();
    Q_INVOKABLE void triggerLoadHistoryForMessage(qlonglong messageId);
    Q_INVOKABLE void triggerLoadMoreFuture();
    Q_INVOKABLE QVariantMap getChatInformation();
    Q_INVOKABLE QVariantMap getMessage(int index);
    Q_INVOKABLE QVariantList getMessageIdsForAlbum(qlonglong albumId);
    Q_INVOKABLE QVariantList getMessagesForAlbum(qlonglong albumId, int startAt);
    Q_INVOKABLE int getLastReadMessageIndex();
    Q_INVOKABLE void setSearchQuery(const QString newSearchQuery);

    Q_INVOKABLE int getMessageIndex(qlonglong messageId);
    QVariantMap smallPhoto() const;
    qlonglong getChatId() const;
    // False if just another topic of the chat is open than the one the message is in
    bool isShowingChat(qlonglong chatId, const QVariantMap &message) const;

signals:
    void messagesReceived(int modelIndex, int lastReadSentIndex, int totalCount);
    void messagesIncrementalUpdate(int modelIndex, int lastReadSentIndex);
    void newMessageReceived(const QVariantMap &message);
    void unreadCountUpdated(int unreadCount, const QString &lastReadInboxMessageId);
    void lastReadSentMessageUpdated(int lastReadSentIndex);
    void notificationSettingsUpdated();
    void messageUpdated(int modelIndex);
    void smallPhotoChanged();
    void chatIdChanged();
    void pinnedMessageChanged();
    void forumTopicInfoChanged(const QVariantMap &topicInfo);

private slots:
    void handleMessagesReceived(const QVariantList &messages, int totalCount);
    void handleSponsoredMessageReceived(qlonglong chatId, const QVariantMap &sponsoredMessage);
    void handleNewMessageReceived(qlonglong chatId, const QVariantMap &message);
    void handleMessageReceived(qlonglong chatId, qlonglong messageId, const QVariantMap &message);
    void handleChatReadInboxUpdated(const QString &chatId, const QString &lastReadInboxMessageId, int unreadCount);
    void handleChatReadOutboxUpdated(const QString &chatId, const QString &lastReadOutboxMessageId);
    void handleMessageSendSucceeded(qlonglong messageId, qlonglong oldMessageId, const QVariantMap &message);
    void handleChatNotificationSettingsUpdated(const QString &chatId, const QVariantMap &chatNotificationSettings);
    void handleChatPhotoUpdated(qlonglong chatId, const QVariantMap &photo);
    void handleChatPinnedMessageUpdated(qlonglong chatId, qlonglong pinnedMessageId);
    void handleMessageContentUpdated(qlonglong chatId, qlonglong messageId, const QVariantMap &newContent);
    void handleMessageEditedUpdated(qlonglong chatId, qlonglong messageId, int editDate, const QVariantMap &replyMarkup);
    void handleMessageInteractionInfoUpdated(qlonglong chatId, qlonglong messageId, const QVariantMap &updatedInfo);
    void handleMessagesDeleted(qlonglong chatId, const QList<qlonglong> &messageIds);
    void handleForumTopicUpdated(qlonglong chatId, int topicId, const QVariantMap &update);
    void handleForumTopicReceived(qlonglong chatId, const QVariantMap &topic);
    void handleForumTopicInfoUpdated(qlonglong chatId, const QVariantMap &topicInfo);
    void refreshForumTopic();

private:
    class MessageData;
    void requestHistory(qlonglong fromMessageId, int offset = -1);
    bool isInOpenedTopic(const QVariantMap &message) const;
    void removeRange(int firstDeleted, int lastDeleted);
    void insertMessages(const QList<MessageData*> newMessages);
    void appendMessages(const QList<MessageData*> newMessages);
    void prependMessages(const QList<MessageData*> newMessages);
    void updateAlbumMessages(qlonglong albumId, bool checkDeleted);
    void updateAlbumMessages(QList<qlonglong> albumIds, bool checkDeleted);
    void setMessagesAlbum(const QList<MessageData*> newMessages);
    void setMessagesAlbum(MessageData *message);
    QVariantMap enhanceMessage(const QVariantMap &message);
    int calculateLastKnownMessageId();
    int calculateLastReadSentMessageId();
    int calculateScrollPosition(int listInboxPosition);
    bool isMostRecentMessageLoaded();

private:
    TDLibWrapper *tdLibWrapper;
    QList<MessageData*> messages;
    QHash<qlonglong,int> messageIndexMap;
    QHash<qlonglong, QVariantList> albumMessageMap;
    QVariantMap chatInformation;
    qlonglong chatId;
    int forumTopicId; // 0 unless only one topic of the chat is shown
    QTimer forumTopicRefreshTimer;
    bool inReload;
    bool inIncrementalUpdate;
    bool searchModeActive;
    QString searchQuery;
};

#endif // CHATMODEL_H
