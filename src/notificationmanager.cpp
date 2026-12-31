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

#include "notificationmanager.h"
#include "gtgramutils.h"
#include "chatmodel.h"
#include <sailfishapp.h>
#include <QListIterator>
#include <QUrl>
#include <QDateTime>
#include <QDBusConnection>
#include <QGuiApplication>
#include <QStandardPaths>

#define DEBUG_MODULE NotificationManager
#include "debuglog.h"

namespace {
    const QString _TYPE("@type");
    const QString TYPE("type");
    const QString ID("id");
    const QString CHAT_ID("chat_id");
    const QString IS_CHANNEL("is_channel");
    const QString TOTAL_COUNT("total_count");
    const QString DATE("date");
    const QString TITLE("title");
    const QString CONTENT("content");
    const QString MESSAGE("message");
    const QString FIRST_NAME("first_name");
    const QString LAST_NAME("last_name");
    const QString SENDER_ID("sender_id");
    const QString USER_ID("user_id");
    const QString PHOTO("photo");
    const QString SMALL("small");
    const QString LOCAL("local");
    const QString IS_DOWNLOADING_COMPLETED("is_downloading_completed");
    const QString PATH("path");
    const QString NOTIFICATIONS("notifications");
    const QString NOTIFICATION_GROUP_ID("notification_group_id");
    const QString ADDED_NOTIFICATIONS("added_notifications");
    const QString REMOVED_NOTIFICATION_IDS("removed_notification_ids");
    const QString NOTIFICATION("notification");
    const QString NOTIFICATION_TYPE_NEW_PUSH_MESSAGE("notificationTypeNewPushMessage");
    const QString MESSAGE_ID("message_id");
    const QString SENDER_NAME("sender_name");
    const QString EMOJI("emoji");
    const QString UNREAD_REACTION_SIGNATURES_SEPARATOR("\n");
    const QString TEXT("text");

    const QString CHAT_TYPE_BASIC_GROUP("chatTypeBasicGroup");
    const QString CHAT_TYPE_SUPERGROUP("chatTypeSupergroup");

    const QString APP_NAME("GTgram");

    // Notification remote actions are dispatched back to us over D-Bus
    const QString DBUS_SERVICE("de.ygriega.gtgram");
    const QString DBUS_PATH("/de/ygriega/gtgram");
    // The emoji sent by the notification's quick-reaction button
    const QString QUICK_REACTION(QString::fromUtf8("\xF0\x9F\x91\x8D")); // thumbs up

    // Notification hints
    const QString HINT_GROUP_ID("x-gtgram.group_id");        // int
    const QString HINT_CHAT_ID("x-gtgram.chat_id");          // qlonglong
    const QString HINT_TOTAL_COUNT("x-gtgram.total_count");  // int
    const QString HINT_REACTION_MESSAGE_ID("x-gtgram.reaction_message_id"); // qlonglong
    const QString HINT_REACTION_SIGNATURES("x-gtgram.reactions");          // QString

    const QString HINT_REMINDER_DUE("x-gtgram.reminder_due");              // qlonglong, ms since epoch

    // With "once per hour" on: how long somebody's further messages stay
    // silent, and how long after the last one a chat left unread alerts again
    const qint64 REPEATED_ALERT_INTERVAL_MS = 60 * 60 * 1000;
    const qint64 REMINDER_DELAY_MS = 20 * 60 * 1000;
    // Reminders that came due while we weren't running wait until TDLib had
    // time to tell which chats were read meanwhile
    const qint64 RESTORED_REMINDER_DELAY_MS = 60 * 1000;

    const QString REACTION_SOURCE_NONE("reactionNotificationSourceNone");
    const QString REACTION_SOURCE_CONTACTS("reactionNotificationSourceContacts");

    const QString HINT_IMAGE_PATH("image-path");                    // QString
    const QString HINT_VIBRA("x-nemo-vibrate");                     // bool
    const QString HINT_SUPPRESS_SOUND("suppress-sound");            // bool
    const QString HINT_DISPLAY_ON("x-nemo-display-on");             // bool
    const QString HINT_VISIBILITY("x-nemo-visibility");             // QString
    const QString HINT_FEEDBACK("x-nemo-feedback");                 // QString
    const QString HINT_PRIORITY("x-nemo-priority");                 // int
    const QString VISIBILITY_PUBLIC("public");

    // The message (or lighter push content) a TDLib notification is about
    QVariantMap getNotificationMessage(const QVariantMap &notification)
    {
        const QVariantMap notificationType(notification.value(TYPE).toMap());
        return notificationType.value(_TYPE).toString() == NOTIFICATION_TYPE_NEW_PUSH_MESSAGE
            ? notificationType : notificationType.value(MESSAGE).toMap();
    }
}

class NotificationManager::ChatInfo
{
public:
    ChatInfo(const QVariantMap &info);

    void setChatInfo(const QVariantMap &info);

public:
    TDLibWrapper::ChatType type;
    bool isChannel;
    QString title;
    QVariantMap photoSmall;
};

NotificationManager::ChatInfo::ChatInfo(const QVariantMap &chatInfo)
{
    setChatInfo(chatInfo);
}

