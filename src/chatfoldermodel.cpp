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

#include "chatfoldermodel.h"
#include "chatlistmodel.h"
#include <algorithm>

#define DEBUG_MODULE ChatFolderModel
#include "debuglog.h"

ChatFolderModel::ChatFolderModel(QObject *parent) : TextFilterModel(parent), chatList(TDLibWrapper::ChatListMain)
{
}

int ChatFolderModel::getChatList() const
{
    return chatList;
}

void ChatFolderModel::setChatList(int newChatList)
{
    if (chatList != newChatList) {
        LOG("Showing chat list" << newChatList);
        chatList = newChatList;
        // Two lists have little in common, so don't move rows around one by one
        reset();
        emit chatListChanged();
    }
}

QString ChatFolderModel::getCategory() const
{
    return category;
}

void ChatFolderModel::setCategory(const QString &newCategory)
{
    if (category != newCategory) {
        LOG("Showing chat category" << newCategory);
        category = newCategory;
        reset();
        emit categoryChanged();
    }
}

QVariant ChatFolderModel::data(const QModelIndex &index, int role) const
{
    if (role == ChatListModel::RoleIsPinned) {
        // Every chat list has its own pinned chats
        const ChatListModel *chats = qobject_cast<ChatListModel*>(sourceModel());
        if (chats) {
            return chats->isPinnedInChatList(sourceRow(index.row()), chatList);
        }
    }
    return TextFilterModel::data(index, role);
}

QVector<int> ChatFolderModel::wantedRows() const
{
    QVector<int> wanted;
    const ChatListModel *chats = qobject_cast<ChatListModel*>(sourceModel());
    if (!chats) {
        return wanted;
    }
    const int n = chats->rowCount();
    for (int i = 0; i < n; i++) {
        if (chats->isInChatList(i, chatList)
                && (category.isEmpty() || chats->data(chats->index(i), ChatListModel::RoleChatCategory).toString() == category)
                && matches(i)) {
            wanted.append(i);
        }
    }
    // ChatListModel is already in the order of the main list and the archive
    if (chatList != TDLibWrapper::ChatListMain && chatList != TDLibWrapper::ChatListArchive) {
        const int list = chatList;
        std::sort(wanted.begin(), wanted.end(), [chats, list](int row, int otherRow) {
            return chats->isBeforeInChatList(row, otherRow, list);
        });
    }
    return wanted;
}

bool ChatFolderModel::affectsRows(const QVector<int> &roles) const
{
    return roles.contains(ChatListModel::RoleChatLists)
            || TextFilterModel::affectsRows(roles);
}
