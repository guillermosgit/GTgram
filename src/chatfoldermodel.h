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

#ifndef CHATFOLDERMODEL_H
#define CHATFOLDERMODEL_H

#include "textfiltermodel.h"
#include "tdlibwrapper.h"

// Shows one of Telegram's chat lists (the main list, the archive or a chat
// folder) out of ChatListModel, which has the chats of all of them. The text
// filter of the base class applies on top.
class ChatFolderModel : public TextFilterModel
{
    Q_OBJECT
    // A TDLibWrapper::ChatList value or the ID of a chat folder
    Q_PROPERTY(int chatList READ getChatList WRITE setChatList NOTIFY chatListChanged)
    // Value of ChatListModel's "chatcategory" role, or empty to show every chat
    Q_PROPERTY(QString category READ getCategory WRITE setCategory NOTIFY categoryChanged)

public:
    ChatFolderModel(QObject *parent = Q_NULLPTR);

    int getChatList() const;
    void setChatList(int newChatList);

    QString getCategory() const;
    void setCategory(const QString &newCategory);

    QVariant data(const QModelIndex &index, int role) const Q_DECL_OVERRIDE;

signals:
    void chatListChanged();
    void categoryChanged();

protected:
    QVector<int> wantedRows() const Q_DECL_OVERRIDE;
    bool affectsRows(const QVector<int> &roles) const Q_DECL_OVERRIDE;

private:
    int chatList;
    QString category;
};

#endif // CHATFOLDERMODEL_H