void NotificationManager::ChatInfo::setChatInfo(const QVariantMap &chatInfo)
{
    const QVariantMap chatTypeInformation = chatInfo.value(TYPE).toMap();
    type = TDLibWrapper::chatTypeFromString(chatTypeInformation.value(_TYPE).toString());
    isChannel = chatTypeInformation.value(IS_CHANNEL).toBool();
    title = chatInfo.value(TITLE).toString();
    photoSmall = chatInfo.value(PHOTO).toMap().value(SMALL).toMap();
}

class NotificationManager::NotificationGroup
{
public:
    NotificationGroup(int groupId, qlonglong chatId, int count, Notification *notification);
    NotificationGroup(Notification *notification);
    ~NotificationGroup();

public:
    int notificationGroupId;
    qlonglong chatId;
    int totalCount;
    Notification *nemoNotification;
    // Messages arrived without an alert since the last one that had one
    bool alertWithheld;
    qint64 reminderDue; // ms since epoch, 0 for none
    QMap<int,QVariantMap> activeNotifications;
    QList<int> notificationOrder;
};

NotificationManager::NotificationGroup::NotificationGroup(int group, qlonglong chat, int count, Notification *notification) :
    notificationGroupId(group),
    chatId(chat),
    totalCount(count),
    nemoNotification(notification),
    alertWithheld(false),
    reminderDue(notification->hintValue(HINT_REMINDER_DUE).toLongLong())
{
}

NotificationManager::NotificationGroup::~NotificationGroup()
{
    delete nemoNotification;
}

