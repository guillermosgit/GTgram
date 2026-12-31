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

#ifndef CHATLISTMODEL_H
#define CHATLISTMODEL_H

#include <QAbstractListModel>
#include "tdlibwrapper.h"
#include "appsettings.h"

class ChatListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(bool showAllChats READ showAllChats WRITE setShowAllChats NOTIFY showAllChatsChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(bool hasArchivedChats READ hasArchivedChats NOTIFY hasArchivedChatsChanged)

public:

    enum Role {
        RoleDisplay = Qt::DisplayRole,
        RoleChatId,
        RoleChatType,
        RoleGroupId,
        RoleTitle,
        RolePhotoSmall,
        RoleUnreadCount,
        RoleUnreadMentionCount,
        RoleUnreadReactionCount,
        RoleAvailableReactions,
        RoleLastReadInboxMessageId,
        RoleLastMessageSenderId,
        RoleLastMessageDate,
        RoleLastMessageText,
        RoleLastMessageStatus,
        RoleChatMemberStatus,
        RoleSecretChatState,
        RoleIsVerified,
        RoleIsChannel,
        RoleIsMarkedAsUnread,
        RoleIsPinned,
        RoleFilter,
        RoleDraftMessageText,
        RoleDraftMessageDate,
        RoleChatCategory,
        RoleIsArchived,
        RoleChatLists
    };

    ChatListModel(TDLibWrapper *tdLibWrapper, AppSettings *appSettings);
    ~ChatListModel() override;

    QHash<int,QByteArray> roleNames() const Q_DECL_OVERRIDE;
    int rowCount(const QModelIndex &index = QModelIndex()) const Q_DECL_OVERRIDE;
    QVariant data(const QModelIndex &index, int role) const Q_DECL_OVERRIDE;

    Q_INVOKABLE void redrawModel();
    Q_INVOKABLE QVariantMap get(int row);
    Q_INVOKABLE QVariantMap getById(qlonglong chatId);
    Q_INVOKABLE void reset();

    Q_INVOKABLE void calculateUnreadState();

    bool showAllChats() const;
    void setShowAllChats(bool showAll);

    bool hasArchivedChats() const;

    // These take a TDLibWrapper::ChatList value or the ID of a chat folder
    bool isInChatList(int row, int chatListId) const;
    bool isPinnedInChatList(int row, int chatListId) const;
    bool isBeforeInChatList(int row, int otherRow, int chatListId) const;

private slots:
    void handleChatDiscovered(const QString &chatId, const QVariantMap &chatInformation);
    void handleChatLastMessageUpdated(const QString &chatId, const QString &order, const QVariantMap &lastMessage);
    void handleChatOrderUpdated(const QString &chatId, const QString &order);
    void handleChatReadInboxUpdated(const QString &chatId, const QString &lastReadInboxMessageId, int unreadCount);
    void handleChatReadOutboxUpdated(const QString &chatId, const QString &lastReadOutboxMessageId);
    void handleChatPhotoUpdated(qlonglong chatId, const QVariantMap &photo);
    void handleChatPinnedMessageUpdated(qlonglong chatId, qlonglong pinnedMessageId);
    void handleMessageSendSucceeded(qlonglong messageId, qlonglong oldMessageId, const QVariantMap &message);
    void handleChatNotificationSettingsUpdated(const QString &chatId, const QVariantMap &chatNotificationSettings);
    void handleGroupUpdated(qlonglong groupId);
    void handleSecretChatUpdated(qlonglong secretChatId, const QVariantMap &secretChat);
    void handleChatTitleUpdated(const QString &chatId, const QString &title);
    void handleChatPinnedUpdated(qlonglong chatId, bool chatIsPinned);
    void handleChatPositionsUpdated(qlonglong chatId, const QVariantList &positions);
    void handleChatPositionUpdated(qlonglong chatId, const QVariantMap &position);
    void handleChatAddedToList(qlonglong chatId, const QVariantMap &chatList);
    void handleChatRemovedFromList(qlonglong chatId, const QVariantMap &chatList);
    void handleChatIsMarkedAsUnreadUpdated(qlonglong chatId, bool chatIsMarkedAsUnread);
    void handleChatDraftMessageUpdated(qlonglong chatId, const QVariantMap &draftMessage, const QString &order);
    void handleChatUnreadMentionCountUpdated(qlonglong chatId, int unreadMentionCount);
    void handleChatUnreadReactionCountUpdated(qlonglong chatId, int unreadReactionCount);
    void handleChatAvailableReactionsUpdated(qlonglong chatId, const QVariantMap availableReactions);
    void handleRelativeTimeRefreshTimer();
    void handleLastIncomingMessageSearched(qlonglong chatId, bool onlyLocal, bool succeeded, const QVariantList &messages);
    void handleMessagesDeleted(qlonglong chatId, const QList<qlonglong> &messageIds);

signals:
    void countChanged();
    void showAllChatsChanged();
    void hasArchivedChatsChanged();
    void chatChanged(const qlonglong &changedChatId);
    void chatJoined(const qlonglong &chatId, const QString &chatTitle);
    void unreadStateChanged(int unreadMessagesCount, int unreadChatsCount);

private:
    class ChatData;
    void addVisibleChat(ChatData *chat);
    void updateChatVisibility(const TDLibWrapper::Group *group);
    void updateSecretChatVisibility(const QVariantMap secretChatDetails);
    int updateChatOrder(int chatIndex);
    void enableRefreshTimer();
    ChatData *findChat(qlonglong chatId) const;
    void handleChatListsChanged(qlonglong chatId);
    void updateHasArchivedChats();
    void updateLastIncoming(ChatData *chat);
    void updateSortedPosition(ChatData *chat);
    void searchLastIncoming(ChatData *chat);
    void stopSearchingLastIncoming(ChatData *chat);
    void searchNextLastIncoming();

private:
    TDLibWrapper *tdLibWrapper;
    AppSettings *appSettings;
    QTimer *relativeTimeRefreshTimer;
    QList<ChatData*> chatList;
    QHash<qlonglong,int> chatIndexMap;
    QHash<qlonglong,ChatData*> hiddenChats;
    // Chats whose last incoming message has to be looked up in their history. What
    // is on the phone comes first, so that being offline only holds up the others.
    QList<qlonglong> localSearches;
    QList<qlonglong> remoteSearches;
    qlonglong activeLocalSearch;
    qlonglong activeRemoteSearch;
    bool showHiddenChats;
    bool archivedChatsFound;
};

#endif // CHATLISTMODEL_H