NotificationManager::NotificationManager(TDLibWrapper *tdLibWrapper, AppSettings *appSettings, MceInterface *mceInterface, ChatModel *chatModel) :
    appIconFile(SailfishApp::pathTo("images/gtgram-notification.png").toLocalFile()),
    alertTimes(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/de.ygriega/gtgram/alerttimes.conf", QSettings::NativeFormat),
    reminderPending(false)
{
    LOG("Initializing...");
    this->tdLibWrapper = tdLibWrapper;
    this->appSettings = appSettings;
    this->mceInterface = mceInterface;
    this->chatModel = chatModel;

    connect(this->tdLibWrapper, SIGNAL(activeNotificationsUpdated(QVariantList)), this, SLOT(handleUpdateActiveNotifications(QVariantList)));
    connect(this->tdLibWrapper, SIGNAL(notificationGroupUpdated(QVariantMap)), this, SLOT(handleUpdateNotificationGroup(QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(notificationUpdated(QVariantMap)), this, SLOT(handleUpdateNotification(QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(newChatDiscovered(QString, QVariantMap)), this, SLOT(handleChatDiscovered(QString, QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(chatTitleUpdated(QString, QString)), this, SLOT(handleChatTitleUpdated(QString, QString)));
    connect(this->tdLibWrapper, SIGNAL(chatPhotoUpdated(qlonglong, QVariantMap)), this, SLOT(handleChatPhotoUpdated(qlonglong, QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(fileUpdated(int, QVariantMap)), this, SLOT(handleFileUpdated(int, QVariantMap)));
    connect(this->tdLibWrapper, SIGNAL(messageUnreadReactionsUpdated(qlonglong, qlonglong, QVariantList)), this, SLOT(handleMessageUnreadReactionsUpdated(qlonglong, qlonglong, QVariantList)));
    connect(this->tdLibWrapper, SIGNAL(reactionNotificationSettingsUpdated(QVariantMap)), this, SLOT(handleReactionNotificationSettingsUpdated(QVariantMap)));

    reminderTimer.setSingleShot(true);
    connect(&reminderTimer, &QTimer::timeout, this, &NotificationManager::showDueReminders);
    connect(this->appSettings, &AppSettings::notificationOncePerHourChanged, this, &NotificationManager::showDueReminders);

    this->controlLedNotification(false);

    // Restore notifications
    QList<QObject*> notifications = Notification::notifications();
    const int n = notifications.count();
    LOG("Found" << n << "existing notifications");
    for (int i = 0; i < n; i++) {
        QObject *notificationObject = notifications.at(i);
        Notification *notification = qobject_cast<Notification *>(notificationObject);
        if (notification) {
            bool groupOk, chatOk, countOk;
            const int groupId = notification->hintValue(HINT_GROUP_ID).toInt(&groupOk);
            const qlonglong chatId = notification->hintValue(HINT_CHAT_ID).toLongLong(&chatOk);
            const int totalCount = notification->hintValue(HINT_TOTAL_COUNT).toInt(&countOk);
            bool reactionOk;
            const qlonglong reactionMessageId = notification->hintValue(HINT_REACTION_MESSAGE_ID).toLongLong(&reactionOk);
            if (chatOk && reactionOk && reactionMessageId) {
                const QPair<qlonglong,qlonglong> key(chatId, reactionMessageId);
                if (!reactionNotifications.contains(key)) {
                    LOG("Restoring reaction notification for message" << reactionMessageId << "chatId" << chatId);
                    notification->setParent(this);
                    reactionNotifications.insert(key, notification);
                    continue;
                }
            }
            if (groupOk && chatOk && countOk && !notificationGroups.contains(groupId)) {
                LOG("Restoring notification group" << groupId << "chatId" << chatId << "count" << totalCount);
                NotificationGroup *group = new NotificationGroup(groupId, chatId, totalCount, notification);
                if (group->reminderDue) {
                    group->reminderDue = qMax(group->reminderDue, QDateTime::currentMSecsSinceEpoch() + RESTORED_REMINDER_DELAY_MS);
                }
                notificationGroups.insert(groupId, group);
                continue;
            }
        }
        delete notificationObject;
    }
    updateReminders();
}

NotificationManager::~NotificationManager()
{
    LOG("Destroying myself...");
    qDeleteAll(chatMap.values());
    qDeleteAll(notificationGroups.values());
    qDeleteAll(reactionNotifications.values());
}

void NotificationManager::handleUpdateActiveNotifications(const QVariantList &notificationGroups)
{
    const int n = notificationGroups.size();
    LOG("Received active notifications, number of groups:" << n);
    for (int i = 0; i < n; i++) {
        const QVariantMap notificationGroupInfo(notificationGroups.at(i).toMap());
        updateNotificationGroup(notificationGroupInfo.value(ID).toInt(),
            notificationGroupInfo.value(CHAT_ID).toLongLong(),
            notificationGroupInfo.value(TOTAL_COUNT).toInt(),
            notificationGroupInfo.value(NOTIFICATIONS).toList());
    }
}

void NotificationManager::handleUpdateNotificationGroup(const QVariantMap &notificationGroupUpdate)
{
    const int notificationGroupId = notificationGroupUpdate.value(NOTIFICATION_GROUP_ID).toInt();
    const int totalCount = notificationGroupUpdate.value(TOTAL_COUNT).toInt();
    LOG("Received notification group update, group ID:" << notificationGroupId << "total count" << totalCount);
    updateNotificationGroup(notificationGroupId,
        notificationGroupUpdate.value(CHAT_ID).toLongLong(), totalCount,
        notificationGroupUpdate.value(ADDED_NOTIFICATIONS).toList(),
        notificationGroupUpdate.value(REMOVED_NOTIFICATION_IDS).toList(),
        appSettings->notificationFeedback());
}

void NotificationManager::updateNotificationGroup(int groupId, qlonglong chatId, int totalCount,
    const QVariantList &addedNotifications, const QVariantList & removedNotificationIds,
    AppSettings::NotificationFeedback feedback)
{
    bool needFeedback = false;
    NotificationGroup* notificationGroup = notificationGroups.value(groupId);

    LOG("Received notification group update, group ID:" << groupId << "total count" << totalCount);
    if (totalCount) {
        if (notificationGroup) {
            // Notification group already exists
            notificationGroup->totalCount = totalCount;
        } else {
            // New notification
            Notification *notification = new Notification(this);
            notification->setCategory("x-nemo.messaging.im");
            notification->setAppName(APP_NAME);
            notification->setAppIcon(appIconFile);
            notification->setIcon(appIconFile);
            notification->setHintValue(HINT_GROUP_ID, groupId);
            notification->setHintValue(HINT_CHAT_ID, chatId);
            notification->setHintValue(HINT_TOTAL_COUNT, totalCount);
            notification->setHintValue(HINT_FEEDBACK, "chat_exists");
            notification->setHintValue(HINT_PRIORITY, 120);
            notificationGroups.insert(groupId, notificationGroup =
                new NotificationGroup(groupId, chatId, totalCount, notification));
        }

        QListIterator<QVariant> addedNotificationIterator(addedNotifications);
        while (addedNotificationIterator.hasNext()) {
            const QVariantMap addedNotification = addedNotificationIterator.next().toMap();
            const int addedId = addedNotification.value(ID).toInt();
            notificationGroup->activeNotifications.insert(addedId, addedNotification);
            // TDLib can announce a notification again that we already have
            if (!notificationGroup->notificationOrder.contains(addedId)) {
                notificationGroup->notificationOrder.append(addedId);
            }
        }

        QListIterator<QVariant> removedNotificationIdsIterator(removedNotificationIds);
        while (removedNotificationIdsIterator.hasNext()) {
            const int removedId = removedNotificationIdsIterator.next().toInt();
            notificationGroup->activeNotifications.remove(removedId);
            notificationGroup->notificationOrder.removeOne(removedId);
        }

        // Make sure that if there's no notifications, order is empty too.
        // That's usually already the case but double-check won't wort. It's cheap.
        if (notificationGroup->activeNotifications.isEmpty()) {
            notificationGroup->notificationOrder.clear();
        }

        // Decide if we need a bzzz
        switch (feedback) {
        case AppSettings::NotificationFeedbackNone:
            break;
        case AppSettings::NotificationFeedbackNew:
            // Non-zero replacesId means that notification has already been published
            needFeedback = !notificationGroup->nemoNotification->replacesId() || notificationGroup->alertWithheld;
            break;
        case AppSettings::NotificationFeedbackAll:
            // Even in this case don't alert the user just about removals
            needFeedback = !addedNotifications.isEmpty();
            break;
        }

        needFeedback = needFeedback && allowAlert(notificationGroup, addedNotifications);

        if (feedback != AppSettings::NotificationFeedbackNone && !addedNotifications.isEmpty()
                && appSettings->notificationOncePerHour()) {
            setReminder(notificationGroup, isShowingChat(notificationGroup)
                ? 0 : QDateTime::currentMSecsSinceEpoch() + REMINDER_DELAY_MS);
        }

        // Publish new or update the existing notification
        LOG("Feedback" << needFeedback);
        publishNotification(notificationGroup, needFeedback);
    } else if (notificationGroup) {
        // No active notifications left in this group
        notificationGroup->nemoNotification->close();
        notificationGroups.remove(groupId);
        delete notificationGroup;
    }
    updateReminders();

    if (notificationGroups.isEmpty()) {
        // No active notifications left at all
        controlLedNotification(false);
    } else if (needFeedback) {
        controlLedNotification(true);
    }
}

void NotificationManager::handleUpdateNotification(const QVariantMap &updatedNotification)
{
    const int groupId = updatedNotification.value(NOTIFICATION_GROUP_ID).toInt();
    const QVariantMap notification = updatedNotification.value(NOTIFICATION).toMap();
    const int notificationId = notification.value(ID).toInt();
    LOG("Received notification update, group ID:" << groupId << "notification ID:" << notificationId);

    NotificationGroup *notificationGroup = notificationGroups.value(groupId);
    if (!notificationGroup) {
        // TDLib only sends single-notification updates for groups that already
        // exist; if we haven't seen the group yet there's nothing to
        // update it into.
        WARN("Notification update for unknown group" << groupId);
        return;
    }

    notificationGroup->activeNotifications.insert(notificationId, notification);
    if (!notificationGroup->notificationOrder.contains(notificationId)) {
        notificationGroup->notificationOrder.append(notificationId);
    }

    bool needFeedback = false;
    switch (appSettings->notificationFeedback()) {
    case AppSettings::NotificationFeedbackNone:
        break;
    case AppSettings::NotificationFeedbackNew:
        needFeedback = !notificationGroup->nemoNotification->replacesId() || notificationGroup->alertWithheld;
        break;
    case AppSettings::NotificationFeedbackAll:
        needFeedback = true;
        break;
    }
    needFeedback = needFeedback && allowAlert(notificationGroup, QVariantList() << notification);

    LOG("Feedback" << needFeedback);
    publishNotification(notificationGroup, needFeedback);
    if (needFeedback) {
        controlLedNotification(true);
    }
}

void NotificationManager::handleChatDiscovered(const QString &chatId, const QVariantMap &chatInformation)
{
    const qlonglong id = chatId.toLongLong();
    ChatInfo *chat = chatMap.value(id);
    if (chat) {
        chat->setChatInfo(chatInformation);
        LOG("Updated chat information" << id << chat->title);
    } else {
        chat = new ChatInfo(chatInformation);
        chatMap.insert(id, chat);
        LOG("New chat" << id << chat->title);
    }
}

void NotificationManager::handleChatTitleUpdated(const QString &chatId, const QString &title)
{
    const qlonglong id = chatId.toLongLong();
    ChatInfo *chat = chatMap.value(id);
    if (chat) {
        LOG("Chat" << id << "title changed to" << title);
        chat->title = title;

        // Silently update notification summary
        const NotificationGroup *group = findGroupForChat(id);
        if (group) {
            LOG("Updating summary for group ID" << group->notificationGroupId);
            publishNotification(group, false);
        }
    }
}

void NotificationManager::handleChatPhotoUpdated(qlonglong chatId, const QVariantMap &photo)
{
    ChatInfo *chat = chatMap.value(chatId);
    if (chat) {
        LOG("Chat" << chatId << "photo changed");
        chat->photoSmall = photo.value(SMALL).toMap();

        // Silently update the notification icon, if there's one showing
        const NotificationGroup *group = findGroupForChat(chatId);
        if (group) {
            LOG("Updating icon for group ID" << group->notificationGroupId);
            publishNotification(group, false);
        }
    }
}

void NotificationManager::handleFileUpdated(int fileId, const QVariantMap &fileInformation)
{
    if (!fileInformation.value(LOCAL).toMap().value(IS_DOWNLOADING_COMPLETED).toBool()) {
        return;
    }
    QMapIterator<qlonglong,ChatInfo*> chatIterator(chatMap);
    while (chatIterator.hasNext()) {
        chatIterator.next();
        ChatInfo *chat = chatIterator.value();
        if (chat->photoSmall.value(ID).toInt() == fileId) {
            LOG("Chat" << chatIterator.key() << "photo download completed");
            chat->photoSmall = fileInformation;

            const NotificationGroup *group = findGroupForChat(chatIterator.key());
            if (group) {
                LOG("Updating icon for group ID" << group->notificationGroupId);
                publishNotification(group, false);
            }
            break;
        }
    }
}

NotificationManager::NotificationGroup *NotificationManager::findGroupForChat(qlonglong chatId) const
{
    QListIterator<NotificationGroup*> groupsIterator(notificationGroups.values());
    while (groupsIterator.hasNext()) {
        NotificationGroup *group = groupsIterator.next();
        if (group->chatId == chatId) {
            return group;
        }
    }
    return Q_NULLPTR;
}

bool NotificationManager::isShowingChat(const NotificationGroup *notificationGroup) const
{
    const QVariantMap message(notificationGroup->notificationOrder.isEmpty() ? QVariantMap()
        : notificationGroup->activeNotifications.value(notificationGroup->notificationOrder.last()).value(TYPE).toMap().value(MESSAGE).toMap());
    return chatModel->isShowingChat(notificationGroup->chatId, message) &&
        qGuiApp->applicationState() == Qt::ApplicationActive;
}

// Whether the notifications may alert the user, given that with "once per hour"
// on the same person only does so once per hour in the same chat.
bool NotificationManager::allowAlert(NotificationGroup *notificationGroup, const QVariantList &notifications)
{
    if (!appSettings->notificationOncePerHour() || isShowingChat(notificationGroup)) {
        // There's no alert for an open chat, so that doesn't start the hour either
        return true;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    // A time in the future means that the clock was set back since
    const auto isRecent = [now](qint64 time) { return time <= now && now - time < REPEATED_ALERT_INTERVAL_MS; };

    bool allowed = false;
    for (const QVariant &notification : notifications) {
        const QVariantMap sender(getNotificationMessage(notification.toMap()).value(SENDER_ID).toMap());
        if (sender.isEmpty()) {
            allowed = true;
            continue;
        }
        const QString key(QString::number(notificationGroup->chatId) + "_" +
            (sender.contains(USER_ID) ? sender.value(USER_ID) : sender.value(CHAT_ID)).toString());
        if (!isRecent(alertTimes.value(key).toLongLong())) {
            allowed = true;
            alertTimes.setValue(key, now);
        }
    }
    if (allowed) {
        for (const QString &key : alertTimes.allKeys()) {
            if (!isRecent(alertTimes.value(key).toLongLong())) {
                alertTimes.remove(key);
            }
        }
    }
    notificationGroup->alertWithheld = !allowed;
    return allowed;
}

bool NotificationManager::isReminderPending() const
{
    return reminderPending;
}

void NotificationManager::setReminder(NotificationGroup *notificationGroup, qint64 due)
{
    notificationGroup->reminderDue = due;
    // Kept with the notification, to find it again after a restart
    notificationGroup->nemoNotification->setHintValue(HINT_REMINDER_DUE, due);
}

void NotificationManager::updateReminders()
{
    qint64 nextDue = 0;
    for (const NotificationGroup *group : notificationGroups) {
        if (group->reminderDue && (!nextDue || group->reminderDue < nextDue)) {
            nextDue = group->reminderDue;
        }
    }
    if (nextDue) {
        reminderTimer.start(int(qBound(qint64(0), nextDue - QDateTime::currentMSecsSinceEpoch(), REMINDER_DELAY_MS)));
    } else {
        reminderTimer.stop();
    }
    if (reminderPending != (nextDue != 0)) {
        reminderPending = (nextDue != 0);
        emit reminderPendingChanged();
    }
}

void NotificationManager::showDueReminders()
{
    const bool enabled = appSettings->notificationOncePerHour()
        && appSettings->notificationFeedback() != AppSettings::NotificationFeedbackNone;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (NotificationGroup *group : notificationGroups) {
        if (!group->reminderDue || (enabled && group->reminderDue > now)) {
            continue;
        }
        setReminder(group, 0);
        // Without an ID, the user has dismissed or opened the notification
        if (enabled && group->nemoNotification->replacesId() && !isShowingChat(group)) {
            LOG("Reminding of unread messages in chat" << group->chatId);
            group->alertWithheld = false;
            publishNotification(group, true);
            controlLedNotification(true);
        }
    }
    updateReminders();
}

void NotificationManager::replyToMessage(const QString &chatId, const QString &messageId, const QString &text)
{
    if (text.trimmed().isEmpty()) {
        LOG("Empty reply, ignoring");
        return;
    }
    const qlonglong chat = chatId.toLongLong();
    const qlonglong message = messageId.toLongLong();
    LOG("Replying to message" << message << "in chat" << chat);
    // TDLib puts the reply into the topic of the message, which needn't be the opened one
    QVariantMap sendOptions;
    sendOptions.insert("ignoreOpenedTopic", true);
    tdLibWrapper->sendTextMessage(chat, text, message, sendOptions);
    // Having answered, we have obviously seen it
    tdLibWrapper->viewMessage(chat, message, true);
}

void NotificationManager::reactToMessage(const QString &chatId, const QString &messageId)
{
    const qlonglong chat = chatId.toLongLong();
    const qlonglong message = messageId.toLongLong();
    // Chats can restrict reactions to a subset, and TDLib rejects anything
    // outside it ("The reaction is not available for the message"), so don't
    // assume the thumbs up is allowed. getChatReactions() is the same source
    // the in-app picker uses. Note getMessageAvailableReactions() is not an
    // option here: its parser still expects the pre-1.8 response shape and
    // yields nothing against the bundled TDLib 1.8.62.
    const QStringList available(tdLibWrapper->getChatReactions(chatId));
    QString reaction(QUICK_REACTION);
    if (!available.isEmpty() && !available.contains(QUICK_REACTION)) {
        // Fall back to whatever this chat does allow rather than failing
        reaction = available.first();
    }
    LOG("Reacting to message" << message << "in chat" << chat << "with" << reaction);
    tdLibWrapper->addMessageReaction(chat, message, reaction);
    tdLibWrapper->viewMessage(chat, message, true);
}

namespace {
    // TDLib reports content it hasn't (or can't) resolve into a full Message
    // as a lightweight notificationTypeNewPushMessage/PushMessageContent pair
    // instead. Render plain text; anything else just falls back to a generic
    // phrase rather than showing nothing.
    QString getPushMessageShortText(const QVariantMap &pushMessageContent)
    {
        const QString contentType(pushMessageContent.value(_TYPE).toString());
        if (contentType == "pushMessageContentText") {
            return pushMessageContent.value(TEXT).toString();
        }
        return NotificationManager::tr("sent you a message");
    }
}

void NotificationManager::publishNotification(const NotificationGroup *notificationGroup, bool needFeedback)
{
    QVariantMap messageMap;
    QVariantMap pushMessage;
    const ChatInfo *chatInformation = chatMap.value(notificationGroup->chatId);
    if (!notificationGroup->notificationOrder.isEmpty()) {
        const int lastNotificationId = notificationGroup->notificationOrder.last();
        const QVariantMap lastNotification(notificationGroup->activeNotifications.value(lastNotificationId));
        const QVariantMap notificationType(lastNotification.value(TYPE).toMap());
        if (notificationType.value(_TYPE).toString() == NOTIFICATION_TYPE_NEW_PUSH_MESSAGE) {
            // No full Message is available for this one (e.g. a reaction) -
            // work off the lighter push content instead.
            pushMessage = notificationType;
        } else {
            messageMap = notificationType.value(MESSAGE).toMap();
        }
    }

    Notification *nemoNotification = notificationGroup->nemoNotification;
    const bool messageIsEmpty = messageMap.isEmpty() && pushMessage.isEmpty();
    if (!messageIsEmpty) {
        if (!messageMap.isEmpty()) {
            nemoNotification->setTimestamp(QDateTime::fromMSecsSinceEpoch(messageMap.value(DATE).toLongLong() * 1000));
        }

        const qlonglong notificationMessageId = !messageMap.isEmpty()
            ? messageMap.value(ID).toLongLong() : pushMessage.value(MESSAGE_ID).toLongLong();
        QVariantList remoteActionArguments;
        remoteActionArguments.append(QString::number(notificationGroup->chatId));
        remoteActionArguments.append(QString::number(notificationMessageId));

        QVariantList remoteActions;
        // Tapping the notification body
        remoteActions.append(Notification::remoteAction("default", "openMessage",
            DBUS_SERVICE, DBUS_PATH, DBUS_SERVICE, "openMessage", remoteActionArguments));
        // Typing straight into the notification. "type": "input" makes Lipstick
        // turn the button into a text field; it travels as its own
        // x-nemo-remote-action-type-reply hint and the typed text is appended
        // to our arguments, which is why replyToMessage takes a third one.
        QVariantMap replyAction(Notification::remoteAction("reply", tr("Reply"),
            DBUS_SERVICE, DBUS_PATH, DBUS_SERVICE, "replyToMessage", remoteActionArguments).toMap());
        replyAction.insert("type", QStringLiteral("input"));
        remoteActions.append(replyAction);
        // One-tap reaction, handled without bringing the app to the foreground
        remoteActions.append(Notification::remoteAction("react", QUICK_REACTION,
            DBUS_SERVICE, DBUS_PATH, DBUS_SERVICE, "reactToMessage", remoteActionArguments));

        nemoNotification->setRemoteActions(remoteActions);
    }

    QString notificationBody;
    const QVariantMap senderInformation = !messageMap.isEmpty()
        ? messageMap.value(SENDER_ID).toMap() : pushMessage.value(SENDER_ID).toMap();
    bool outputMessageCount = notificationGroup->totalCount > 1;
    if (outputMessageCount || messageIsEmpty) {
        // Either we have more than one notification or we have no content to display
        LOG("Group" << notificationGroup->notificationGroupId << "has" << notificationGroup->totalCount << "notifications");
        notificationBody = tr("%Ln unread messages", "", notificationGroup->totalCount);
    }
    if ((!outputMessageCount || appSettings->notificationAlwaysShowPreview()) && !messageIsEmpty) {
        LOG("Group" << notificationGroup->notificationGroupId << "has 1 notification");
        if (outputMessageCount) {
            notificationBody += "; ";
        }
        if (chatInformation && (chatInformation->type == TDLibWrapper::ChatTypeBasicGroup ||
           (chatInformation->type == TDLibWrapper::ChatTypeSupergroup && !chatInformation->isChannel))) {
            // Add author
            QString fullName;
            if (senderInformation.value(_TYPE).toString() == "messageSenderChat") {
                fullName = tdLibWrapper->getChat(senderInformation.value(CHAT_ID).toString()).value(TITLE).toString();
            } else {
                fullName = GTgramUtils::getUserName(tdLibWrapper->getUserInformation(senderInformation.value(USER_ID).toString()));
            }
            if (fullName.trimmed().isEmpty()) {
                // Push-only notifications carry sender_name as
                // a ready-made fallback for exactly this case - when the full
                // user isn't resolved locally yet.
                fullName = pushMessage.value(SENDER_NAME).toString();
            }
            notificationBody += fullName.trimmed() + ": ";
        }
        notificationBody += !messageMap.isEmpty()
            ? GTgramUtils::getMessageShortText(tdLibWrapper, messageMap.value(CONTENT).toMap(), (chatInformation ? chatInformation->isChannel : false), tdLibWrapper->getUserInformation().value(ID).toLongLong(), senderInformation)
            : getPushMessageShortText(pushMessage.value(CONTENT).toMap());
    }

    const QString summary(chatInformation ? chatInformation->title : QString());
    nemoNotification->setBody(notificationBody);
    nemoNotification->setSummary(summary);
    nemoNotification->setHintValue(HINT_VIBRA, needFeedback);
    // Lipstick plays this even if the sound is suppressed
    nemoNotification->setHintValue(HINT_FEEDBACK, needFeedback ? QStringLiteral("chat_exists") : QString());

    // Show the chat's/sender's avatar if we already have it downloaded;
    // otherwise fetch it and update the notification once handleFileUpdated
    // sees it complete (TDLib only hands out file ids, never the file itself).
    QString avatarPath;
    if (chatInformation) {
        const QVariantMap photoLocal = chatInformation->photoSmall.value(LOCAL).toMap();
        if (photoLocal.value(IS_DOWNLOADING_COMPLETED).toBool()) {
            avatarPath = photoLocal.value(PATH).toString();
        } else {
            const int photoFileId = chatInformation->photoSmall.value(ID).toInt();
            if (photoFileId > 0) {
                tdLibWrapper->downloadFile(photoFileId);
            }
        }
    }
    nemoNotification->setHintValue(HINT_IMAGE_PATH, avatarPath);

    // Don't show popup for the currently open chat
    if (!needFeedback || isShowingChat(notificationGroup)) {
        nemoNotification->setHintValue(HINT_SUPPRESS_SOUND, true);
        nemoNotification->setHintValue(HINT_DISPLAY_ON, false);
        nemoNotification->setHintValue(HINT_VISIBILITY, QString());
        nemoNotification->setUrgency(Notification::Low);
    } else {
        if (!appSettings->notificationSuppressContent()) {
            nemoNotification->setPreviewBody(notificationBody);
        } else {
            nemoNotification->setPreviewBody(tr("%Ln unread messages", "", notificationGroup->totalCount));
        }
        nemoNotification->setPreviewSummary(summary);
        nemoNotification->setHintValue(HINT_SUPPRESS_SOUND, !appSettings->notificationSoundsEnabled());
        nemoNotification->setHintValue(HINT_DISPLAY_ON, appSettings->notificationTurnsDisplayOn());
        nemoNotification->setHintValue(HINT_VISIBILITY, VISIBILITY_PUBLIC);
        nemoNotification->setUrgency(Notification::Normal);
    }

    nemoNotification->publish();
}

void NotificationManager::handleReactionNotificationSettingsUpdated(const QVariantMap &settings)
{
    reactionNotificationSource = settings.value("message_reaction_source").toMap().value(_TYPE).toString();
    LOG("Reaction notification source" << reactionNotificationSource);
}

QString NotificationManager::getReactionSenderName(qlonglong chatId, const QVariantMap &senderId) const
{
    QString name;
    if (senderId.value(_TYPE).toString() == "messageSenderChat") {
        name = tdLibWrapper->getChat(senderId.value(CHAT_ID).toString()).value(TITLE).toString();
    } else {
        name = GTgramUtils::getUserName(tdLibWrapper->getUserInformation(senderId.value(USER_ID).toString()));
    }
    if (name.trimmed().isEmpty()) {
        // Not resolved locally - in a private chat the chat title is the sender
        const ChatInfo *chat = chatMap.value(chatId);
        if (chat && chat->type == TDLibWrapper::ChatTypePrivate) {
            name = chat->title;
        }
    }
    return name.trimmed();
}

QString NotificationManager::getChatAvatarPath(qlonglong chatId) const
{
    const ChatInfo *chat = chatMap.value(chatId);
    if (chat) {
        const QVariantMap photoLocal = chat->photoSmall.value(LOCAL).toMap();
        if (photoLocal.value(IS_DOWNLOADING_COMPLETED).toBool()) {
            return photoLocal.value(PATH).toString();
        }
        const int photoFileId = chat->photoSmall.value(ID).toInt();
        if (photoFileId > 0) {
            tdLibWrapper->downloadFile(photoFileId);
        }
    }
    return QString();
}

void NotificationManager::handleMessageUnreadReactionsUpdated(qlonglong chatId, qlonglong messageId, const QVariantList &unreadReactions)
{
    const QPair<qlonglong,qlonglong> key(chatId, messageId);
    Notification *notification = reactionNotifications.value(key);

    // Filter by the account's reaction notification settings, and render
    QStringList signatures;
    QStringList lines;
    if (reactionNotificationSource != REACTION_SOURCE_NONE) {
        QListIterator<QVariant> it(unreadReactions);
        while (it.hasNext()) {
            const QVariantMap unreadReaction(it.next().toMap());
            const QVariantMap senderId(unreadReaction.value("sender_id").toMap());
            if (reactionNotificationSource == REACTION_SOURCE_CONTACTS) {
                if (senderId.value(_TYPE).toString() != "messageSenderUser" ||
                    !tdLibWrapper->getUserInformation(senderId.value(USER_ID).toString()).value("is_contact").toBool()) {
                    continue;
                }
            }
            const QVariantMap reactionType(unreadReaction.value(TYPE).toMap());
            const QString reactionTypeName(reactionType.value(_TYPE).toString());
            QString emoji;
            if (reactionTypeName == "reactionTypeEmoji") {
                emoji = reactionType.value(EMOJI).toString();
            } else if (reactionTypeName == "reactionTypePaid") {
                emoji = QString::fromUtf8("â­"); // star
            }
            const QString senderKey(senderId.value(USER_ID).toString() + senderId.value(CHAT_ID).toString());
            signatures.append(senderKey + ":" + emoji);

            const QString name(getReactionSenderName(chatId, senderId));
            const QString text(emoji.isEmpty()
                ? tr("reacted to your message")
                : tr("reacted %1 to your message").arg(emoji));
            lines.append(name.isEmpty() ? text : name + " " + text);
        }
    }

    if (signatures.isEmpty()) {
        // Read in the app (or nothing we should show) - drop the notification
        if (notification) {
            LOG("Closing reaction notification for message" << messageId << "in chat" << chatId);
            notification->close();
            reactionNotifications.remove(key);
            delete notification;
        }
        return;
    }

    const QStringList previous(notification
        ? notification->hintValue(HINT_REACTION_SIGNATURES).toString().split(UNREAD_REACTION_SIGNATURES_SEPARATOR, QString::SkipEmptyParts)
        : QStringList());
    bool hasNew = false;
    for (const QString &signature : signatures) {
        if (!previous.contains(signature)) {
            hasNew = true;
            break;
        }
    }
    if (!hasNew && previous.size() == signatures.size()) {
        return;
    }

    if (!notification) {
        notification = new Notification(this);
        notification->setCategory("x-nemo.messaging.im");
        notification->setAppName(APP_NAME);
        notification->setAppIcon(appIconFile);
        notification->setIcon(appIconFile);
        notification->setHintValue(HINT_CHAT_ID, chatId);
        notification->setHintValue(HINT_REACTION_MESSAGE_ID, messageId);
        notification->setHintValue(HINT_FEEDBACK, "chat_exists");
        notification->setHintValue(HINT_PRIORITY, 120);
        reactionNotifications.insert(key, notification);
    }
    notification->setHintValue(HINT_REACTION_SIGNATURES, signatures.join(UNREAD_REACTION_SIGNATURES_SEPARATOR));

    QVariantList remoteActionArguments;
    remoteActionArguments.append(QString::number(chatId));
    remoteActionArguments.append(QString::number(messageId));
    QVariantList remoteActions;
    remoteActions.append(Notification::remoteAction("default", "openMessage",
        DBUS_SERVICE, DBUS_PATH, DBUS_SERVICE, "openMessage", remoteActionArguments));
    notification->setRemoteActions(remoteActions);

    const ChatInfo *chat = chatMap.value(chatId);
    const QString summary(chat ? chat->title : QString());
    // Newest last, so the preview shows the most recent reaction
    const QString body(lines.join("\n"));
    notification->setSummary(summary);
    notification->setBody(body);
    notification->setTimestamp(QDateTime::currentDateTime());
    notification->setHintValue(HINT_IMAGE_PATH, getChatAvatarPath(chatId));

    const bool needFeedback = hasNew && appSettings->notificationFeedback() != AppSettings::NotificationFeedbackNone;
    notification->setHintValue(HINT_VIBRA, needFeedback);
    if (!needFeedback || (chatModel->getChatId() == chatId &&
            qGuiApp->applicationState() == Qt::ApplicationActive)) {
        notification->setHintValue(HINT_SUPPRESS_SOUND, true);
        notification->setHintValue(HINT_DISPLAY_ON, false);
        notification->setHintValue(HINT_VISIBILITY, QString());
        notification->setUrgency(Notification::Low);
    } else {
        notification->setPreviewSummary(summary);
        notification->setPreviewBody(appSettings->notificationSuppressContent()
            ? tr("reacted to your message") : lines.last());
        notification->setHintValue(HINT_SUPPRESS_SOUND, !appSettings->notificationSoundsEnabled());
        notification->setHintValue(HINT_DISPLAY_ON, appSettings->notificationTurnsDisplayOn());
        notification->setHintValue(HINT_VISIBILITY, VISIBILITY_PUBLIC);
        notification->setUrgency(Notification::Normal);
    }

    LOG("Publishing reaction notification for message" << messageId << "in chat" << chatId << "feedback" << needFeedback);
    notification->publish();
    if (needFeedback) {
        controlLedNotification(true);
    }
}

void NotificationManager::controlLedNotification(bool enabled)
{
    static const QString PATTERN("PatternCommunicationIM");
    if (enabled) {
        mceInterface->ledPatternActivate(PATTERN);
    } else {
        mceInterface->ledPatternDeactivate(PATTERN);
    }
}
