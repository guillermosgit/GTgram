/*
    Copyright (C) 2020-22 Sebastian J. Wolf and other contributors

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

#include "tdlibwrapper.h"
#include "tdlibsecrets.h"
#include "photoconverter.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QProcess>
#include <QTimer>
#include <QSysInfo>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QDBusConnection>
#include <QDBusInterface>
#include <unistd.h>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QRegularExpressionMatchIterator>

#define DEBUG_MODULE TDLibWrapper
#include "debuglog.h"

#define VERSION_NUMBER(x,y,z) \
    ((((x) & 0x3ff) << 20) | (((y) & 0x3ff) << 10) | ((z) & 0x3ff))

namespace {
    const QString STATUS("status");
    const QString ID("id");
    const QString CHAT_ID("chat_id");
    const QString MESSAGE_ID("message_id");
    const QString TYPE("type");
    const QString LAST_NAME("last_name");
    const QString FIRST_NAME("first_name");
    const QString USERNAME("username");
    const QString USERNAMES("usernames");
    const QString EDITABLE_USERNAME("editable_username");
    const QString CONTENT("content");
    const QString VALUE("value");
    const QString CHAT_LIST_TYPE("chat_list_type");
    const QString REPLY_TO_MESSAGE_ID("reply_to_message_id");
    const QString REPLY_TO("reply_to");
    const QString _TYPE("@type");
    const QString _EXTRA("@extra");

    // Keys of the send options map QML passes to the send*Message methods
    const QString SEND_OPTION_SILENT("silent");
    const QString SEND_OPTION_SEND_DATE("sendDate");
    const QString SEND_OPTION_WHEN_ONLINE("whenOnline");

    // The scheduling part of those send options as a TDLib MessageSchedulingState, or an
    // invalid QVariant - JSON null - for a message that goes out right away
    QVariant schedulingState(const QVariantMap &sendOptions)
    {
        QVariantMap state;
        if (sendOptions.value(SEND_OPTION_WHEN_ONLINE).toBool()) {
            state.insert(_TYPE, "messageSchedulingStateSendWhenOnline");
        } else if (sendOptions.value(SEND_OPTION_SEND_DATE).toLongLong() > 0) {
            state.insert(_TYPE, "messageSchedulingStateSendAtDate");
            state.insert("send_date", sendOptions.value(SEND_OPTION_SEND_DATE).toLongLong());
        } else {
            return QVariant();
        }
        return state;
    }
    const QString CHAT_LIST("chat_list");
    const QString CHAT_LIST_MAIN("chatListMain");
    const QString DEFAULT_DISABLE_NOTIFICATION("default_disable_notification");
    const QString CHAT_LIST_ARCHIVE("chatListArchive");
    const QString CHAT_LIST_FOLDER("chatListFolder");
    const QString CHAT_FOLDER_ID("chat_folder_id");
    const QString LOAD_CHAT_LIST("loadChatList");
    const QString CHAT_AVAILABLE_REACTIONS("available_reactions");
    const QString CHAT_AVAILABLE_REACTIONS_ALL("chatAvailableReactionsAll");
    const QString CHAT_AVAILABLE_REACTIONS_SOME("chatAvailableReactionsSome");
    const QString REACTIONS("reactions");
    const QString REACTION_TYPE("reaction_type");
    const QString REACTION_TYPE_EMOJI("reactionTypeEmoji");
    const QString EMOJI("emoji");
    const QString TYPE_MESSAGE_REPLY_TO_MESSAGE("messageReplyToMessage");
    const QString TYPE_INPUT_MESSAGE_REPLY_TO_MESSAGE("inputMessageReplyToMessage");
    const QString TOPIC_ID("topic_id");
    const QString FORUM_TOPIC_ID("forum_topic_id");
    const QString SEND_OPTION_IGNORE_OPENED_TOPIC("ignoreOpenedTopic");

    QVariantMap forumMessageTopic(int topicId)
    {
        QVariantMap topic;
        topic.insert(_TYPE, "messageTopicForum");
        topic.insert(FORUM_TOPIC_ID, topicId);
        return topic;
    }

    QVariantMap buildCallProtocol()
    {
        // Must mirror the versions the bundled tgcalls actually implements
        // (tgcalls::Meta::Versions()), newest first. Advertising versions the
        // runtime cannot instantiate makes TDLib negotiate a protocol we then
        // fail to speak: the call reaches callStateReady and then drops as
        // "disconnected" after ~20s because no compatible instance connects.
        // Capped at 9.0.0 to force the native InstanceV2Impl path (7/8/9)
        // rather than the libwebrtc-based reference impl (10/11).
        QVariantList supportedLibraryVersions;
        supportedLibraryVersions.append(QStringLiteral("9.0.0"));
        supportedLibraryVersions.append(QStringLiteral("8.0.0"));
        supportedLibraryVersions.append(QStringLiteral("7.0.0"));
        supportedLibraryVersions.append(QStringLiteral("5.0.0"));
        supportedLibraryVersions.append(QStringLiteral("2.7.7"));

        QVariantMap callProtocol;
        callProtocol.insert(_TYPE, "callProtocol");
        callProtocol.insert("udp_p2p", true);
        callProtocol.insert("udp_reflector", true);
        callProtocol.insert("min_layer", 65);
        callProtocol.insert("max_layer", 92);
        callProtocol.insert("library_versions", supportedLibraryVersions);
        return callProtocol;
    }

    const QString RULES("rules");
    const QString TYPE_USER_PRIVACY_SETTING_RULES("userPrivacySettingRules");
    const QString TYPE_USER_PRIVACY_SETTING_RULE_ALLOW_ALL("userPrivacySettingRuleAllowAll");
    const QString TYPE_USER_PRIVACY_SETTING_RULE_ALLOW_CONTACTS("userPrivacySettingRuleAllowContacts");
    const QString TYPE_USER_PRIVACY_SETTING_RULE_RESTRICT_ALL("userPrivacySettingRuleRestrictAll");
    const QString TYPE_USER_PRIVACY_SETTING_RULE_RESTRICT_CONTACTS("userPrivacySettingRuleRestrictContacts");

    struct UserPrivacySettingType {
        TDLibWrapper::UserPrivacySetting setting;
        const char *type;
    };
    const UserPrivacySettingType USER_PRIVACY_SETTING_TYPES[] = {
        { TDLibWrapper::SettingAllowCalls, "userPrivacySettingAllowCalls" },
        { TDLibWrapper::SettingAllowChatInvites, "userPrivacySettingAllowChatInvites" },
        { TDLibWrapper::SettingAllowFindingByPhoneNumber, "userPrivacySettingAllowFindingByPhoneNumber" },
        { TDLibWrapper::SettingAllowPeerToPeerCalls, "userPrivacySettingAllowPeerToPeerCalls" },
        { TDLibWrapper::SettingShowBio, "userPrivacySettingShowBio" },
        { TDLibWrapper::SettingShowBirthdate, "userPrivacySettingShowBirthdate" },
        { TDLibWrapper::SettingShowLinkInForwardedMessages, "userPrivacySettingShowLinkInForwardedMessages" },
        { TDLibWrapper::SettingShowPhoneNumber, "userPrivacySettingShowPhoneNumber" },
        { TDLibWrapper::SettingShowProfilePhoto, "userPrivacySettingShowProfilePhoto" },
        { TDLibWrapper::SettingShowStatus, "userPrivacySettingShowStatus" }
    };

    QString userPrivacySettingType(TDLibWrapper::UserPrivacySetting setting)
    {
        for (const UserPrivacySettingType &settingType : USER_PRIVACY_SETTING_TYPES) {
            if (settingType.setting == setting) {
                return settingType.type;
            }
        }
        return QString();
    }

    TDLibWrapper::UserPrivacySetting userPrivacySetting(const QString &type)
    {
        for (const UserPrivacySettingType &settingType : USER_PRIVACY_SETTING_TYPES) {
            if (type == settingType.type) {
                return settingType.setting;
            }
        }
        return TDLibWrapper::SettingUnknown;
    }

    bool isGeneralUserPrivacySettingRule(const QString &type)
    {
        return type == TYPE_USER_PRIVACY_SETTING_RULE_ALLOW_ALL || type == TYPE_USER_PRIVACY_SETTING_RULE_ALLOW_CONTACTS
                || type == TYPE_USER_PRIVACY_SETTING_RULE_RESTRICT_ALL || type == TYPE_USER_PRIVACY_SETTING_RULE_RESTRICT_CONTACTS;
    }

    // TDLib matches the rules in the given order, the first matching one applies and nothing is allowed if none matches.
    // Only the rules for all contacts and all users are reflected here, the others are exceptions for single users,
    // chats, bots or Premium users. "Everyone except contacts" can't be shown, it's closest to "allow all".
    TDLibWrapper::UserPrivacySettingRule appliedUserPrivacySettingRule(const QVariantList &rules)
    {
        bool contactsMatched = false;
        bool contactsAllowed = false;
        for (const QVariant &rule : rules) {
            const QString type = rule.toMap().value(_TYPE).toString();
            if (type == TYPE_USER_PRIVACY_SETTING_RULE_ALLOW_ALL) {
                return TDLibWrapper::RuleAllowAll;
            }
            if (type == TYPE_USER_PRIVACY_SETTING_RULE_RESTRICT_ALL) {
                break;
            }
            if (!contactsMatched && (type == TYPE_USER_PRIVACY_SETTING_RULE_ALLOW_CONTACTS || type == TYPE_USER_PRIVACY_SETTING_RULE_RESTRICT_CONTACTS)) {
                contactsMatched = true;
                contactsAllowed = (type == TYPE_USER_PRIVACY_SETTING_RULE_ALLOW_CONTACTS);
            }
        }
        return contactsAllowed ? TDLibWrapper::RuleAllowContacts : TDLibWrapper::RuleRestrictAll;
    }
}

TDLibWrapper::TDLibWrapper(AppSettings *settings, MceInterface *mce, QObject *parent)
    : QObject(parent)
    , tdLibClient(td_json_client_create())
    , manager(new QNetworkAccessManager(this))
    , networkConfigurationManager(new QNetworkConfigurationManager(this))
    , appSettings(settings)
    , mceInterface(mce)
    , exitAfterClose(false)
    , windowClosed(false)
    , authorizationState(AuthorizationState::Closed)
    , mainChatListPosition(0)
    , versionNumber(0)
    , lastTranslationRequestId(0)
    , joinChatRequested(false)
    , isLoggingOut(false)
    , openedTopicChatId(0)
    , openedTopicId(0)
{
    LOG("Initializing TD Lib...");

    initializeTDLibReceiver();

    QString tdLibDatabaseDirectoryPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/tdlib";
    QDir tdLibDatabaseDirectory(tdLibDatabaseDirectoryPath);
    if (!tdLibDatabaseDirectory.exists()) {
        tdLibDatabaseDirectory.mkpath(tdLibDatabaseDirectoryPath);
    }

    this->dbusInterface = new DBusInterface(this);
    if (this->appSettings->getUseOpenWith()) {
        this->initializeOpenWith();
    } else {
        this->removeOpenWith();
    }

    connect(&emojiSearchWorker, SIGNAL(searchCompleted(QString, QVariantList)), this, SLOT(handleEmojiSearchCompleted(QString, QVariantList)));

    connect(this->appSettings, SIGNAL(useOpenWithChanged()), this, SLOT(handleOpenWithChanged()));
    connect(this->appSettings, SIGNAL(storageOptimizerChanged()), this, SLOT(handleStorageOptimizerChanged()));
    connect(qGuiApp, SIGNAL(applicationStateChanged(Qt::ApplicationState)), this, SLOT(handleApplicationStateChanged(Qt::ApplicationState)));
    connect(networkConfigurationManager, SIGNAL(configurationChanged(QNetworkConfiguration)), this, SLOT(handleNetworkConfigurationChanged(QNetworkConfiguration)));

    this->setLogVerbosityLevel();
    this->setOptionInteger("notification_group_count_max", 5);
}

TDLibWrapper::~TDLibWrapper()
{
    LOG("Destroying TD Lib...");
    this->tdLibReceiver->setActive(false);
    while (this->tdLibReceiver->isRunning()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 1000);
    }
    qDeleteAll(basicGroups.values());
    qDeleteAll(superGroups.values());
    td_json_client_destroy(this->tdLibClient);
}

void TDLibWrapper::initializeTDLibReceiver() {
    this->tdLibReceiver = new TDLibReceiver(this->tdLibClient, this);
    connect(this->tdLibReceiver, SIGNAL(versionDetected(QString)), this, SLOT(handleVersionDetected(QString)));
    connect(this->tdLibReceiver, SIGNAL(authorizationStateChanged(QString, QVariantMap)), this, SLOT(handleAuthorizationStateChanged(QString, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(optionUpdated(QString, QVariant)), this, SLOT(handleOptionUpdated(QString, QVariant)));
    connect(this->tdLibReceiver, SIGNAL(connectionStateChanged(QString)), this, SLOT(handleConnectionStateChanged(QString)));
    connect(this->tdLibReceiver, SIGNAL(userUpdated(QVariantMap)), this, SLOT(handleUserUpdated(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(userStatusUpdated(QString, QVariantMap)), this, SLOT(handleUserStatusUpdated(QString, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(fileUpdated(QVariantMap)), this, SLOT(handleFileUpdated(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(newChatDiscovered(QVariantMap)), this, SLOT(handleNewChatDiscovered(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(unreadMessageCountUpdated(QVariantMap)), this, SLOT(handleUnreadMessageCountUpdated(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(unreadChatCountUpdated(QVariantMap)), this, SLOT(handleUnreadChatCountUpdated(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(chatLastMessageUpdated(QString, QString, QVariantMap)), this, SIGNAL(chatLastMessageUpdated(QString, QString, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(chatOrderUpdated(QString, QString)), this, SIGNAL(chatOrderUpdated(QString, QString)));
    connect(this->tdLibReceiver, SIGNAL(chatReadInboxUpdated(QString, QString, int)), this, SIGNAL(chatReadInboxUpdated(QString, QString, int)));
    connect(this->tdLibReceiver, SIGNAL(chatReadOutboxUpdated(QString, QString)), this, SIGNAL(chatReadOutboxUpdated(QString, QString)));
    connect(this->tdLibReceiver, SIGNAL(chatAvailableReactionsUpdated(qlonglong, QVariantMap)), this, SLOT(handleAvailableReactionsUpdated(qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(basicGroupUpdated(qlonglong, QVariantMap)), this, SLOT(handleBasicGroupUpdated(qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(superGroupUpdated(qlonglong, QVariantMap)), this, SLOT(handleSuperGroupUpdated(qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(chatOnlineMemberCountUpdated(QString, int)), this, SIGNAL(chatOnlineMemberCountUpdated(QString, int)));
    connect(this->tdLibReceiver, SIGNAL(messagesReceived(QVariantList, int)), this, SIGNAL(messagesReceived(QVariantList, int)));
    connect(this->tdLibReceiver, &TDLibReceiver::lastIncomingMessageSearched, this, &TDLibWrapper::lastIncomingMessageSearched);
    connect(this->tdLibReceiver, SIGNAL(sponsoredMessageReceived(qlonglong, QVariantMap)), this, SLOT(handleSponsoredMessage(qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(messageLinkInfoReceived(QString, QVariantMap, QString)), this, SIGNAL(messageLinkInfoReceived(QString, QVariantMap, QString)));
    connect(this->tdLibReceiver, SIGNAL(newMessageReceived(qlonglong, QVariantMap)), this, SIGNAL(newMessageReceived(qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(messageInformation(qlonglong, qlonglong, QVariantMap)), this, SLOT(handleMessageInformation(qlonglong, qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(messagePropertiesReceived(qlonglong, qlonglong, QVariantMap)), this, SIGNAL(messagePropertiesReceived(qlonglong, qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(messageTranslated(int, QVariantMap)), this, SIGNAL(messageTranslated(int, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(speechRecognitionTrialUpdated(QVariantMap)), this, SLOT(handleSpeechRecognitionTrialUpdated(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(scheduledMessagesReceived(qlonglong, QVariantList)), this, SIGNAL(scheduledMessagesReceived(qlonglong, QVariantList)));
    connect(this->tdLibReceiver, SIGNAL(pinnedMessagesReceived(qlonglong, QVariantList)), this, SIGNAL(pinnedMessagesReceived(qlonglong, QVariantList)));
    connect(this->tdLibReceiver, SIGNAL(sharedMessagesReceived(qlonglong, QString, QVariantList, int, qlonglong)), this, SIGNAL(sharedMessagesReceived(qlonglong, QString, QVariantList, int, qlonglong)));
    connect(this->tdLibReceiver, SIGNAL(chatSearchResultsReceived(qlonglong, int, QVariantList, int)), this, SIGNAL(chatSearchResultsReceived(qlonglong, int, QVariantList, int)));
    connect(this->tdLibReceiver, SIGNAL(chatMediaReceived(qlonglong, QString, QVariantList)), this, SIGNAL(chatMediaReceived(qlonglong, QString, QVariantList)));
    connect(this->tdLibReceiver, SIGNAL(forumTopicsReceived(qlonglong, QVariantList, int, QVariantMap)), this, SIGNAL(forumTopicsReceived(qlonglong, QVariantList, int, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(forumTopicReceived(qlonglong, QVariantMap)), this, SIGNAL(forumTopicReceived(qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(forumTopicUpdated(qlonglong, int, QVariantMap)), this, SIGNAL(forumTopicUpdated(qlonglong, int, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(forumTopicInfoUpdated(qlonglong, QVariantMap)), this, SIGNAL(forumTopicInfoUpdated(qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(chatViewAsTopicsUpdated(qlonglong, bool)), this, SLOT(handleChatViewAsTopicsUpdated(qlonglong, bool)));
    connect(this->tdLibReceiver, SIGNAL(messageSendSucceeded(qlonglong, qlonglong, QVariantMap)), this, SIGNAL(messageSendSucceeded(qlonglong, qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(messageSendFailed(qlonglong, qlonglong, QVariantMap, QString)), this, SIGNAL(messageSendFailed(qlonglong, qlonglong, QVariantMap, QString)));
    connect(this->tdLibReceiver, SIGNAL(activeNotificationsUpdated(QVariantList)), this, SIGNAL(activeNotificationsUpdated(QVariantList)));
    connect(this->tdLibReceiver, SIGNAL(notificationGroupUpdated(QVariantMap)), this, SIGNAL(notificationGroupUpdated(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(notificationUpdated(QVariantMap)), this, SIGNAL(notificationUpdated(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(messageUnreadReactionsUpdated(qlonglong, qlonglong, QVariantList)), this, SIGNAL(messageUnreadReactionsUpdated(qlonglong, qlonglong, QVariantList)));
    connect(this->tdLibReceiver, SIGNAL(reactionNotificationSettingsUpdated(QVariantMap)), this, SIGNAL(reactionNotificationSettingsUpdated(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(chatNotificationSettingsUpdated(QString, QVariantMap)), this, SIGNAL(chatNotificationSettingsUpdated(QString, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(messageContentUpdated(qlonglong, qlonglong, QVariantMap)), this, SIGNAL(messageContentUpdated(qlonglong, qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(messagesDeleted(qlonglong, QList<qlonglong>)), this, SIGNAL(messagesDeleted(qlonglong, QList<qlonglong>)));
    connect(this->tdLibReceiver, SIGNAL(chats(QVariantMap)), this, SIGNAL(chatsReceived(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(chat(QVariantMap)), this, SLOT(handleChatReceived(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(secretChat(qlonglong, QVariantMap)), this, SLOT(handleSecretChatReceived(qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(secretChatUpdated(qlonglong, QVariantMap)), this, SLOT(handleSecretChatUpdated(qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(recentStickersUpdated(QVariantList)), this, SIGNAL(recentStickersUpdated(QVariantList)));
    connect(this->tdLibReceiver, SIGNAL(stickers(QVariantList)), this, SIGNAL(stickersReceived(QVariantList)));
    connect(this->tdLibReceiver, SIGNAL(customEmojiStickers(QVariantList, bool)), this, SIGNAL(customEmojiStickersReceived(QVariantList, bool)));
    connect(this->tdLibReceiver, SIGNAL(animations(QVariantList)), this, SIGNAL(savedAnimationsReceived(QVariantList)));
    connect(this->tdLibReceiver, SIGNAL(installedStickerSetsUpdated(QVariantList)), this, SIGNAL(installedStickerSetsUpdated(QVariantList)));
    connect(this->tdLibReceiver, SIGNAL(stickerSets(QVariantList)), this, SLOT(handleStickerSets(QVariantList)));
    connect(this->tdLibReceiver, SIGNAL(stickerSet(QVariantMap)), this, SIGNAL(stickerSetReceived(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(chatMembers(QString, QVariantList, int)), this, SIGNAL(chatMembersReceived(QString, QVariantList, int)));
    connect(this->tdLibReceiver, SIGNAL(userFullInfo(QVariantMap)), this, SIGNAL(userFullInfoReceived(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(userFullInfoUpdated(QString, QVariantMap)), this, SIGNAL(userFullInfoUpdated(QString, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(basicGroupFullInfo(QString, QVariantMap)), this, SIGNAL(basicGroupFullInfoReceived(QString, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(basicGroupFullInfoUpdated(QString, QVariantMap)), this, SIGNAL(basicGroupFullInfoUpdated(QString, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(supergroupFullInfo(QString, QVariantMap)), this, SIGNAL(supergroupFullInfoReceived(QString, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(supergroupFullInfoUpdated(QString, QVariantMap)), this, SIGNAL(supergroupFullInfoUpdated(QString, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(userProfilePhotos(QString, QVariantList, int)), this, SIGNAL(userProfilePhotosReceived(QString, QVariantList, int)));
    connect(this->tdLibReceiver, SIGNAL(chatPermissionsUpdated(QString, QVariantMap)), this, SIGNAL(chatPermissionsUpdated(QString, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(chatHasScheduledMessagesUpdated(QString, bool)), this, SIGNAL(chatHasScheduledMessagesUpdated(QString, bool)));
    connect(this->tdLibReceiver, SIGNAL(chatPhotoUpdated(qlonglong, QVariantMap)), this, SIGNAL(chatPhotoUpdated(qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(chatTitleUpdated(QString, QString)), this, SIGNAL(chatTitleUpdated(QString, QString)));
    connect(this->tdLibReceiver, SIGNAL(chatPinnedUpdated(qlonglong, bool)), this, SIGNAL(chatPinnedUpdated(qlonglong, bool)));
    connect(this->tdLibReceiver, SIGNAL(chatPositionsUpdated(qlonglong, QVariantList)), this, SIGNAL(chatPositionsUpdated(qlonglong, QVariantList)));
    connect(this->tdLibReceiver, SIGNAL(chatPositionUpdated(qlonglong, QVariantMap)), this, SIGNAL(chatPositionUpdated(qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(chatAddedToList(qlonglong, QVariantMap)), this, SIGNAL(chatAddedToList(qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(chatRemovedFromList(qlonglong, QVariantMap)), this, SIGNAL(chatRemovedFromList(qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(chatFoldersUpdated(QVariantList, int)), this, SLOT(handleChatFoldersUpdated(QVariantList, int)));
    connect(this->tdLibReceiver, SIGNAL(chatPinnedMessageUpdated(qlonglong, qlonglong)), this, SIGNAL(chatPinnedMessageUpdated(qlonglong, qlonglong)));
    connect(this->tdLibReceiver, SIGNAL(messageIsPinnedUpdated(qlonglong, qlonglong, bool)), this, SLOT(handleMessageIsPinnedUpdated(qlonglong, qlonglong, bool)));
    connect(this->tdLibReceiver, SIGNAL(usersReceived(QString, QVariantList, int)), this, SIGNAL(usersReceived(QString, QVariantList, int)));
    connect(this->tdLibReceiver, SIGNAL(messageSendersReceived(QString, QVariantList, int)), this, SIGNAL(messageSendersReceived(QString, QVariantList, int)));
    connect(this->tdLibReceiver, SIGNAL(chatActionUpdated(qlonglong, int, QVariantMap, QString)), this, SLOT(handleChatActionUpdated(qlonglong, int, QVariantMap, QString)));
    connect(this->tdLibReceiver, SIGNAL(errorReceived(int, QString, QString)), this, SLOT(handleErrorReceived(int, QString, QString)));
    connect(this->tdLibReceiver, SIGNAL(contactsImported(QVariantList, QVariantList)), this, SIGNAL(contactsImported(QVariantList, QVariantList)));
    connect(this->tdLibReceiver, SIGNAL(messageEditedUpdated(qlonglong, qlonglong, int, QVariantMap)), this, SIGNAL(messageEditedUpdated(qlonglong, qlonglong, int, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(chatIsMarkedAsUnreadUpdated(qlonglong, bool)), this, SIGNAL(chatIsMarkedAsUnreadUpdated(qlonglong, bool)));
    connect(this->tdLibReceiver, SIGNAL(chatDraftMessageUpdated(qlonglong, QVariantMap, QString)), this, SLOT(handleChatDraftMessageUpdated(qlonglong, QVariantMap, QString)));
    connect(this->tdLibReceiver, SIGNAL(chatDefaultDisableNotificationUpdated(qlonglong, bool)), this, SLOT(handleChatDefaultDisableNotificationUpdated(qlonglong, bool)));
    connect(this->tdLibReceiver, SIGNAL(inlineQueryResults(QString, QString, QVariantList, QString, QString, QString)), this, SIGNAL(inlineQueryResults(QString, QString, QVariantList, QString, QString, QString)));
    connect(this->tdLibReceiver, SIGNAL(callbackQueryAnswer(QString, bool, QString)), this, SIGNAL(callbackQueryAnswer(QString, bool, QString)));
    connect(this->tdLibReceiver, SIGNAL(userPrivacySettingRules(QVariantMap)), this, SLOT(handleUserPrivacySettingRules(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(userPrivacySettingRulesUpdated(QVariantMap)), this, SLOT(handleUpdatedUserPrivacySettingRules(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(messageInteractionInfoUpdated(qlonglong, qlonglong, QVariantMap)), this, SIGNAL(messageInteractionInfoUpdated(qlonglong, qlonglong, QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(okReceived(QString)), this, SLOT(handleOkReceived(QString)));
    connect(this->tdLibReceiver, SIGNAL(sessionsReceived(int, QVariantList)), this, SIGNAL(sessionsReceived(int, QVariantList)));
    connect(this->tdLibReceiver, SIGNAL(availableReactionsReceived(qlonglong, QStringList)), this, SIGNAL(availableReactionsReceived(qlonglong, QStringList)));
    connect(this->tdLibReceiver, SIGNAL(chatUnreadMentionCountUpdated(qlonglong, int)), this, SIGNAL(chatUnreadMentionCountUpdated(qlonglong, int)));
    connect(this->tdLibReceiver, SIGNAL(chatUnreadReactionCountUpdated(qlonglong, int)), this, SIGNAL(chatUnreadReactionCountUpdated(qlonglong, int)));
    connect(this->tdLibReceiver, SIGNAL(activeEmojiReactionsUpdated(QStringList)), this, SLOT(handleActiveEmojiReactionsUpdated(QStringList)));
    connect(this->tdLibReceiver, SIGNAL(callUpdated(QVariantMap)), this, SIGNAL(callUpdated(QVariantMap)));
    connect(this->tdLibReceiver, SIGNAL(callSignalingDataReceived(qlonglong, QByteArray)), this, SIGNAL(callSignalingDataReceived(qlonglong, QByteArray)));

    this->tdLibReceiver->start();
}

void TDLibWrapper::sendRequest(const QVariantMap &requestObject)
{
    if (this->isLoggingOut) {
        LOG("Sending request to TD Lib skipped as logging out is in progress, object type name:" << requestObject.value(_TYPE).toString());
        return;
    }
    LOG("Sending request to TD Lib, object type name:" << requestObject.value(_TYPE).toString());
    QJsonDocument requestDocument = QJsonDocument::fromVariant(requestObject);
    VERBOSE(requestDocument.toJson().constData());
    td_json_client_send(this->tdLibClient, requestDocument.toJson().constData());
}

QString TDLibWrapper::getVersion()
{
    return this->versionString;
}

TDLibWrapper::AuthorizationState TDLibWrapper::getAuthorizationState()
{
    return this->authorizationState;
}

QVariantMap TDLibWrapper::getAuthorizationStateData()
{
    return this->authorizationStateData;
}

TDLibWrapper::ConnectionState TDLibWrapper::getConnectionState()
{
    return this->connectionState;
}

void TDLibWrapper::setAuthenticationPhoneNumber(const QString &phoneNumber)
{
    LOG("Set authentication phone number " << phoneNumber);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setAuthenticationPhoneNumber");
    requestObject.insert("phone_number", phoneNumber);
    QVariantMap phoneNumberSettings;
    phoneNumberSettings.insert("allow_flash_call", false);
    phoneNumberSettings.insert("is_current_phone_number", true);
    requestObject.insert("settings", phoneNumberSettings);
    this->sendRequest(requestObject);
}

void TDLibWrapper::setAuthenticationCode(const QString &authenticationCode)
{
    LOG("Set authentication code");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "checkAuthenticationCode");
    requestObject.insert("code", authenticationCode);
    this->sendRequest(requestObject);
}

void TDLibWrapper::setAuthenticationPassword(const QString &authenticationPassword)
{
    LOG("Set authentication password");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "checkAuthenticationPassword");
    requestObject.insert("password", authenticationPassword);
    this->sendRequest(requestObject);
}

void TDLibWrapper::registerUser(const QString &firstName, const QString &lastName)
{
    LOG("Register User " << firstName << lastName);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "registerUser");
    requestObject.insert(FIRST_NAME, firstName);
    requestObject.insert(LAST_NAME, lastName);
    this->sendRequest(requestObject);
}

void TDLibWrapper::logout()
{
    LOG("Logging out");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "logOut");
    this->sendRequest(requestObject);
    this->isLoggingOut = true;

}

void TDLibWrapper::getChats()
{
    LOG("Getting chats");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "loadChats");
    requestObject.insert("limit", 5);
    this->sendRequest(requestObject);
}

// Loads the given chat list to its end, page by page: every "ok" asks for the
// next page (see handleOkReceived), until TDLib answers with a 404 error.
void TDLibWrapper::loadChatList(int chatList)
{
    if (this->loadingChatLists.contains(chatList) || this->loadedChatLists.contains(chatList)) {
        return;
    }
    LOG("Loading chat list" << chatList);
    this->loadingChatLists.insert(chatList);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "loadChats");
    requestObject.insert(CHAT_LIST, chatListToMap(chatList));
    requestObject.insert("limit", 100);
    requestObject.insert(_EXTRA, LOAD_CHAT_LIST + ":" + QString::number(chatList));
    this->sendRequest(requestObject);
}

// A chat is either in the main list or in the archive, so adding it to one of
// them takes it out of the other.
void TDLibWrapper::addChatToList(qlonglong chatId, int chatList)
{
    LOG("Adding chat" << chatId << "to list" << chatList);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "addChatToList");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(CHAT_LIST, chatListToMap(chatList));
    this->sendRequest(requestObject);
}

void TDLibWrapper::downloadFile(int fileId)
{
    LOG("Downloading file " << fileId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "downloadFile");
    requestObject.insert("file_id", fileId);
    requestObject.insert("synchronous", false);
    requestObject.insert("offset", 0);
    requestObject.insert("limit", 0);
    requestObject.insert("priority", 1);
    this->sendRequest(requestObject);
}

void TDLibWrapper::openChat(const QString &chatId)
{
    LOG("Opening chat " << chatId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "openChat");
    requestObject.insert(CHAT_ID, chatId);
    this->sendRequest(requestObject);
}

void TDLibWrapper::closeChat(const QString &chatId)
{
    LOG("Closing chat " << chatId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "closeChat");
    requestObject.insert(CHAT_ID, chatId);
    this->sendRequest(requestObject);
}

void TDLibWrapper::sendChatAction(const QString &chatId, const QString &actionType)
{
    LOG("Sending chat action" << chatId << actionType);
    QVariantMap action;
    action.insert(_TYPE, actionType);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "sendChatAction");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("action", action);
    insertOpenedTopic(requestObject, chatId.toLongLong());
    requestObject.insert(_EXTRA, "sendChatAction:" + chatId); // see handleErrorReceived
    this->sendRequest(requestObject);
}

QVariantList TDLibWrapper::getChatActions(const QString &chatId) const
{
    return this->chatActions.value(chatId.toLongLong());
}

void TDLibWrapper::joinChat(const QString &chatId)
{
    LOG("Joining chat " << chatId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "joinChat");
    requestObject.insert(CHAT_ID, chatId);
    this->joinChatRequested = true;
    this->sendRequest(requestObject);
}

void TDLibWrapper::leaveChat(const QString &chatId)
{
    LOG("Leaving chat " << chatId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "leaveChat");
    requestObject.insert(CHAT_ID, chatId);
    this->sendRequest(requestObject);
}

void TDLibWrapper::deleteChat(qlonglong chatId)
{
    LOG("Deleting chat " << chatId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "deleteChat");
    requestObject.insert(CHAT_ID, chatId);
    this->sendRequest(requestObject);
}

void TDLibWrapper::getChatHistory(qlonglong chatId, qlonglong fromMessageId, int offset, int limit, bool onlyLocal)
{
    LOG("Retrieving chat history" << chatId << fromMessageId << offset << limit << onlyLocal);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getChatHistory");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("from_message_id", fromMessageId);
    requestObject.insert("offset", offset);
    requestObject.insert("limit", limit);
    requestObject.insert("only_local", onlyLocal);
    this->sendRequest(requestObject);
}

void TDLibWrapper::searchLastIncomingMessage(qlonglong chatId, qlonglong fromMessageId, bool onlyLocal)
{
    LOG("Looking for the last incoming message" << chatId << fromMessageId << onlyLocal);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getChatHistory");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("from_message_id", fromMessageId);
    requestObject.insert("offset", 0);
    requestObject.insert("limit", 100);
    requestObject.insert("only_local", onlyLocal);
    requestObject.insert(_EXTRA, QStringLiteral("lastIncomingMessage:%1:%2").arg(chatId).arg(onlyLocal ? 1 : 0));
    this->sendRequest(requestObject);
}

bool TDLibWrapper::showsForumTopics(const QVariantMap &chatInformation) const
{
    const QVariantMap chatType(chatInformation.value(TYPE).toMap());
    if (chatTypeFromString(chatType.value(_TYPE).toString()) != ChatTypeSupergroup) {
        return false;
    }
    const QVariantMap superGroup(getSuperGroup(chatType.value("supergroup_id").toLongLong()));
    if (!superGroup.value("is_forum").toBool()) {
        return false;
    }
    // Groups with topic tabs always report view_as_topics = false. For the others it is
    // the user's own "view as messages" choice, made in any Telegram app.
    const QVariantMap knownChat(this->chats.value(chatInformation.value(ID).toString()).toMap());
    return superGroup.value("has_forum_tabs").toBool()
        || (knownChat.isEmpty() ? chatInformation : knownChat).value("view_as_topics").toBool();
}

void TDLibWrapper::getForumTopics(qlonglong chatId, const QVariantMap &offset)
{
    LOG("Retrieving forum topics" << chatId << offset);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getForumTopics");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("query", QString());
    requestObject.insert("offset_date", offset.value("date").toInt());
    requestObject.insert("offset_message_id", offset.value(MESSAGE_ID).toLongLong());
    requestObject.insert("offset_forum_topic_id", offset.value(FORUM_TOPIC_ID).toInt());
    requestObject.insert("limit", 100);
    requestObject.insert(_EXTRA, QString("getForumTopics:%1").arg(chatId));
    this->sendRequest(requestObject);
}

void TDLibWrapper::getForumTopic(qlonglong chatId, int topicId)
{
    LOG("Retrieving forum topic" << chatId << topicId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getForumTopic");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(FORUM_TOPIC_ID, topicId);
    requestObject.insert(_EXTRA, QString("getForumTopic:%1:%2").arg(chatId).arg(topicId));
    this->sendRequest(requestObject);
}

void TDLibWrapper::getForumTopicHistory(qlonglong chatId, int topicId, qlonglong fromMessageId, int offset, int limit)
{
    LOG("Retrieving forum topic history" << chatId << topicId << fromMessageId << offset << limit);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getForumTopicHistory");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(FORUM_TOPIC_ID, topicId);
    requestObject.insert("from_message_id", fromMessageId);
    requestObject.insert("offset", offset);
    requestObject.insert("limit", limit);
    this->sendRequest(requestObject);
}

void TDLibWrapper::viewForumTopicMessage(qlonglong chatId, qlonglong messageId)
{
    LOG("Mark topic as read up to message" << chatId << messageId);
    QVariantMap source;
    source.insert(_TYPE, "messageSourceForumTopicHistory");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "viewMessages");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("message_ids", QVariantList() << messageId);
    requestObject.insert("source", source);
    requestObject.insert("force_read", true);
    this->sendRequest(requestObject);
}

void TDLibWrapper::setForumTopicNotificationSettings(qlonglong chatId, int topicId, const QVariantMap &notificationSettings)
{
    LOG("Notification settings for forum topic" << chatId << topicId << notificationSettings);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setForumTopicNotificationSettings");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(FORUM_TOPIC_ID, topicId);
    requestObject.insert("notification_settings", notificationSettings);
    this->sendRequest(requestObject);
}

// While a topic is open, everything sent to, searched in or marked as read in its chat is
// meant for that topic. Keeping it here means that every way of sending a message (text,
// stickers, polls, bot results...) ends up in the right topic without passing it along.
void TDLibWrapper::setOpenedForumTopic(qlonglong chatId, int topicId)
{
    LOG("Opened forum topic" << chatId << topicId);
    this->openedTopicChatId = topicId ? chatId : 0;
    this->openedTopicId = topicId;
}

void TDLibWrapper::unsetOpenedForumTopic(qlonglong chatId, int topicId)
{
    // The page replacing the topic's page may already have opened another topic
    if (this->openedTopicChatId == chatId && this->openedTopicId == topicId) {
        setOpenedForumTopic(0, 0);
    }
}

int TDLibWrapper::openedTopic(qlonglong chatId) const
{
    return (this->openedTopicId && this->openedTopicChatId == chatId) ? this->openedTopicId : 0;
}

void TDLibWrapper::insertOpenedTopic(QVariantMap &requestObject, qlonglong chatId) const
{
    const int topicId = openedTopic(chatId);
    if (topicId) {
        requestObject.insert(TOPIC_ID, forumMessageTopic(topicId));
    }
}

// Doesn't change what is marked as read in the chat. For a live location that somebody else
// shares, TDLib then asks their app for the current position, and repeats that every minute
// until the chat is closed.
void TDLibWrapper::openMessageContent(qlonglong chatId, qlonglong messageId)
{
    LOG("Open message content" << chatId << messageId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "openMessageContent");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    this->sendRequest(requestObject);
}

void TDLibWrapper::viewMessage(qlonglong chatId, qlonglong messageId, bool force)
{
    if (openedTopic(chatId)) {
        // Each topic keeps its own read position
        viewForumTopicMessage(chatId, messageId);
        return;
    }
    LOG("Mark message as viewed" << chatId << messageId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "viewMessages");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("force_read", force);
    QVariantList messageIds;
    messageIds.append(messageId);
    requestObject.insert("message_ids", messageIds);
    this->sendRequest(requestObject);
}

void TDLibWrapper::pinMessage(const QString &chatId, const QString &messageId, bool disableNotification)
{
    LOG("Pin message to chat" << chatId << messageId << disableNotification);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "pinChatMessage");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    requestObject.insert("disable_notification", disableNotification);
    this->sendRequest(requestObject);
}

void TDLibWrapper::unpinMessage(const QString &chatId, const QString &messageId)
{
    LOG("Unpin message from chat" << chatId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "unpinChatMessage");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    requestObject.insert(_EXTRA, "unpinChatMessage:" + chatId);
    this->sendRequest(requestObject);
}

static bool compareReplacements(const QVariant &replacement1, const QVariant &replacement2)
{
    const QVariantMap replacementMap1 = replacement1.toMap();
    const QVariantMap replacementMap2 = replacement2.toMap();

    if (replacementMap1.value("startIndex").toInt() < replacementMap2.value("startIndex").toInt()) {
        return true;
    } else {
        return false;
    }
}

QVariantMap TDLibWrapper::newSendMessageRequest(qlonglong chatId, qlonglong replyToMessageId, const QVariantMap &sendOptions)
{
    QVariantMap request;
    request.insert(_TYPE, "sendMessage");
    request.insert(CHAT_ID, chatId);
    if (!sendOptions.value(SEND_OPTION_IGNORE_OPENED_TOPIC).toBool()) {
        insertOpenedTopic(request, chatId);
    }
    if (replyToMessageId) {
        QVariantMap replyTo;
        replyTo.insert(_TYPE, TYPE_INPUT_MESSAGE_REPLY_TO_MESSAGE);
        replyTo.insert(MESSAGE_ID, replyToMessageId);
        request.insert(REPLY_TO, replyTo);
    }
    if (!sendOptions.isEmpty()) {
        QVariantMap options;
        options.insert(_TYPE, "messageSendOptions");
        options.insert("disable_notification", sendOptions.value(SEND_OPTION_SILENT).toBool());
        const QVariant scheduling(schedulingState(sendOptions));
        if (scheduling.isValid()) {
            options.insert("scheduling_state", scheduling);
        }
        request.insert("options", options);
    }
    return request;
}

void TDLibWrapper::sendTextMessage(qlonglong chatId, const QString &message, qlonglong replyToMessageId, const QVariantMap &sendOptions)
{
    LOG("Sending text message" << chatId << message << replyToMessageId);
    QVariantMap requestObject(newSendMessageRequest(chatId, replyToMessageId, sendOptions));
    QVariantMap inputMessageContent;
    inputMessageContent.insert(_TYPE, "inputMessageText");

    // Postprocess message (e.g. for @-mentioning)
    QString processedMessage = message;
    QVariantList replacements;
    QRegularExpression atMentionIdRegex("\\@(\\d+)\\(([^\\)]+)\\)");
    QRegularExpressionMatchIterator atMentionIdMatchIterator = atMentionIdRegex.globalMatch(processedMessage);
    while (atMentionIdMatchIterator.hasNext()) {
        QRegularExpressionMatch nextAtMentionId = atMentionIdMatchIterator.next();
        LOG("@Mentioning with user ID! Start Index: " << nextAtMentionId.capturedStart(0) << ", length: " << nextAtMentionId.capturedLength(0) << ", user ID: " << nextAtMentionId.captured(1) << ", plain text: " << nextAtMentionId.captured(2));
        QVariantMap replacement;
        replacement.insert("startIndex", nextAtMentionId.capturedStart(0));
        replacement.insert("length", nextAtMentionId.capturedLength(0));
        replacement.insert("userId", nextAtMentionId.captured(1));
        replacement.insert("plainText", nextAtMentionId.captured(2));
        replacements.append(replacement);
    }

    QVariantMap formattedText;

    if (!replacements.isEmpty()) {
        QVariantList entities;
        std::sort(replacements.begin(), replacements.end(), compareReplacements);
        QListIterator<QVariant> replacementsIterator(replacements);
        int offsetCorrection = 0;
        while (replacementsIterator.hasNext()) {
            QVariantMap nextReplacement = replacementsIterator.next().toMap();
            int replacementStartOffset = nextReplacement.value("startIndex").toInt();
            int replacementLength = nextReplacement.value("length").toInt();
            QString replacementPlainText = nextReplacement.value("plainText").toString();
            processedMessage = processedMessage.replace(replacementStartOffset - offsetCorrection, replacementLength, replacementPlainText);
            QVariantMap entity;
            entity.insert("offset", replacementStartOffset - offsetCorrection);
            entity.insert("length", replacementPlainText.length());
            QVariantMap entityType;
            entityType.insert(_TYPE, "textEntityTypeMentionName");
            entityType.insert("user_id", nextReplacement.value("userId").toString());
            entity.insert(TYPE, entityType);
            entities.append(entity);
            offsetCorrection += replacementLength - replacementPlainText.length();
        }
        formattedText.insert("entities", entities);
    }

    formattedText.insert("text", processedMessage);
    formattedText.insert(_TYPE, "formattedText");
    inputMessageContent.insert("text", formattedText);
    requestObject.insert("input_message_content", inputMessageContent);
    this->sendRequest(requestObject);
}

void TDLibWrapper::sendPhotoMessage(qlonglong chatId, const QString &filePath, const QString &message, qlonglong replyToMessageId, const QVariantMap &sendOptions)
{
    QVariantMap file;
    file.insert(TYPE, "photo");
    file.insert("filePath", filePath);
    sendFiles(chatId, QVariantList() << file, message, replyToMessageId, sendOptions);
}

void TDLibWrapper::sendPreparedPhoto(qlonglong chatId, const QString &filePath, const QString &message, qlonglong replyToMessageId, const QVariantMap &sendOptions)
{
    LOG("Sending photo message" << chatId << filePath << message << replyToMessageId);
    QVariantMap requestObject(newSendMessageRequest(chatId, replyToMessageId, sendOptions));
    QVariantMap inputMessageContent;
    inputMessageContent.insert(_TYPE, "inputMessagePhoto");

    QVariantMap formattedText;
    formattedText.insert("text", message);
    formattedText.insert(_TYPE, "formattedText");
    inputMessageContent.insert("caption", formattedText);
    inputMessageContent.insert("photo", newInputPhoto(filePath));

    requestObject.insert("input_message_content", inputMessageContent);
    this->sendRequest(requestObject);
}

QVariantMap TDLibWrapper::newInputPhoto(const QString &filePath)
{
    QVariantMap photoInputFile;
    photoInputFile.insert(_TYPE, "inputFileLocal");
    photoInputFile.insert("path", filePath);
    QVariantMap inputPhoto;
    inputPhoto.insert(_TYPE, "inputPhoto");
    inputPhoto.insert("photo", photoInputFile);
    // Without its size the photo is an empty message until the server has it
    const QSize size(PhotoConverter::photoSize(filePath));
    if (size.isValid()) {
        inputPhoto.insert("width", size.width());
        inputPhoto.insert("height", size.height());
    }
    return inputPhoto;
}

void TDLibWrapper::sendFiles(qlonglong chatId, const QVariantList &files, const QString &message, qlonglong replyToMessageId, const QVariantMap &sendOptions)
{
    LOG("Sending files" << chatId << files << message << replyToMessageId);
    QStringList unsuitablePhotos;
    for (const QVariant &file : files) {
        const QVariantMap fileMap(file.toMap());
        const QString filePath(fileMap.value("filePath").toString());
        if (fileMap.value(TYPE).toString() == QStringLiteral("photo") && PhotoConverter::needsConversion(filePath)) {
            unsuitablePhotos.append(filePath);
        }
    }
    if (unsuitablePhotos.isEmpty()) {
        sendPreparedFiles(chatId, files, message, replyToMessageId, sendOptions);
        return;
    }

    LOG("Making copies that Telegram accepts of" << unsuitablePhotos.size() << "photos");
    PhotoConverter *converter = new PhotoConverter(unsuitablePhotos);
    connect(converter, &QThread::finished, this, [=]() {
        const QHash<QString, QString> convertedFiles(converter->convertedFiles());
        QVariantList preparedFiles;
        for (const QVariant &file : files) {
            QVariantMap fileMap(file.toMap());
            const QString filePath(fileMap.value("filePath").toString());
            if (fileMap.value(TYPE).toString() == QStringLiteral("photo") && convertedFiles.contains(filePath)) {
                const QString convertedPath(convertedFiles.value(filePath));
                if (convertedPath.isEmpty()) {
                    // Not readable here or too narrow: Telegram only takes it as a file
                    fileMap.insert(TYPE, "document");
                } else {
                    fileMap.insert("filePath", convertedPath);
                }
            }
            preparedFiles.append(fileMap);
        }
        sendPreparedFiles(chatId, preparedFiles, message, replyToMessageId, sendOptions);
    });
    connect(converter, &QThread::finished, converter, &QObject::deleteLater);
    converter->start();
}

void TDLibWrapper::sendPreparedFiles(qlonglong chatId, const QVariantList &files, const QString &message, qlonglong replyToMessageId, const QVariantMap &sendOptions)
{
    // Photos and videos can share an album, everything else goes out one by one.
    QVariantList media;
    QStringList documents;
    for (const QVariant &file : files) {
        const QVariantMap fileMap(file.toMap());
        if (fileMap.value(TYPE).toString() == QStringLiteral("document")) {
            documents.append(fileMap.value("filePath").toString());
        } else {
            media.append(fileMap);
        }
    }

    // Telegram groups 2 to 10 items per album, so longer selections go out as
    // several albums in a row. Only the very first message carries the caption
    // and the reply, like in the official apps.
    QString caption(message);
    qlonglong replyTo = replyToMessageId;
    const int maxAlbumSize = 10;
    for (int start = 0; start < media.size(); start += maxAlbumSize) {
        const QVariantList chunk(media.mid(start, maxAlbumSize));
        if (chunk.size() == 1) {
            const QVariantMap file(chunk.first().toMap());
            const QString filePath(file.value("filePath").toString());
            if (file.value(TYPE).toString() == QStringLiteral("video")) {
                sendVideoMessage(chatId, filePath, caption, replyTo, sendOptions);
            } else {
                sendPreparedPhoto(chatId, filePath, caption, replyTo, sendOptions);
            }
        } else {
            sendMediaAlbum(chatId, chunk, caption, replyTo, sendOptions);
        }
        caption.clear();
        replyTo = 0;
    }
    for (const QString &filePath : documents) {
        sendDocumentMessage(chatId, filePath, caption, replyTo, sendOptions);
        caption.clear();
        replyTo = 0;
    }
}

void TDLibWrapper::sendMediaAlbum(qlonglong chatId, const QVariantList &media, const QString &caption, qlonglong replyToMessageId, const QVariantMap &sendOptions)
{
    QVariantMap requestObject(newSendMessageRequest(chatId, replyToMessageId, sendOptions));
    requestObject.insert(_TYPE, "sendMessageAlbum");
    QVariantList inputMessageContents;
    for (int i = 0; i < media.size(); i++) {
        const QVariantMap file(media.at(i).toMap());
        const bool isVideo = file.value(TYPE).toString() == QStringLiteral("video");
        QVariantMap inputMessageContent;
        inputMessageContent.insert(_TYPE, isVideo ? "inputMessageVideo" : "inputMessagePhoto");
        QVariantMap formattedText;
        formattedText.insert("text", i == 0 ? caption : QString());
        formattedText.insert(_TYPE, "formattedText");
        inputMessageContent.insert("caption", formattedText);
        const QString filePath(file.value("filePath").toString());
        if (isVideo) {
            QVariantMap videoInputFile;
            videoInputFile.insert(_TYPE, "inputFileLocal");
            videoInputFile.insert("path", filePath);
            QVariantMap videoWrapper;
            videoWrapper.insert(_TYPE, "inputVideo");
            videoWrapper.insert("video", videoInputFile);
            inputMessageContent.insert("video", videoWrapper);
        } else {
            inputMessageContent.insert("photo", newInputPhoto(filePath));
        }
        inputMessageContents.append(inputMessageContent);
    }
    requestObject.insert("input_message_contents", inputMessageContents);
    // TDLib answers with a plain "messages" object, just like for chat history; the
    // extra keeps the receiver from mistaking it for history (the new messages
    // themselves arrive as updateNewMessage)
    requestObject.insert(_EXTRA, QString("sendMessageAlbum:%1").arg(chatId));
    this->sendRequest(requestObject);
}

void TDLibWrapper::sendVideoMessage(qlonglong chatId, const QString &filePath, const QString &message, qlonglong replyToMessageId, const QVariantMap &sendOptions)
{
    LOG("Sending video message" << chatId << filePath << message << replyToMessageId);
    QVariantMap requestObject(newSendMessageRequest(chatId, replyToMessageId, sendOptions));
    QVariantMap inputMessageContent;
    inputMessageContent.insert(_TYPE, "inputMessageVideo");

    QVariantMap formattedText;
    formattedText.insert("text", message);
    formattedText.insert(_TYPE, "formattedText");
    inputMessageContent.insert("caption", formattedText);
    QVariantMap videoInputFile;
    videoInputFile.insert(_TYPE, "inputFileLocal");
    videoInputFile.insert("path", filePath);
    QVariantMap videoWrapper;
    videoWrapper.insert(_TYPE, "inputVideo");
    videoWrapper.insert("video", videoInputFile);
    inputMessageContent.insert("video", videoWrapper);

    requestObject.insert("input_message_content", inputMessageContent);
    this->sendRequest(requestObject);
}

void TDLibWrapper::sendDocumentMessage(qlonglong chatId, const QString &filePath, const QString &message, qlonglong replyToMessageId, const QVariantMap &sendOptions)
{
    LOG("Sending document message" << chatId << filePath << message << replyToMessageId);
    QVariantMap requestObject(newSendMessageRequest(chatId, replyToMessageId, sendOptions));
    QVariantMap inputMessageContent;
    inputMessageContent.insert(_TYPE, "inputMessageDocument");

    QVariantMap formattedText;
    formattedText.insert("text", message);
    formattedText.insert(_TYPE, "formattedText");
    inputMessageContent.insert("caption", formattedText);
    QVariantMap documentInputFile;
    documentInputFile.insert(_TYPE, "inputFileLocal");
    documentInputFile.insert("path", filePath);
    QVariantMap documentWrapper;
    documentWrapper.insert(_TYPE, "inputDocument");
    documentWrapper.insert("document", documentInputFile);
    inputMessageContent.insert("document", documentWrapper);

    requestObject.insert("input_message_content", inputMessageContent);
    this->sendRequest(requestObject);
}

void TDLibWrapper::sendVoiceNoteMessage(qlonglong chatId, const QString &filePath, const QString &message, qlonglong replyToMessageId, const QVariantMap &sendOptions, int durationSeconds)
{
    LOG("Sending voice note message" << chatId << filePath << message << replyToMessageId << durationSeconds);
    QVariantMap requestObject(newSendMessageRequest(chatId, replyToMessageId, sendOptions));
    QVariantMap inputMessageContent;
    inputMessageContent.insert(_TYPE, "inputMessageVoiceNote");

    QVariantMap formattedText;
    formattedText.insert("text", message);
    formattedText.insert(_TYPE, "formattedText");
    inputMessageContent.insert("caption", formattedText);
    QVariantMap documentInputFile;
    documentInputFile.insert(_TYPE, "inputFileLocal");
    documentInputFile.insert("path", filePath);
    QVariantMap voice_noteWrapper;
    voice_noteWrapper.insert(_TYPE, "inputVoiceNote");
    voice_noteWrapper.insert("voice_note", documentInputFile);
    voice_noteWrapper.insert("duration", durationSeconds);
    inputMessageContent.insert("voice_note", voice_noteWrapper);

    requestObject.insert("input_message_content", inputMessageContent);
    this->sendRequest(requestObject);
}

void TDLibWrapper::sendLocationMessage(qlonglong chatId, double latitude, double longitude, double horizontalAccuracy, qlonglong replyToMessageId, const QVariantMap &sendOptions)
{
    LOG("Sending location message" << chatId << latitude << longitude << horizontalAccuracy << replyToMessageId);
    QVariantMap requestObject(newSendMessageRequest(chatId, replyToMessageId, sendOptions));
    QVariantMap inputMessageContent;
    inputMessageContent.insert(_TYPE, "inputMessageLocation");

    QVariantMap location;
    location.insert("latitude", latitude);
    location.insert("longitude", longitude);
    location.insert("horizontal_accuracy", horizontalAccuracy);
    location.insert(_TYPE, "location");
    inputMessageContent.insert("location", location);
    inputMessageContent.insert("live_period", 0);
    inputMessageContent.insert("heading", 0);
    inputMessageContent.insert("proximity_alert_radius", 0);

    requestObject.insert("input_message_content", inputMessageContent);
    this->sendRequest(requestObject);
}

void TDLibWrapper::sendStickerMessage(qlonglong chatId, const QString &fileId, qlonglong replyToMessageId)
{
    LOG("Sending sticker message" << chatId << fileId << replyToMessageId);
    QVariantMap requestObject(newSendMessageRequest(chatId, replyToMessageId));
    QVariantMap inputMessageContent;
    inputMessageContent.insert(_TYPE, "inputMessageSticker");

    QVariantMap stickerInputFile;
    stickerInputFile.insert(_TYPE, "inputFileRemote");
    stickerInputFile.insert(ID, fileId);

    QVariantMap inputSticker;
    inputSticker.insert(_TYPE, "inputSticker");
    inputSticker.insert("sticker", stickerInputFile);
    inputMessageContent.insert("sticker", inputSticker);

    requestObject.insert("input_message_content", inputMessageContent);
    this->sendRequest(requestObject);
}

void TDLibWrapper::sendPollMessage(qlonglong chatId, const QString &question, const QVariantList &options, bool anonymous, int correctOption, bool multiple, const QString &explanation, qlonglong replyToMessageId)
{
    LOG("Sending poll message" << chatId << question << replyToMessageId);
    QVariantMap requestObject(newSendMessageRequest(chatId, replyToMessageId));
    QVariantMap inputMessageContent;
    inputMessageContent.insert(_TYPE, "inputMessagePoll");

    // TDLib expects formattedText for the question, the explanation and every option's text
    auto formatted = [](const QString &text) {
        QVariantMap formattedText;
        formattedText.insert(_TYPE, "formattedText");
        formattedText.insert("text", text);
        return formattedText;
    };

    QVariantMap pollType;
    if(correctOption > -1) {
        pollType.insert(_TYPE, "inputPollTypeQuiz");
        pollType.insert("correct_option_ids", QVariantList() << correctOption);
        if(!explanation.isEmpty()) {
            pollType.insert("explanation", formatted(explanation));
        }
    } else {
        pollType.insert(_TYPE, "inputPollTypeRegular");
    }

    QVariantList pollOptions;
    for (const QVariant &option : options) {
        QVariantMap pollOption;
        pollOption.insert(_TYPE, "inputPollOption");
        pollOption.insert("text", formatted(option.toString()));
        pollOptions.append(pollOption);
    }

    inputMessageContent.insert(TYPE, pollType);
    inputMessageContent.insert("question", formatted(question));
    inputMessageContent.insert("options", pollOptions);
    inputMessageContent.insert("is_anonymous", anonymous);
    inputMessageContent.insert("allows_multiple_answers", multiple && correctOption < 0);

    requestObject.insert("input_message_content", inputMessageContent);
    this->sendRequest(requestObject);
}

void TDLibWrapper::forwardMessages(const QString &chatId, const QString &fromChatId, const QVariantList &messageIds, bool sendCopy, bool removeCaption, bool disableNotification, int topicId)
{
    LOG("Forwarding messages" << chatId << fromChatId << messageIds << disableNotification);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "forwardMessages");
    requestObject.insert(CHAT_ID, chatId);
    if (topicId) {
        requestObject.insert(TOPIC_ID, forumMessageTopic(topicId));
    }
    requestObject.insert("from_chat_id", fromChatId);
    requestObject.insert("message_ids", messageIds);
    requestObject.insert("send_copy", sendCopy);
    requestObject.insert("remove_caption", removeCaption);
    QVariantMap options;
    options.insert(_TYPE, "messageSendOptions");
    options.insert("disable_notification", disableNotification);
    requestObject.insert("options", options);

    this->sendRequest(requestObject);
}

void TDLibWrapper::getMessage(qlonglong chatId, qlonglong messageId)
{
    LOG("Retrieving message" << chatId << messageId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getMessage");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    requestObject.insert(_EXTRA, QString("getMessage:%1:%2").arg(chatId).arg(messageId));
    this->sendRequest(requestObject);
}

void TDLibWrapper::getMessageProperties(qlonglong chatId, qlonglong messageId)
{
    LOG("Retrieving message properties" << chatId << messageId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getMessageProperties");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    requestObject.insert(_EXTRA, QString("getMessageProperties:%1:%2").arg(chatId).arg(messageId));
    this->sendRequest(requestObject);
}

void TDLibWrapper::recognizeSpeech(qlonglong chatId, qlonglong messageId)
{
    LOG("Recognizing speech" << chatId << messageId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "recognizeSpeech");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    requestObject.insert(_EXTRA, QString("recognizeSpeech:%1:%2").arg(chatId).arg(messageId));
    this->sendRequest(requestObject);
}

int TDLibWrapper::translateMessageText(qlonglong chatId, qlonglong messageId, const QString &toLanguageCode)
{
    const int requestId = ++this->lastTranslationRequestId;
    LOG("Translating message" << chatId << messageId << toLanguageCode << "request" << requestId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "translateMessageText");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    requestObject.insert("to_language_code", toLanguageCode);
    requestObject.insert(_EXTRA, QString("translateMessageText:%1").arg(requestId));
    this->sendRequest(requestObject);
    return requestId;
}

void TDLibWrapper::getChatScheduledMessages(qlonglong chatId)
{
    LOG("Retrieving scheduled messages" << chatId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getChatScheduledMessages");
    requestObject.insert(CHAT_ID, chatId);
    // TDLib answers with a plain "messages" object, just like for chat history; the extra is
    // how the receiver tells the two apart
    requestObject.insert(_EXTRA, QString("getChatScheduledMessages:%1").arg(chatId));
    this->sendRequest(requestObject);
}

void TDLibWrapper::getChatPinnedMessages(qlonglong chatId)
{
    LOG("Retrieving pinned messages" << chatId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "searchChatMessages");
    requestObject.insert(CHAT_ID, chatId);
    insertOpenedTopic(requestObject, chatId);
    requestObject.insert("query", QString());
    requestObject.insert("filter", [](){
        QVariantMap filter;
        filter.insert(_TYPE, "searchMessagesFilterPinned");
        return filter;
    }());
    requestObject.insert("from_message_id", 0);
    requestObject.insert("offset", 0);
    // A chat can have many pins; this covers what the official clients show
    // before falling back to "jump into history" for anything older.
    requestObject.insert("limit", 50);
    // TDLib answers with a plain "foundChatMessages" object, just like a live
    // in-chat text search; the extra is how the receiver tells them apart
    requestObject.insert(_EXTRA, QString("getChatPinnedMessages:%1").arg(chatId));
    this->sendRequest(requestObject);
}

void TDLibWrapper::searchChatSharedMessages(qlonglong chatId, const QString &filter, qlonglong fromMessageId, int limit)
{
    // One page of a chat's shared media/links/files for the chat information page.
    // filter is a TDLib SearchMessagesFilter type, e.g. "searchMessagesFilterPhotoAndVideo"
    LOG("Searching shared messages" << chatId << filter << fromMessageId << limit);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "searchChatMessages");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("query", QString());
    QVariantMap filterObject;
    filterObject.insert(_TYPE, filter);
    requestObject.insert("filter", filterObject);
    requestObject.insert("from_message_id", fromMessageId);
    requestObject.insert("offset", 0);
    requestObject.insert("limit", limit);
    // Same answer type as a live in-chat text search; the extra keeps them apart
    requestObject.insert(_EXTRA, QString("searchChatSharedMessages:%1:%2").arg(chatId).arg(filter));
    this->sendRequest(requestObject);
}

void TDLibWrapper::searchChatMedia(qlonglong chatId, qlonglong fromMessageId, int offset, int limit, const QString &requestTag)
{
    // A page of a chat's photos and videos for swiping through them in the full screen viewer.
    // offset 0 returns from_message_id and older ones, a negative offset adds that many newer ones.
    LOG("Searching chat media" << chatId << fromMessageId << offset << limit << requestTag);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "searchChatMessages");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("query", QString());
    QVariantMap filterObject;
    filterObject.insert(_TYPE, "searchMessagesFilterPhotoAndVideo");
    requestObject.insert("filter", filterObject);
    requestObject.insert("from_message_id", fromMessageId);
    requestObject.insert("offset", offset);
    requestObject.insert("limit", limit);
    insertOpenedTopic(requestObject, chatId);
    // Same answer type as a live in-chat text search; the extra keeps them apart
    requestObject.insert(_EXTRA, QString("searchChatMedia:%1:%2").arg(chatId).arg(requestTag));
    this->sendRequest(requestObject);
}

bool TDLibWrapper::isChatSilentByDefault(qlonglong chatId) const
{
    return this->chats.value(QString::number(chatId)).toMap().value(DEFAULT_DISABLE_NOTIFICATION).toBool();
}

void TDLibWrapper::setChatSilentByDefault(qlonglong chatId, bool silent)
{
    LOG("Setting silent sending default for chat" << chatId << silent);
    // TDLib applies this default itself to everything sent to the chat (stickers, polls,
    // forwards...) and syncs it with the user's other Telegram apps
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "toggleChatDefaultDisableNotification");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(DEFAULT_DISABLE_NOTIFICATION, silent);
    this->sendRequest(requestObject);
}

void TDLibWrapper::editMessageSchedulingState(qlonglong chatId, qlonglong messageId, const QVariantMap &sendOptions)
{
    LOG("Changing message scheduling state" << chatId << messageId << sendOptions);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "editMessageSchedulingState");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    // Without a scheduling state (JSON null) TDLib sends the message right away
    requestObject.insert("scheduling_state", schedulingState(sendOptions));
    this->sendRequest(requestObject);
}

void TDLibWrapper::getMessageLinkInfo(const QString &url, const QString &extra)
{
    LOG("Retrieving message link info" << url << extra);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getMessageLinkInfo");
    requestObject.insert("url", url);
    if (extra == "") {
        requestObject.insert(_EXTRA, url);
    } else {
        requestObject.insert(_EXTRA, url + "|" + extra);
    }

    this->sendRequest(requestObject);
}

void TDLibWrapper::getExternalLinkInfo(const QString &url, const QString &extra)
{
    LOG("Retrieving external link info" << url << extra);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getExternalLinkInfo");
    requestObject.insert("link", url);
    if (extra == "") {
        requestObject.insert(_EXTRA, url);
    } else {
        requestObject.insert(_EXTRA, url + "|" + extra);
    }

    this->sendRequest(requestObject);
}

void TDLibWrapper::getCallbackQueryAnswer(const QString &chatId, const QString &messageId, const QVariantMap &payload)
{
    LOG("Getting Callback Query Answer" << chatId << messageId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getCallbackQueryAnswer");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    requestObject.insert("payload", payload);
    this->sendRequest(requestObject);
}

void TDLibWrapper::getChatPinnedMessage(qlonglong chatId)
{
    LOG("Retrieving pinned message" << chatId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getChatPinnedMessage");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(_EXTRA, "getChatPinnedMessage:" + QString::number(chatId));
    this->sendRequest(requestObject);
}

void TDLibWrapper::getChatSponsoredMessage(qlonglong chatId)
{
    if (appSettings->getSponsoredMess() == AppSettings::SponsoredMessIgnore) {
        // Ads are turned off: do not even ask for them
        return;
    }
    LOG("Retrieving sponsored message" << chatId);
    QVariantMap requestObject;
    // getChatSponsoredMessage has been replaced with getChatSponsoredMessages
    // between 1.8.7 and 1.8.8
    // See https://github.com/tdlib/td/commit/ec1310a
    requestObject.insert(_TYPE, QString((versionNumber > VERSION_NUMBER(1,8,7)) ?
        "getChatSponsoredMessages" : "getChatSponsoredMessage"));
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(_EXTRA, chatId); // see TDLibReceiver::processSponsoredMessage
    this->sendRequest(requestObject);
}

void TDLibWrapper::setOptionInteger(const QString &optionName, int optionValue)
{
    LOG("Setting integer option" << optionName << optionValue);
    setOption(optionName, "optionValueInteger", optionValue);
}

void TDLibWrapper::setOptionBoolean(const QString &optionName, bool optionValue)
{
    LOG("Setting boolean option" << optionName << optionValue);
    setOption(optionName, "optionValueBoolean", optionValue);
}

void TDLibWrapper::setOption(const QString &name, const QString &type, const QVariant &value)
{
    QVariantMap optionValue;
    optionValue.insert(_TYPE, type);
    optionValue.insert(VALUE, value);
    QVariantMap request;
    request.insert(_TYPE, "setOption");
    request.insert("name", name);
    request.insert(VALUE, optionValue);
    sendRequest(request);
}

void TDLibWrapper::setChatNotificationSettings(const QString &chatId, const QVariantMap &notificationSettings)
{
    LOG("Notification settings for chat " << chatId << notificationSettings);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setChatNotificationSettings");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("notification_settings", notificationSettings);
    this->sendRequest(requestObject);
}

void TDLibWrapper::editMessageText(const QString &chatId, const QString &messageId, const QString &message)
{
    LOG("Editing message text" << chatId << messageId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "editMessageText");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    QVariantMap inputMessageContent;
    inputMessageContent.insert(_TYPE, "inputMessageText");
    QVariantMap formattedText;
    formattedText.insert("text", message);
    inputMessageContent.insert("text", formattedText);
    requestObject.insert("input_message_content", inputMessageContent);
    this->sendRequest(requestObject);
}

// Photos, videos, documents, audio and voice notes have a caption instead
// of a text, which editMessageText can't change
void TDLibWrapper::editMessageCaption(const QString &chatId, const QString &messageId, const QString &caption, bool showCaptionAboveMedia)
{
    LOG("Editing message caption" << chatId << messageId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "editMessageCaption");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    QVariantMap formattedText;
    formattedText.insert(_TYPE, "formattedText");
    formattedText.insert("text", caption);
    requestObject.insert("caption", formattedText);
    requestObject.insert("show_caption_above_media", showCaptionAboveMedia);
    this->sendRequest(requestObject);
}

void TDLibWrapper::deleteMessages(const QString &chatId, const QVariantList messageIds)
{
    LOG("Deleting some messages" << chatId << messageIds);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "deleteMessages");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("message_ids", messageIds);
    requestObject.insert("revoke", true);
    this->sendRequest(requestObject);
}

void TDLibWrapper::getMapThumbnailFile(const QString &chatId, double latitude, double longitude, int width, int height, const QString &extra)
{
    LOG("Getting Map Thumbnail File" << chatId);
    QVariantMap location;
    location.insert("latitude", latitude);
    location.insert("longitude", longitude);
    // ensure dimensions are in bounds (16 - 1024)
    int boundsWidth = std::min(std::max(width, 16), 1024);
    int boundsHeight = std::min(std::max(height, 16), 1024);

    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getMapThumbnailFile");
    requestObject.insert("location", location);
    requestObject.insert("zoom", 17); //13-20
    requestObject.insert("width", boundsWidth);
    requestObject.insert("height", boundsHeight);
    requestObject.insert("scale", 1); // 1-3
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(_EXTRA, extra);

    this->sendRequest(requestObject);
}

void TDLibWrapper::getRecentStickers()
{
    LOG("Retrieving recent stickers");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getRecentStickers");
    this->sendRequest(requestObject);
}

void TDLibWrapper::getInstalledStickerSets()
{
    LOG("Retrieving installed sticker sets");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getInstalledStickerSets");
    this->sendRequest(requestObject);
}

void TDLibWrapper::getStickerSet(const QString &setId)
{
    LOG("Retrieving sticker set" << setId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getStickerSet");
    requestObject.insert("set_id", setId);
    this->sendRequest(requestObject);
}

void TDLibWrapper::getCustomEmojiStickers(const QStringList &customEmojiIds)
{
    LOG("Retrieving custom emoji stickers" << customEmojiIds.count());
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getCustomEmojiStickers");
    requestObject.insert(_EXTRA, "getCustomEmojiStickers");
    requestObject.insert("custom_emoji_ids", customEmojiIds);
    this->sendRequest(requestObject);
}

void TDLibWrapper::getSupergroupMembers(const QString &groupId, int limit, int offset)
{
    LOG("Retrieving SupergroupMembers");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getSupergroupMembers");
    requestObject.insert(_EXTRA, groupId);
    requestObject.insert("supergroup_id", groupId);
    requestObject.insert("offset", offset);
    requestObject.insert("limit", limit);
    this->sendRequest(requestObject);
}

void TDLibWrapper::getGroupFullInfo(const QString &groupId, bool isSuperGroup)
{
    LOG("Retrieving GroupFullInfo");
    QVariantMap requestObject;
    if(isSuperGroup) {
        requestObject.insert(_TYPE, "getSupergroupFullInfo");
        requestObject.insert("supergroup_id", groupId);
    } else {
        requestObject.insert(_TYPE, "getBasicGroupFullInfo");
        requestObject.insert("basic_group_id", groupId);
    }
    requestObject.insert(_EXTRA, groupId);
    this->sendRequest(requestObject);
}

void TDLibWrapper::getUserFullInfo(const QString &userId)
{
    LOG("Retrieving UserFullInfo" << userId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getUserFullInfo");
    requestObject.insert(_EXTRA, userId);
    requestObject.insert("user_id", userId);
    this->sendRequest(requestObject);
}

void TDLibWrapper::createPrivateChat(const QString &userId, const QString &extra)
{
    LOG("Creating Private Chat");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "createPrivateChat");
    requestObject.insert("user_id", userId);
    requestObject.insert(_EXTRA, extra); //"openDirectly"/"openAndSendStartToBot:[optional parameter]" gets matched in qml
    this->sendRequest(requestObject);
}

void TDLibWrapper::createNewSecretChat(const QString &userId, const QString &extra)
{
    LOG("Creating new secret chat");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "createNewSecretChat");
    requestObject.insert("user_id", userId);
    requestObject.insert(_EXTRA, extra); //"openDirectly" gets matched in qml
    this->sendRequest(requestObject);
}

void TDLibWrapper::createSupergroupChat(const QString &supergroupId, const QString &extra)
{
    LOG("Creating Supergroup Chat");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "createSupergroupChat");
    requestObject.insert("supergroup_id", supergroupId);
    requestObject.insert(_EXTRA, extra); //"openDirectly" gets matched in qml
    this->sendRequest(requestObject);
}

void TDLibWrapper::createBasicGroupChat(const QString &basicGroupId, const QString &extra)
{
    LOG("Creating Basic Group Chat");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "createBasicGroupChat");
    requestObject.insert("basic_group_id", basicGroupId);
    requestObject.insert(_EXTRA, extra); //"openDirectly"/"openAndSend:*" gets matched in qml
    this->sendRequest(requestObject);
}

void TDLibWrapper::getGroupsInCommon(const QString &userId, int limit, int offset)
{
    LOG("Retrieving Groups in Common");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getGroupsInCommon");
    requestObject.insert(_EXTRA, userId);
    requestObject.insert("user_id", userId);
    requestObject.insert("offset_chat_id", offset);
    requestObject.insert("limit", limit);
    this->sendRequest(requestObject);
}

void TDLibWrapper::getUserProfilePhotos(const QString &userId, int limit, int offset)
{
    LOG("Retrieving User Profile Photos");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getUserProfilePhotos");
    requestObject.insert(_EXTRA, userId);
    requestObject.insert("user_id", userId);
    requestObject.insert("offset", offset);
    requestObject.insert("limit", limit);
    this->sendRequest(requestObject);
}

void TDLibWrapper::setChatPermissions(const QString &chatId, const QVariantMap &chatPermissions)
{
    LOG("Setting Chat Permissions");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setChatPermissions");
    requestObject.insert(_EXTRA, chatId);
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("permissions", chatPermissions);
    this->sendRequest(requestObject);
}

void TDLibWrapper::setChatSlowModeDelay(const QString &chatId, int delay)
{

    LOG("Setting Chat Slow Mode Delay");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setChatSlowModeDelay");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("slow_mode_delay", delay);
    this->sendRequest(requestObject);
}

void TDLibWrapper::setChatDescription(const QString &chatId, const QString &description)
{
    LOG("Setting Chat Description");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setChatDescription");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("description", description);
    this->sendRequest(requestObject);
}

void TDLibWrapper::setChatTitle(const QString &chatId, const QString &title)
{
    LOG("Setting Chat Title");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setChatTitle");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("title", title);
    this->sendRequest(requestObject);
}

void TDLibWrapper::setBio(const QString &bio)
{
    LOG("Setting Bio");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setBio");
    requestObject.insert("bio", bio);
    this->sendRequest(requestObject);
}

void TDLibWrapper::toggleSupergroupIsAllHistoryAvailable(const QString &groupId, bool isAllHistoryAvailable)
{
    LOG("Toggling SupergroupIsAllHistoryAvailable");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "toggleSupergroupIsAllHistoryAvailable");
    requestObject.insert("supergroup_id", groupId);
    requestObject.insert("is_all_history_available", isAllHistoryAvailable);
    this->sendRequest(requestObject);
}

void TDLibWrapper::setPollAnswer(const QString &chatId, qlonglong messageId, QVariantList optionIds)
{
    LOG("Setting Poll Answer");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setPollAnswer");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    requestObject.insert("option_ids", optionIds);
    this->sendRequest(requestObject);
}

void TDLibWrapper::stopPoll(const QString &chatId, qlonglong messageId)
{
    LOG("Stopping Poll");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "stopPoll");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    this->sendRequest(requestObject);
}

void TDLibWrapper::getPollVoters(const QString &chatId, qlonglong messageId, int optionId, int limit, int offset, const QString &extra)
{
    LOG("Retrieving Poll Voters");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getPollVoters");
    requestObject.insert(_EXTRA, extra);
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    requestObject.insert("option_id", optionId);
    requestObject.insert("offset", offset);
    requestObject.insert("limit", limit); //max 50
    this->sendRequest(requestObject);
}

void TDLibWrapper::searchPublicChat(const QString &userName, bool doOpenOnFound)
{
    LOG("Search public chat" << userName);
    if(doOpenOnFound) {
        this->activeChatSearchName = userName;
    }
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "searchPublicChat");
    requestObject.insert(_EXTRA, "searchPublicChat:"+userName);
    requestObject.insert(USERNAME, userName);
    this->sendRequest(requestObject);
}

void TDLibWrapper::joinChatByInviteLink(const QString &inviteLink)
{
    LOG("Join chat by invite link" << inviteLink);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "joinChatByInviteLink");
    requestObject.insert("invite_link", inviteLink);
    this->joinChatRequested = true;
    this->sendRequest(requestObject);
}

void TDLibWrapper::getDeepLinkInfo(const QString &link)
{
    LOG("Resolving TG deep link" << link);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getDeepLinkInfo");
    requestObject.insert("link", link);
    this->sendRequest(requestObject);
}

void TDLibWrapper::getContacts()
{
    LOG("Retrieving contacts");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getContacts");
    requestObject.insert(_EXTRA, "contactsRequested");
    this->sendRequest(requestObject);
}

void TDLibWrapper::getSecretChat(qlonglong secretChatId)
{
    LOG("Getting detailed information about secret chat" << secretChatId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getSecretChat");
    requestObject.insert("secret_chat_id", secretChatId);
    this->sendRequest(requestObject);
}

void TDLibWrapper::closeSecretChat(qlonglong secretChatId)
{
    LOG("Closing secret chat" << secretChatId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "closeSecretChat");
    requestObject.insert("secret_chat_id", secretChatId);
    this->sendRequest(requestObject);
}

void TDLibWrapper::importContacts(const QVariantList &contacts)
{
    LOG("Importing contacts");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "importContacts");
    requestObject.insert("contacts", contacts);
    this->sendRequest(requestObject);
}

void TDLibWrapper::searchChatMessages(qlonglong chatId, const QString &query, qlonglong fromMessageId)
{
    LOG("Searching for messages" << chatId << query << fromMessageId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "searchChatMessages");
    requestObject.insert(CHAT_ID, chatId);
    insertOpenedTopic(requestObject, chatId);
    requestObject.insert("query", query);
    requestObject.insert("from_message_id", fromMessageId);
    requestObject.insert("offset", 0);
    requestObject.insert("limit", 50);
    requestObject.insert(_EXTRA, "searchChatMessages");
    this->sendRequest(requestObject);
}

void TDLibWrapper::searchChatMessageIds(qlonglong chatId, const QString &query, int requestId, qlonglong fromMessageId)
{
    LOG("Searching for message ids" << chatId << query << requestId << fromMessageId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "searchChatMessages");
    requestObject.insert(CHAT_ID, chatId);
    insertOpenedTopic(requestObject, chatId);
    requestObject.insert("query", query);
    requestObject.insert("from_message_id", fromMessageId);
    requestObject.insert("offset", 0);
    requestObject.insert("limit", 100);
    requestObject.insert(_EXTRA, QString("searchInChat:%1:%2").arg(chatId).arg(requestId));
    this->sendRequest(requestObject);
}

void TDLibWrapper::searchPublicChats(const QString &query)
{
    LOG("Searching public chats" << query);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "searchPublicChats");
    requestObject.insert("query", query);
    requestObject.insert(_EXTRA, "searchPublicChats");
    this->sendRequest(requestObject);
}

void TDLibWrapper::searchOwnChats(const QString &query)
{
    LOG("Searching own chats" << query);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "searchChats");
    requestObject.insert("query", query);
    requestObject.insert("limit", 30);
    requestObject.insert(_EXTRA, "searchOwnChats");
    this->sendRequest(requestObject);
}

void TDLibWrapper::readAllChatMentions(qlonglong chatId)
{
    LOG("Read all chat mentions" << chatId);
    QVariantMap requestObject;
    const int topicId = openedTopic(chatId);
    requestObject.insert(_TYPE, topicId ? "readAllForumTopicMentions" : "readAllChatMentions");
    requestObject.insert(CHAT_ID, chatId);
    if (topicId) {
        requestObject.insert(FORUM_TOPIC_ID, topicId);
    }
    this->sendRequest(requestObject);
}

void TDLibWrapper::readAllChatReactions(qlonglong chatId)
{
    LOG("Read all chat reactions" << chatId);
    QVariantMap requestObject;
    const int topicId = openedTopic(chatId);
    requestObject.insert(_TYPE, topicId ? "readAllForumTopicReactions" : "readAllChatReactions");
    requestObject.insert(CHAT_ID, chatId);
    if (topicId) {
        requestObject.insert(FORUM_TOPIC_ID, topicId);
    }
    this->sendRequest(requestObject);
}

void TDLibWrapper::toggleChatIsMarkedAsUnread(qlonglong chatId, bool isMarkedAsUnread)
{
    LOG("Toggle chat is marked as unread" << chatId << isMarkedAsUnread);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "toggleChatIsMarkedAsUnread");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("is_marked_as_unread", isMarkedAsUnread);
    this->sendRequest(requestObject);
}

void TDLibWrapper::toggleChatIsPinned(qlonglong chatId, bool isPinned, int chatList)
{
    LOG("Toggle chat is pinned" << chatId << isPinned << "in list" << chatList);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "toggleChatIsPinned");
    requestObject.insert(CHAT_LIST, chatListToMap(chatList));
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("is_pinned", isPinned);
    requestObject.insert("is_marked_as_unread", isPinned);
    this->sendRequest(requestObject);
}

void TDLibWrapper::setChatDraftMessage(qlonglong chatId, qlonglong threadId, qlonglong replyToMessageId, const QString &draft)
{
    LOG("Set Draft Message" << chatId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setChatDraftMessage");
    requestObject.insert(CHAT_ID, chatId);
    if (threadId) {
        requestObject.insert(TOPIC_ID, forumMessageTopic(int(threadId)));
    }

    // No draft_message at all removes the draft
    if (!draft.isEmpty() || replyToMessageId) {
        QVariantMap draftMessage;
        QVariantMap content;
        QVariantMap formattedText;

        formattedText.insert(_TYPE, "formattedText");
        formattedText.insert("text", draft);
        content.insert(_TYPE, "draftMessageContentText");
        content.insert("text", formattedText);
        draftMessage.insert(_TYPE, "draftMessage");
        draftMessage.insert(CONTENT, content);
        if (replyToMessageId) {
            QVariantMap replyTo;
            replyTo.insert(_TYPE, TYPE_INPUT_MESSAGE_REPLY_TO_MESSAGE);
            replyTo.insert(MESSAGE_ID, replyToMessageId);
            draftMessage.insert(REPLY_TO, replyTo);
        }
        requestObject.insert("draft_message", draftMessage);
    }
    this->sendRequest(requestObject);
}

void TDLibWrapper::getInlineQueryResults(qlonglong botUserId, qlonglong chatId, const QVariantMap &userLocation, const QString &query, const QString &offset, const QString &extra)
{

    LOG("Get Inline Query Results" << chatId << query);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getInlineQueryResults");
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("bot_user_id", botUserId);
    if(!userLocation.isEmpty()) {
        requestObject.insert("user_location", userLocation);
    }
    requestObject.insert("query", query);
    requestObject.insert("offset", offset);
    requestObject.insert(_EXTRA, extra);

    this->sendRequest(requestObject);
}

void TDLibWrapper::getSavedAnimations()
{
    LOG("Getting saved animations (GIFs)");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getSavedAnimations");
    this->sendRequest(requestObject);
}

void TDLibWrapper::sendAnimationMessage(qlonglong chatId, int animationFileId, qlonglong replyToMessageId)
{
    LOG("Sending animation" << chatId << animationFileId << replyToMessageId);
    QVariantMap requestObject(newSendMessageRequest(chatId, replyToMessageId));
    QVariantMap inputMessageContent;
    inputMessageContent.insert(_TYPE, "inputMessageAnimation");

    QVariantMap animationFile;
    animationFile.insert(_TYPE, "inputFileId");
    animationFile.insert(ID, animationFileId);
    QVariantMap inputAnimation;
    inputAnimation.insert(_TYPE, "inputAnimation");
    inputAnimation.insert("animation", animationFile);
    inputMessageContent.insert("animation", inputAnimation);

    requestObject.insert("input_message_content", inputMessageContent);
    this->sendRequest(requestObject);
}

void TDLibWrapper::sendInlineQueryResultMessage(qlonglong chatId, qlonglong threadId, qlonglong replyToMessageId, const QString &queryId, const QString &resultId)
{
    LOG("Send Inline Query Result Message" << chatId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "sendInlineQueryResultMessage");
    requestObject.insert(CHAT_ID, chatId);
    if (threadId) {
        requestObject.insert(TOPIC_ID, forumMessageTopic(int(threadId)));
    } else {
        insertOpenedTopic(requestObject, chatId);
    }
    if (replyToMessageId) {
        QVariantMap replyTo;
        replyTo.insert(_TYPE, TYPE_INPUT_MESSAGE_REPLY_TO_MESSAGE);
        replyTo.insert(MESSAGE_ID, replyToMessageId);
        requestObject.insert(REPLY_TO, replyTo);
    }
    requestObject.insert("query_id", queryId);
    requestObject.insert("result_id", resultId);

    this->sendRequest(requestObject);
}

void TDLibWrapper::sendBotStartMessage(qlonglong botUserId, qlonglong chatId, const QString &parameter, const QString &extra)
{

    LOG("Send Bot Start Message" << botUserId << chatId << parameter << extra);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "sendBotStartMessage");
    requestObject.insert("bot_user_id", botUserId);
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert("parameter", parameter);
    requestObject.insert(_EXTRA, extra);

    this->sendRequest(requestObject);
}

void TDLibWrapper::cancelDownloadFile(int fileId)
{
    LOG("Cancel Download File" << fileId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "cancelDownloadFile");
    requestObject.insert("file_id", fileId);
    requestObject.insert("only_if_pending", false);

    this->sendRequest(requestObject);
}

void TDLibWrapper::cancelUploadFile(int fileId)
{
    LOG("Cancel Upload File" << fileId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "cancelUploadFile");
    requestObject.insert("file_id", fileId);

    this->sendRequest(requestObject);
}

void TDLibWrapper::deleteFile(int fileId)
{
    LOG("Delete cached File" << fileId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "deleteFile");
    requestObject.insert("file_id", fileId);

    this->sendRequest(requestObject);
}

void TDLibWrapper::setName(const QString &firstName, const QString &lastName)
{
    LOG("Set name of current user" << firstName << lastName);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setName");
    requestObject.insert("first_name", firstName);
    requestObject.insert("last_name", lastName);

    this->sendRequest(requestObject);
}

void TDLibWrapper::setUsername(const QString &userName)
{
    LOG("Set username of current user" << userName);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setUsername");
    requestObject.insert("username", userName);

    this->sendRequest(requestObject);
}

void TDLibWrapper::setUserPrivacySettingRule(TDLibWrapper::UserPrivacySetting setting, TDLibWrapper::UserPrivacySettingRule rule)
{
    LOG("Set user privacy setting rule of current user" << setting << rule);
    const QString settingType = userPrivacySettingType(setting);
    if (settingType.isEmpty()) {
        return;
    }

    // Only replace the rules for all contacts and all users, the exceptions (e.g. made in other apps) have to stay in front of them
    QVariantList rules;
    for (const QVariant &existingRule : this->userPrivacySettingRules.value(setting)) {
        if (!isGeneralUserPrivacySettingRule(existingRule.toMap().value(_TYPE).toString())) {
            rules.append(existingRule);
        }
    }
    QVariantMap ruleMap;
    switch (rule) {
    case RuleAllowAll:
        ruleMap.insert(_TYPE, TYPE_USER_PRIVACY_SETTING_RULE_ALLOW_ALL);
        break;
    case RuleAllowContacts:
        ruleMap.insert(_TYPE, TYPE_USER_PRIVACY_SETTING_RULE_ALLOW_CONTACTS);
        break;
    case RuleRestrictAll:
        ruleMap.insert(_TYPE, TYPE_USER_PRIVACY_SETTING_RULE_RESTRICT_ALL);
        break;
    }
    rules.append(ruleMap);

    QVariantMap settingMap;
    settingMap.insert(_TYPE, settingType);
    QVariantMap encapsulatedRules;
    encapsulatedRules.insert(_TYPE, TYPE_USER_PRIVACY_SETTING_RULES);
    encapsulatedRules.insert(RULES, rules);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setUserPrivacySettingRules");
    requestObject.insert("setting", settingMap);
    requestObject.insert(RULES, encapsulatedRules);

    this->sendRequest(requestObject);
}

void TDLibWrapper::getUserPrivacySettingRules(TDLibWrapper::UserPrivacySetting setting)
{
    LOG("Getting user privacy setting rules of current user" << setting);
    const QString settingType = userPrivacySettingType(setting);
    if (settingType.isEmpty()) {
        return;
    }
    QVariantMap settingMap;
    settingMap.insert(_TYPE, settingType);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getUserPrivacySettingRules");
    requestObject.insert(_EXTRA, setting);
    requestObject.insert("setting", settingMap);

    this->sendRequest(requestObject);
}

void TDLibWrapper::setProfilePhoto(const QString &filePath)
{
    LOG("Set a profile photo" << filePath);

    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setProfilePhoto");
    requestObject.insert(_EXTRA, "setProfilePhoto");
    QVariantMap inputChatPhoto;
    inputChatPhoto.insert(_TYPE, "inputChatPhotoStatic");
    QVariantMap inputFile;
    inputFile.insert(_TYPE, "inputFileLocal");
    inputFile.insert("path", filePath);
    inputChatPhoto.insert("photo", inputFile);
    requestObject.insert("photo", inputChatPhoto);

    this->sendRequest(requestObject);
}

void TDLibWrapper::deleteProfilePhoto(const QString &profilePhotoId)
{
    LOG("Delete a profile photo" << profilePhotoId);

    QVariantMap requestObject;
    requestObject.insert(_TYPE, "deleteProfilePhoto");
    requestObject.insert(_EXTRA, "deleteProfilePhoto");
    requestObject.insert("profile_photo_id", profilePhotoId);

    this->sendRequest(requestObject);
}

void TDLibWrapper::changeStickerSet(const QString &stickerSetId, bool isInstalled)
{
    LOG("Change sticker set" << stickerSetId << isInstalled);

    QVariantMap requestObject;
    requestObject.insert(_TYPE, "changeStickerSet");
    requestObject.insert(_EXTRA, isInstalled ? "installStickerSet" : "removeStickerSet");
    requestObject.insert("set_id", stickerSetId);
    requestObject.insert("is_installed", isInstalled);

    this->sendRequest(requestObject);
}

void TDLibWrapper::getActiveSessions()
{
    LOG("Get active sessions");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getActiveSessions");
    this->sendRequest(requestObject);
}

void TDLibWrapper::terminateSession(const QString &sessionId)
{
    LOG("Terminate session" << sessionId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "terminateSession");
    requestObject.insert(_EXTRA, "terminateSession");
    requestObject.insert("session_id", sessionId);
    this->sendRequest(requestObject);
}

void TDLibWrapper::getMessageAvailableReactions(qlonglong chatId, qlonglong messageId)
{
    LOG("Get available reactions for message" << chatId << messageId);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "getMessageAvailableReactions");
    requestObject.insert(_EXTRA, QString::number(messageId));
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    this->sendRequest(requestObject);
}

void TDLibWrapper::getPageSource(const QString &address)
{
    QUrl url = QUrl(address);
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::FollowRedirectsAttribute, true);
    request.setHeader(QNetworkRequest::UserAgentHeader, "GTgram Bot (Sailfish OS)");
    request.setRawHeader(QByteArray("Accept"), QByteArray("text/html,application/xhtml+xml"));
    request.setRawHeader(QByteArray("Accept-Charset"), QByteArray("utf-8"));
    request.setRawHeader(QByteArray("Connection"), QByteArray("close"));
    request.setRawHeader(QByteArray("Cache-Control"), QByteArray("max-age=0"));
    QNetworkReply *reply = manager->get(request);

    connect(reply, SIGNAL(finished()), this, SLOT(handleGetPageSourceFinished()));
}

// Custom emoji reactions are passed around as "customEmoji:<id>",
// see getReactionKey() in functions.js
static QVariantMap newReactionType(const QString &reaction)
{
    const QString customEmojiPrefix("customEmoji:");
    QVariantMap reactionType;
    if (reaction.startsWith(customEmojiPrefix)) {
        reactionType.insert(_TYPE, "reactionTypeCustomEmoji");
        reactionType.insert("custom_emoji_id", reaction.mid(customEmojiPrefix.length()));
    } else {
        reactionType.insert(_TYPE, REACTION_TYPE_EMOJI);
        reactionType.insert(EMOJI, reaction);
    }
    return reactionType;
}

void TDLibWrapper::addMessageReaction(qlonglong chatId, qlonglong messageId, const QString &reaction)
{
    QVariantMap requestObject;
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    requestObject.insert("is_big", false);
    if (versionNumber > VERSION_NUMBER(1,8,5)) {
        // "reaction_type": {
        //     "@type": "reactionTypeEmoji",
        //     "emoji": "..."
        // }
        requestObject.insert(REACTION_TYPE, newReactionType(reaction));
        requestObject.insert(_TYPE, "addMessageReaction");
        LOG("Add message reaction" << chatId << messageId << reaction);
    } else {
        requestObject.insert("reaction", reaction);
        requestObject.insert(_TYPE, "setMessageReaction");
        LOG("Toggle message reaction" << chatId << messageId << reaction);
    }
    this->sendRequest(requestObject);
}

void TDLibWrapper::removeMessageReaction(qlonglong chatId, qlonglong messageId, const QString &reaction)
{
    QVariantMap requestObject;
    requestObject.insert(CHAT_ID, chatId);
    requestObject.insert(MESSAGE_ID, messageId);
    if (versionNumber > VERSION_NUMBER(1,8,5)) {
        // "reaction_type": {
        //     "@type": "reactionTypeEmoji",
        //     "emoji": "..."
        // }
        requestObject.insert(REACTION_TYPE, newReactionType(reaction));
        requestObject.insert(_TYPE, "removeMessageReaction");
        LOG("Remove message reaction" << chatId << messageId << reaction);
    } else {
        requestObject.insert("reaction", reaction);
        requestObject.insert(_TYPE, "setMessageReaction");
        LOG("Toggle message reaction" << chatId << messageId << reaction);
    }
    this->sendRequest(requestObject);
}

void TDLibWrapper::setNetworkType(NetworkType networkType)
{
    LOG("Set network type" << networkType);

    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setNetworkType");
    requestObject.insert(_EXTRA, "setNetworkType");
    QVariantMap networkTypeObject;
    switch (networkType) {
    case Mobile:
        networkTypeObject.insert(_TYPE, "networkTypeMobile");
        break;
    case MobileRoaming:
        networkTypeObject.insert(_TYPE, "networkTypeMobileRoaming");
        break;
    case None:
        networkTypeObject.insert(_TYPE, "networkTypeNone");
        break;
    case Other:
        networkTypeObject.insert(_TYPE, "networkTypeOther");
        break;
    case WiFi:
        networkTypeObject.insert(_TYPE, "networkTypeWiFi");
        break;
    default:
        networkTypeObject.insert(_TYPE, "networkTypeOther");
        break;
    }

    requestObject.insert(TYPE, networkTypeObject);

    this->sendRequest(requestObject);
}

void TDLibWrapper::setInactiveSessionTtl(int days)
{
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setInactiveSessionTtl");
    requestObject.insert("inactive_session_ttl_days", days);
    this->sendRequest(requestObject);
}

void TDLibWrapper::createVoiceCall(const QString &userId, bool isVideo)
{
    const qlonglong callUserId = userId.toLongLong();
    if (callUserId <= 0) {
        LOG("Skipping call creation because user ID is invalid:" << userId);
        return;
    }

    LOG("Creating call for user" << callUserId << "is video call:" << isVideo);

    QVariantMap requestObject;
    requestObject.insert(_TYPE, "createCall");
    requestObject.insert(_EXTRA, QStringLiteral("createCall:%1").arg(callUserId));
    requestObject.insert("user_id", callUserId);
    requestObject.insert("is_video", isVideo);
    requestObject.insert("protocol", buildCallProtocol());
    this->sendRequest(requestObject);
}

void TDLibWrapper::acceptVoiceCall(qlonglong callId, bool isVideo)
{
    if (callId <= 0) {
        LOG("Skipping acceptCall because call ID is invalid:" << callId);
        return;
    }

    QVariantMap requestObject;
    requestObject.insert(_TYPE, "acceptCall");
    requestObject.insert(_EXTRA, QStringLiteral("acceptCall:%1").arg(callId));
    requestObject.insert("call_id", callId);
    requestObject.insert("is_video", isVideo);
    requestObject.insert("protocol", buildCallProtocol());
    this->sendRequest(requestObject);
}

void TDLibWrapper::discardVoiceCall(qlonglong callId, bool isDisconnected, int duration, bool isVideo, qlonglong connectionId)
{
    if (callId <= 0) {
        LOG("Skipping discardCall because call ID is invalid:" << callId);
        return;
    }

    QVariantMap discardReason;
    discardReason.insert(_TYPE, isDisconnected ? "callDiscardReasonDisconnected" : "callDiscardReasonHungUp");

    QVariantMap requestObject;
    requestObject.insert(_TYPE, "discardCall");
    requestObject.insert(_EXTRA, QStringLiteral("discardCall:%1").arg(callId));
    requestObject.insert("call_id", callId);
    requestObject.insert("is_disconnected", isDisconnected);
    requestObject.insert("duration", duration < 0 ? 0 : duration);
    requestObject.insert("is_video", isVideo);
    requestObject.insert("connection_id", connectionId < 0 ? 0 : connectionId);
    requestObject.insert("reason", discardReason);
    this->sendRequest(requestObject);
}

void TDLibWrapper::sendCallSignalingData(qlonglong callId, const QByteArray &data)
{
    if (callId <= 0 || data.isEmpty()) {
        LOG("Skipping signaling data send due to invalid payload for call:" << callId);
        return;
    }

    QVariantMap requestObject;
    requestObject.insert(_TYPE, "sendCallSignalingData");
    requestObject.insert("call_id", callId);
    requestObject.insert("data", QString::fromUtf8(data.toBase64()));
    this->sendRequest(requestObject);
}

void TDLibWrapper::searchEmoji(const QString &queryString)
{
    LOG("Searching emoji" << queryString);
    while (this->emojiSearchWorker.isRunning()) {
        this->emojiSearchWorker.requestInterruption();
    }
    this->emojiSearchWorker.setParameters(queryString);
    this->emojiSearchWorker.start();
}

QVariantMap TDLibWrapper::getUserInformation()
{
    return this->userInformation;
}

QVariantMap TDLibWrapper::getUserInformation(const QString &userId)
{
    // LOG("Returning user information for ID" << userId);
    return this->usersById.value(userId).toMap();
}

QVariantMap TDLibWrapper::getSpeechRecognitionTrial() const
{
    return this->speechRecognitionTrial;
}

bool TDLibWrapper::hasUserInformation(const QString &userId)
{
    return this->usersById.contains(userId);
}

QVariantMap TDLibWrapper::getUserInformationByName(const QString &userName)
{
    return this->usersByName.value(userName).toMap();
}

TDLibWrapper::UserPrivacySettingRule TDLibWrapper::getUserPrivacySettingRule(TDLibWrapper::UserPrivacySetting userPrivacySetting)
{
    if (!this->userPrivacySettingRules.contains(userPrivacySetting)) {
        return UserPrivacySettingRule::RuleAllowAll;
    }
    return appliedUserPrivacySettingRule(this->userPrivacySettingRules.value(userPrivacySetting));
}

QVariantMap TDLibWrapper::getUnreadMessageInformation()
{
    return this->unreadMessageInformation;
}

QVariantMap TDLibWrapper::getUnreadChatInformation()
{
    return this->unreadChatInformation;
}

QVariantMap TDLibWrapper::getBasicGroup(qlonglong groupId) const
{
    const Group* group = basicGroups.value(groupId);
    if (group) {
        LOG("Returning basic group information for ID" << groupId);
        return group->groupInfo;
    } else {
        LOG("No super group information for ID" << groupId);
        return QVariantMap();
    }
}

QVariantMap TDLibWrapper::getSuperGroup(qlonglong groupId) const
{
    const Group* group = superGroups.value(groupId);
    if (group) {
        LOG("Returning super group information for ID" << groupId);
        return group->groupInfo;
    } else {
        LOG("No super group information for ID" << groupId);
        return QVariantMap();
    }
}

QVariantMap TDLibWrapper::getChat(const QString &chatId)
{
    LOG("Returning chat information for ID" << chatId);
    return this->chats.value(chatId).toMap();
}

QStringList TDLibWrapper::getChatReactions(const QString &chatId)
{
    LOG("Obtaining chat reactions for chat" << chatId);
    const QVariant available_reactions(chats.value(chatId).toMap().value(CHAT_AVAILABLE_REACTIONS));
    const QVariantMap map(available_reactions.toMap());
    const QString reactions_type(map.value(_TYPE).toString());
    if (reactions_type == CHAT_AVAILABLE_REACTIONS_ALL) {
        LOG("Chat uses all available reactions, currently available number" << activeEmojiReactions.size());
        return activeEmojiReactions;
    } else if (reactions_type == CHAT_AVAILABLE_REACTIONS_SOME) {
        LOG("Chat uses reduced set of reactions");
        const QVariantList reactions(map.value(REACTIONS).toList());
        const int n = reactions.count();
        QStringList emojis;

        // "available_reactions": {
        //     "@type": "chatAvailableReactionsSome",
        //     "reactions": [
        //         {
        //             "@type": "reactionTypeEmoji",
        //             "emoji": "..."
        //         },
        emojis.reserve(n);
        for (int i = 0; i < n; i++) {
            const QVariantMap reaction(reactions.at(i).toMap());
            if (reaction.value(_TYPE).toString() == REACTION_TYPE_EMOJI) {
                const QString emoji(reaction.value(EMOJI).toString());
                if (!emoji.isEmpty()) {
                    emojis.append(emoji);
                }
            }
        }
        LOG("Found emojis for this chat" << emojis.size());
        return emojis;
    } else if (reactions_type.isEmpty()) {
        LOG("No chat reaction type specified, using all reactions");
        return available_reactions.toStringList();
    } else {
        LOG("Unknown chat reaction type" << reactions_type);
        return QStringList();
    }
}

QVariantMap TDLibWrapper::getSecretChatFromCache(qlonglong secretChatId)
{
    return this->secretChats.value(secretChatId);
}

QString TDLibWrapper::getOptionString(const QString &optionName)
{
    return this->options.value(optionName).toString();
}

void TDLibWrapper::copyFileToDownloads(const QString &filePath, bool openAfterCopy)
{
    LOG("Copy file to downloads" << filePath << openAfterCopy);
    QFileInfo fileInfo(filePath);
    if (fileInfo.exists()) {
        QString downloadFilePath = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation) + "/" + fileInfo.fileName();
        if (QFile::exists(downloadFilePath)) {
            if (openAfterCopy) {
                this->openFileOnDevice(downloadFilePath);
            } else {
                emit copyToDownloadsSuccessful(fileInfo.fileName(), downloadFilePath);
            }
        } else {
            if (QFile::copy(filePath, downloadFilePath)) {
                if (openAfterCopy) {
                    this->openFileOnDevice(downloadFilePath);
                } else {
                    emit copyToDownloadsSuccessful(fileInfo.fileName(), downloadFilePath);
                }
            } else {
                emit copyToDownloadsError(fileInfo.fileName(), downloadFilePath);
            }
        }
    } else {
        emit copyToDownloadsError(fileInfo.fileName(), filePath);
    }
}

void TDLibWrapper::openFileOnDevice(const QString &filePath)
{
    LOG("Open file on device:" << filePath);
    emit openFileExternally(filePath);
}

void TDLibWrapper::controlScreenSaver(bool enabled)
{
    if (enabled) {
        mceInterface->displayCancelBlankingPause();
    } else {
        mceInterface->displayBlankingPause();
    }
}

bool TDLibWrapper::getJoinChatRequested()
{
    return this->joinChatRequested;
}

void TDLibWrapper::registerJoinChat()
{
    this->joinChatRequested = false;
}

DBusAdaptor *TDLibWrapper::getDBusAdaptor()
{
    return this->dbusInterface->getDBusAdaptor();
}

void TDLibWrapper::handleVersionDetected(const QString &version)
{
    this->versionString = version;
    const QStringList parts(version.split('.'));
    uint major, minor, release;
    bool ok;
    if (parts.count() >= 3 &&
       (major = parts.at(0).toInt(&ok), ok) &&
       (minor = parts.at(1).toInt(&ok), ok) &&
       (release = parts.at(2).toInt(&ok), ok)) {
        versionNumber = VERSION_NUMBER(major, minor, release);
    }
    emit versionDetected(version);
}

void TDLibWrapper::handleAuthorizationStateChanged(const QString &authorizationState, const QVariantMap authorizationStateData)
{
    if (authorizationState == "authorizationStateClosed" && this->exitAfterClose) {
        ::_exit(0);
    }
    if (authorizationState == "authorizationStateClosed") {
        this->authorizationState = AuthorizationState::Closed;
    }

    if (authorizationState == "authorizationStateClosing") {
        this->authorizationState = AuthorizationState::Closing;
    }

    if (authorizationState == "authorizationStateLoggingOut") {
        this->authorizationState = AuthorizationState::LoggingOut;
    }

    if (authorizationState == "authorizationStateReady") {
        this->authorizationState = AuthorizationState::AuthorizationReady;
    }

    if (authorizationState == "authorizationStateWaitCode") {
        this->authorizationState = AuthorizationState::WaitCode;
    }

    if (authorizationState == "authorizationStateWaitEncryptionKey") {
        this->setEncryptionKey();
        this->authorizationState = AuthorizationState::WaitEncryptionKey;
    }

    if (authorizationState == "authorizationStateWaitOtherDeviceConfirmation") {
        this->authorizationState = AuthorizationState::WaitOtherDeviceConfirmation;
    }

    if (authorizationState == "authorizationStateWaitPassword") {
        this->authorizationState = AuthorizationState::WaitPassword;
    }

    if (authorizationState == "authorizationStateWaitPhoneNumber") {
        this->authorizationState = AuthorizationState::WaitPhoneNumber;
    }

    if (authorizationState == "authorizationStateWaitRegistration") {
        this->authorizationState = AuthorizationState::WaitRegistration;
    }

    if (authorizationState == "authorizationStateWaitTdlibParameters") {
        this->setInitialParameters();
        this->authorizationState = AuthorizationState::WaitTdlibParameters;
    }
    if (authorizationState == "authorizationStateLoggingOut") {
        this->authorizationState = AuthorizationState::AuthorizationStateLoggingOut;
    }
    if (authorizationState == "authorizationStateClosed") {
        if (this->exitAfterClose) {
            // Clean shutdown requested by closeAndExit(): must NOT fall through
            // to the reload below, which wipes the data directory (logout path).
            ::_exit(0);
        }
        this->authorizationState = AuthorizationState::AuthorizationStateClosed;
        LOG("Reloading TD Lib...");
        qDeleteAll(this->basicGroups);
        qDeleteAll(this->superGroups);
        this->chats.clear();
        this->secretChats.clear();
        this->basicGroups.clear();
        this->superGroups.clear();
        this->usersById.clear();
        this->usersByName.clear();
        this->chatActions.clear();
        this->loadingChatLists.clear();
        this->loadedChatLists.clear();
        this->chatListUnreadCounts.clear();
        emit chatListUnreadCountsUpdated();
        this->handleChatFoldersUpdated(QVariantList(), 0);
        this->tdLibReceiver->setActive(false);
        while (this->tdLibReceiver->isRunning()) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 1000);
        }
        td_json_client_destroy(this->tdLibClient);
        this->tdLibReceiver->terminate();
        QDir appPath(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
        appPath.removeRecursively();
        this->tdLibClient = td_json_client_create();
        initializeTDLibReceiver();
        this->isLoggingOut = false;
    }
    this->authorizationStateData = authorizationStateData;
    emit authorizationStateChanged(this->authorizationState, this->authorizationStateData);

}

void TDLibWrapper::closeAndExit()
{
    if (this->exitAfterClose) {
        return;
    }
    this->exitAfterClose = true;
    // From here on this process can't show a window anymore: a tap on the icon
    // or on a notification has to start a new one instead of being lost here.
    QDBusConnection::sessionBus().unregisterService(INTERFACE_NAME);
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "close");
    this->sendRequest(requestObject);
    // If TDLib never confirms (network stuck, client already closed) quit anyway.
    QTimer::singleShot(8000, this, []() {
        WARN("TDLib did not confirm the close within 8 s: exiting anyway");
        ::_exit(0);
    });
}

void TDLibWrapper::handleOptionUpdated(const QString &optionName, const QVariant &optionValue)
{
    this->options.insert(optionName, optionValue);
    emit optionUpdated(optionName, optionValue);
    if (optionName == "my_id") {
        QString ownUserId = optionValue.toString();
        this->userInformation = this->getUserInformation(ownUserId);
        emit ownUserIdFound(ownUserId);

    }
}

void TDLibWrapper::handleConnectionStateChanged(const QString &connectionState)
{
    if (connectionState == "connectionStateConnecting") {
        this->connectionState = ConnectionState::Connecting;
    }
    if (connectionState == "connectionStateConnectingToProxy") {
        this->connectionState = ConnectionState::ConnectingToProxy;
    }
    if (connectionState == "connectionStateReady") {
        this->connectionState = ConnectionState::ConnectionReady;
    }
    if (connectionState == "connectionStateUpdating") {
        this->connectionState = ConnectionState::Updating;
    }
    if (connectionState == "connectionStateWaitingForNetwork") {
        this->connectionState = ConnectionState::WaitingForNetwork;
    }

    emit connectionStateChanged(this->connectionState);
}

void TDLibWrapper::handleUserUpdated(const QVariantMap &updatedUserInformation)
{
    QString updatedUserId = updatedUserInformation.value(ID).toString();
    if (updatedUserId == this->options.value("my_id").toString()) {
        LOG("Own user information updated :)");
        this->userInformation = updatedUserInformation;
        emit ownUserUpdated(updatedUserInformation);
    }
    LOG("User information updated:" << updatedUserInformation.value(USERNAMES).toMap().value(EDITABLE_USERNAME).toString() << updatedUserInformation.value(FIRST_NAME).toString() << updatedUserInformation.value(LAST_NAME).toString());
    updateUserInformation(updatedUserId, updatedUserInformation);
    emit userUpdated(updatedUserId, updatedUserInformation);
}

void TDLibWrapper::handleUserStatusUpdated(const QString &userId, const QVariantMap &userStatusInformation)
{
    if (userId == this->options.value("my_id").toString()) {
        LOG("Own user status information updated :)");
        this->userInformation.insert(STATUS, userStatusInformation);
    }
    QVariantMap updatedUserInformation = this->usersById.value(userId).toMap();
    if(updatedUserInformation[STATUS] == userStatusInformation) {
        return;
    }
    LOG("User status information updated:" << userId << userStatusInformation.value(_TYPE).toString());
    updatedUserInformation.insert(STATUS, userStatusInformation);
    updateUserInformation(userId, updatedUserInformation);
    emit userUpdated(userId, updatedUserInformation);
}

void TDLibWrapper::updateUserInformation(const QString &userId, const QVariantMap &userInformation)
{
    this->usersById.insert(userId, userInformation);
    this->usersByName.insert(userInformation.value(USERNAMES).toMap().value(EDITABLE_USERNAME).toString(), userInformation);
}

void TDLibWrapper::handleChatDefaultDisableNotificationUpdated(qlonglong chatId, bool defaultDisableNotification)
{
    LOG("Updating silent sending default for chat" << chatId << defaultDisableNotification);
    const QString chatIdString = QString::number(chatId);
    QVariantMap chatInformation = this->getChat(chatIdString);
    chatInformation.insert(DEFAULT_DISABLE_NOTIFICATION, defaultDisableNotification);
    this->chats.insert(chatIdString, chatInformation);
    emit chatSilentByDefaultUpdated(chatId, defaultDisableNotification);
}

void TDLibWrapper::handleFileUpdated(const QVariantMap &fileInformation)
{
    emit fileUpdated(fileInformation.value(ID).toInt(), fileInformation);
}

void TDLibWrapper::handleNewChatDiscovered(const QVariantMap &chatInformation)
{
    QString chatId = chatInformation.value(ID).toString();
    this->chats.insert(chatId, chatInformation);
    emit newChatDiscovered(chatId, chatInformation);
}

void TDLibWrapper::handleChatReceived(const QVariantMap &chatInformation)
{
    emit chatReceived(chatInformation);
    if (!this->activeChatSearchName.isEmpty()) {
        QVariantMap chatType = chatInformation.value(TYPE).toMap();
        ChatType receivedChatType = chatTypeFromString(chatType.value(_TYPE).toString());
        if (receivedChatType == ChatTypeBasicGroup) {
            LOG("Found basic group for active search" << this->activeChatSearchName);
            this->activeChatSearchName.clear();
            this->createBasicGroupChat(chatType.value("basic_group_id").toString(), "openDirectly");
        }
        if (receivedChatType == ChatTypeSupergroup) {
            LOG("Found supergroup for active search" << this->activeChatSearchName);
            this->activeChatSearchName.clear();
            this->createSupergroupChat(chatType.value("supergroup_id").toString(), "openDirectly");
        }
    }
}

void TDLibWrapper::handleChatViewAsTopicsUpdated(qlonglong chatId, bool viewAsTopics)
{
    const QString chatIdString(QString::number(chatId));
    if (this->chats.contains(chatIdString)) {
        QVariantMap chatInformation(this->chats.value(chatIdString).toMap());
        chatInformation.insert("view_as_topics", viewAsTopics);
        this->chats.insert(chatIdString, chatInformation);
    }
}

void TDLibWrapper::handleUnreadMessageCountUpdated(const QVariantMap &messageCountInformation)
{
    if (messageCountInformation.value(CHAT_LIST_TYPE).toString() == CHAT_LIST_MAIN) {
        this->unreadMessageInformation = messageCountInformation;
        emit unreadMessageCountUpdated(messageCountInformation);
    }
}

void TDLibWrapper::handleUnreadChatCountUpdated(const QVariantMap &chatCountInformation)
{
    const int chatList = chatListFromMap(chatCountInformation.value(CHAT_LIST).toMap());
    if (chatList != ChatListUnknown) {
        this->chatListUnreadCounts.insert(QString::number(chatList), chatCountInformation.value("unread_count"));
        emit chatListUnreadCountsUpdated();
    }
    if (chatCountInformation.value(CHAT_LIST_TYPE).toString() == CHAT_LIST_MAIN) {
        this->unreadChatInformation = chatCountInformation;
        emit unreadChatCountUpdated(chatCountInformation);
    }
}

void TDLibWrapper::handleChatDraftMessageUpdated(qlonglong chatId, const QVariantMap &draftMessage, const QString &order)
{
    // Keep our copy up to date, chats can be opened with it (e.g. from a notification)
    const QString chatIdString = QString::number(chatId);
    if (this->chats.contains(chatIdString)) {
        QVariantMap chatInformation = this->getChat(chatIdString);
        chatInformation.insert("draft_message", draftMessage);
        this->chats.insert(chatIdString, chatInformation);
    }
    emit chatDraftMessageUpdated(chatId, draftMessage, order);
}

void TDLibWrapper::handleChatFoldersUpdated(const QVariantList &updatedChatFolders, int updatedMainChatListPosition)
{
    this->chatFolders = updatedChatFolders;
    this->mainChatListPosition = updatedMainChatListPosition;
    // A changed folder can have chats that were not loaded yet
    const bool archiveLoaded = this->loadedChatLists.contains(ChatListArchive);
    this->loadedChatLists.clear();
    if (archiveLoaded) {
        this->loadedChatLists.insert(ChatListArchive);
    }
    emit chatFoldersUpdated();
}

void TDLibWrapper::handleOkReceived(const QString &request)
{
    if (request.startsWith(LOAD_CHAT_LIST + ":")) {
        const int chatList = request.mid(LOAD_CHAT_LIST.length() + 1).toInt();
        // Not in the set anymore if TDLib was restarted in the meantime
        if (this->loadingChatLists.remove(chatList)) {
            this->loadChatList(chatList);
        }
        return;
    }
    emit okReceived(request);
}

QVariantList TDLibWrapper::getChatFolders() const
{
    return this->chatFolders;
}

int TDLibWrapper::getMainChatListPosition() const
{
    return this->mainChatListPosition;
}

QVariantMap TDLibWrapper::getChatListUnreadCounts() const
{
    return this->chatListUnreadCounts;
}

int TDLibWrapper::chatListFromMap(const QVariantMap &chatList)
{
    const QString type(chatList.value(_TYPE).toString());
    if (type == CHAT_LIST_MAIN) {
        return ChatListMain;
    }
    if (type == CHAT_LIST_ARCHIVE) {
        return ChatListArchive;
    }
    if (type == CHAT_LIST_FOLDER) {
        return chatList.value(CHAT_FOLDER_ID).toInt();
    }
    return ChatListUnknown;
}

QVariantMap TDLibWrapper::chatListToMap(int chatList)
{
    QVariantMap chatListMap;
    switch (chatList) {
    case ChatListMain:
        chatListMap.insert(_TYPE, CHAT_LIST_MAIN);
        break;
    case ChatListArchive:
        chatListMap.insert(_TYPE, CHAT_LIST_ARCHIVE);
        break;
    default:
        chatListMap.insert(_TYPE, CHAT_LIST_FOLDER);
        chatListMap.insert(CHAT_FOLDER_ID, chatList);
        break;
    }
    return chatListMap;
}

void TDLibWrapper::handleAvailableReactionsUpdated(qlonglong chatId, const QVariantMap &availableReactions)
{
    LOG("Updating available reactions for chat" << chatId << availableReactions);
    QString chatIdString = QString::number(chatId);
    QVariantMap chatInformation = this->getChat(chatIdString);
    chatInformation.insert(CHAT_AVAILABLE_REACTIONS, availableReactions);
    this->chats.insert(chatIdString, chatInformation);
    emit chatAvailableReactionsUpdated(chatId, availableReactions);

}

void TDLibWrapper::handleBasicGroupUpdated(qlonglong groupId, const QVariantMap &groupInformation)
{
    emit basicGroupUpdated(updateGroup(groupId, groupInformation, &basicGroups)->groupId);
    if (!this->activeChatSearchName.isEmpty() && this->activeChatSearchName == groupInformation.value(USERNAME).toString()) {
        LOG("Found basic group for active search" << this->activeChatSearchName);
        this->activeChatSearchName.clear();
        this->createBasicGroupChat(groupInformation.value(ID).toString(), "openDirectly");
    }
}

void TDLibWrapper::handleSuperGroupUpdated(qlonglong groupId, const QVariantMap &groupInformation)
{
    emit superGroupUpdated(updateGroup(groupId, groupInformation, &superGroups)->groupId);
    if (!this->activeChatSearchName.isEmpty() && this->activeChatSearchName == groupInformation.value(USERNAME).toString()) {
        LOG("Found supergroup for active search" << this->activeChatSearchName);
        this->activeChatSearchName.clear();
        this->createSupergroupChat(groupInformation.value(ID).toString(), "openDirectly");
    }
}

void TDLibWrapper::handleStickerSets(const QVariantList &stickerSets)
{
    QListIterator<QVariant> stickerSetIterator(stickerSets);
    while (stickerSetIterator.hasNext()) {
        QVariantMap stickerSet = stickerSetIterator.next().toMap();
        this->getStickerSet(stickerSet.value(ID).toString());
    }
    emit this->stickerSetsReceived(stickerSets);
}

void TDLibWrapper::handleEmojiSearchCompleted(const QString &queryString, const QVariantList &resultList)
{
    LOG("Emoji search completed" << queryString);
    emit emojiSearchSuccessful(resultList);
}

void TDLibWrapper::handleOpenWithChanged()
{
    if (this->appSettings->getUseOpenWith()) {
        this->initializeOpenWith();
    } else {
        this->removeOpenWith();
    }
}

void TDLibWrapper::handleSecretChatReceived(qlonglong secretChatId, const QVariantMap &secretChat)
{
    this->secretChats.insert(secretChatId, secretChat);
    emit secretChatReceived(secretChatId, secretChat);
}

void TDLibWrapper::handleSecretChatUpdated(qlonglong secretChatId, const QVariantMap &secretChat)
{
    this->secretChats.insert(secretChatId, secretChat);
    emit secretChatUpdated(secretChatId, secretChat);
}

void TDLibWrapper::handleStorageOptimizerChanged()
{
    setOptionBoolean("use_storage_optimizer", appSettings->storageOptimizer());
}

void TDLibWrapper::handleChatActionUpdated(qlonglong chatId, int topicId, const QVariantMap &senderId, const QString &actionType)
{
    // TDLib also sends chatActionCancel when an action times out or the message has arrived,
    // so there is no need for timers here. "Watching" is only about animated emojis.
    const bool isActive = !actionType.isEmpty() && actionType != QStringLiteral("chatActionCancel")
            && actionType != QStringLiteral("chatActionWatchingAnimations");

    QVariantList actions(this->chatActions.value(chatId));
    int index = -1;
    for (int i = 0; i < actions.size(); i++) {
        const QVariantMap action(actions.at(i).toMap());
        if (action.value("sender_id").toMap() == senderId && action.value(FORUM_TOPIC_ID).toInt() == topicId) {
            index = i;
            break;
        }
    }
    if (index >= 0) {
        if (isActive && actions.at(index).toMap().value("action_type").toString() == actionType) {
            return; // Repeated every few seconds as long as it goes on
        }
        actions.removeAt(index);
    } else if (!isActive) {
        return;
    }
    if (isActive) {
        QVariantMap chatAction;
        chatAction.insert("sender_id", senderId);
        chatAction.insert(FORUM_TOPIC_ID, topicId);
        chatAction.insert("action_type", actionType);
        actions.append(chatAction);
    }
    if (actions.isEmpty()) {
        this->chatActions.remove(chatId);
    } else {
        this->chatActions.insert(chatId, actions);
    }
    emit chatActionsUpdated(QString::number(chatId), actions);
}

void TDLibWrapper::handleSpeechRecognitionTrialUpdated(const QVariantMap &trial)
{
    this->speechRecognitionTrial = trial;
    emit speechRecognitionTrialChanged();
}

void TDLibWrapper::handleErrorReceived(int code, const QString &message, const QString &extra)
{
    if (!extra.isEmpty()) {
        QStringList parts(extra.split(':'));
        if (parts.size() == 3 && parts.at(0) == QStringLiteral("getMessage")) {
            emit messageNotFound(parts.at(1).toLongLong(), parts.at(2).toLongLong());
        } else if (parts.size() == 2 && parts.at(0) == QStringLiteral("getChatScheduledMessages")) {
            // A background lookup: treat a failure as "nothing scheduled" rather than showing
            // TDLib's error text, and so the scheduled messages page doesn't wait forever
            LOG("Could not get scheduled messages" << parts.at(1) << code << message);
            emit scheduledMessagesReceived(parts.at(1).toLongLong(), QVariantList());
            return;
        } else if (parts.size() == 3 && parts.at(0) == QStringLiteral("searchChatMedia")) {
            // The viewer then just keeps what it already shows
            LOG("Could not get chat media" << parts.at(1) << parts.at(2) << code << message);
            emit chatMediaReceived(parts.at(1).toLongLong(), parts.at(2), QVariantList());
            return;
        } else if (parts.size() == 2 && parts.at(0) == QStringLiteral("getChatPinnedMessages")) {
            LOG("Could not get pinned messages" << parts.at(1) << code << message);
            emit pinnedMessagesReceived(parts.at(1).toLongLong(), QVariantList());
            return;
        } else if (parts.size() == 3 && parts.at(0) == QStringLiteral("searchChatSharedMessages")) {
            // Treat a failure as "nothing (more) shared", so the tab stops loading
            LOG("Could not get shared messages" << parts.at(1) << parts.at(2) << code << message);
            emit sharedMessagesReceived(parts.at(1).toLongLong(), parts.at(2), QVariantList(), 0, 0);
            return;
        } else if (parts.size() == 3 && parts.at(0) == QStringLiteral("searchInChat")) {
            // Show "no matches" rather than TDLib's error text
            LOG("In-chat search failed" << parts.at(1) << code << message);
            emit chatSearchResultsReceived(parts.at(1).toLongLong(), parts.at(2).toInt(), QVariantList(), 0);
            return;
        } else if (parts.size() == 2 && parts.at(0) == QStringLiteral("sendChatAction")) {
            // Sent in the background while typing, not worth bothering the user with
            LOG("Could not send chat action" << parts.at(1) << code << message);
            return;
        } else if (parts.size() == 2 && parts.at(0) == QStringLiteral("translateMessageText")) {
            // Shown by whoever asked for the translation
            LOG("Could not translate message" << parts.at(1) << code << message);
            emit messageTranslationFailed(parts.at(1).toInt(), code, message);
            return;
        } else if (parts.size() == 3 && parts.at(0) == QStringLiteral("recognizeSpeech")) {
            LOG("Could not recognize speech" << parts.at(1) << parts.at(2) << code << message);
            emit speechRecognitionFailed(parts.at(1).toLongLong(), parts.at(2).toLongLong(), message);
            return;
        } else if (parts.size() == 2 && parts.at(0) == LOAD_CHAT_LIST) {
            // 404 is the regular end of the list, anything else is retried the
            // next time the list is opened
            const int chatList = parts.at(1).toInt();
            LOG("Finished loading chat list" << chatList << code << message);
            if (this->loadingChatLists.remove(chatList) && code == 404) {
                this->loadedChatLists.insert(chatList);
            }
            return;
        } else if (parts.size() == 2 && parts.at(0) == QStringLiteral("getForumTopics")) {
            // The error is still shown, but the page must not keep waiting for the list
            emit forumTopicsReceived(parts.at(1).toLongLong(), QVariantList(), -1, QVariantMap());
        } else if (parts.size() == 3 && parts.at(0) == QStringLiteral("getForumTopic")) {
            // Only refreshes what is shown already
            LOG("Could not get forum topic" << parts.at(1) << parts.at(2) << code << message);
            return;
        }
    }
    emit errorReceived(code, message, extra);
}

void TDLibWrapper::handleMessageInformation(qlonglong chatId, qlonglong messageId, const QVariantMap &receivedInformation)
{
    QString extraInformation = receivedInformation.value(_EXTRA).toString();
    if (extraInformation.startsWith("getChatPinnedMessage:")) {
        emit chatPinnedMessageUpdated(chatId, messageId);
    }
    emit receivedMessage(chatId, messageId, receivedInformation);
}

void TDLibWrapper::handleMessageIsPinnedUpdated(qlonglong chatId, qlonglong messageId, bool isPinned)
{
    if (isPinned) {
        emit chatPinnedMessageUpdated(chatId, messageId);
    } else {
        emit chatPinnedMessageUpdated(chatId, 0);
        this->getChatPinnedMessage(chatId);
    }
}

void TDLibWrapper::handleUserPrivacySettingRules(const QVariantMap &rules)
{
    const UserPrivacySetting usedSetting = static_cast<UserPrivacySetting>(rules.value(_EXTRA).toInt());
    const QVariantList givenRules = rules.value(RULES).toList();
    this->userPrivacySettingRules.insert(usedSetting, givenRules);
    emit userPrivacySettingUpdated(usedSetting, appliedUserPrivacySettingRule(givenRules));
}

void TDLibWrapper::handleUpdatedUserPrivacySettingRules(const QVariantMap &updatedRules)
{
    const UserPrivacySetting usedSetting = userPrivacySetting(updatedRules.value("setting").toMap().value(_TYPE).toString());
    if (usedSetting != UserPrivacySetting::SettingUnknown) {
        QVariantMap rawRules = updatedRules.value(RULES).toMap();
        rawRules.insert(_EXTRA, usedSetting);
        this->handleUserPrivacySettingRules(rawRules);
    }
}

void TDLibWrapper::handleSponsoredMessage(qlonglong chatId, const QVariantMap &message)
{
    switch (appSettings->getSponsoredMess()) {
    case AppSettings::SponsoredMessHandle:
        emit sponsoredMessageReceived(chatId, message);
        break;
    case AppSettings::SponsoredMessAutoView:
        LOG("Auto-viewing sponsored message");
        viewMessage(chatId, message.value(MESSAGE_ID).toULongLong(), false);
        break;
    case AppSettings::SponsoredMessIgnore:
        LOG("Ignoring sponsored message");
        break;
    }
}

void TDLibWrapper::handleActiveEmojiReactionsUpdated(const QStringList& emojis)
{
    if (activeEmojiReactions != emojis) {
        activeEmojiReactions = emojis;
        LOG(emojis.count() << "reaction(s) available");
        emit reactionsUpdated();
    }
}

void TDLibWrapper::handleNetworkConfigurationChanged(const QNetworkConfiguration &config)
{
    LOG("A network configuration changed: " << config.bearerTypeName() << config.state());
    LOG("Checking overall network state...");

    bool wifiFound = false;
    bool mobileFound = false;

    QList<QNetworkConfiguration> activeConfigurations = networkConfigurationManager->allConfigurations(QNetworkConfiguration::Active);
    QListIterator<QNetworkConfiguration> configurationIterator(activeConfigurations);
    while (configurationIterator.hasNext()) {
        QNetworkConfiguration activeConfiguration = configurationIterator.next();
        if (activeConfiguration.bearerType() == QNetworkConfiguration::BearerWLAN
                || activeConfiguration.bearerType() == QNetworkConfiguration::BearerEthernet) {
            LOG("Active WiFi found...");
            wifiFound = true;
        }
        if (activeConfiguration.bearerType() == QNetworkConfiguration::Bearer2G
                || activeConfiguration.bearerType() == QNetworkConfiguration::Bearer3G
                || activeConfiguration.bearerType() == QNetworkConfiguration::Bearer4G
                || activeConfiguration.bearerType() == QNetworkConfiguration::BearerCDMA2000
                || activeConfiguration.bearerType() == QNetworkConfiguration::BearerEVDO
                || activeConfiguration.bearerType() == QNetworkConfiguration::BearerHSPA
                || activeConfiguration.bearerType() == QNetworkConfiguration::BearerLTE
                || activeConfiguration.bearerType() == QNetworkConfiguration::BearerWCDMA) {
            LOG("Active mobile connection found...");
            mobileFound = true;
        }
    }
    if (wifiFound) {
        this->setNetworkType(NetworkType::WiFi);
    } else if (mobileFound) {
        this->setNetworkType(NetworkType::Mobile);
    } else {
        this->setNetworkType(NetworkType::None);
    }
}

void TDLibWrapper::handleGetPageSourceFinished()
{
    LOG("TDLibWrapper::handleGetPageSourceFinished");
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
        return;
    }

    QString requestAddress = reply->request().url().toString();

    QVariant contentTypeHeader = reply->header(QNetworkRequest::ContentTypeHeader);
    if (!contentTypeHeader.isValid()) {
        return;
    }
    LOG("Page source content type header: " + contentTypeHeader.toString());
    if (contentTypeHeader.toString().indexOf("text/html", 0, Qt::CaseInsensitive) == -1) {
        LOG(requestAddress + " is not HTML, not searching for TG URL...");
        return;
    }

    QString charset = "UTF-8";
    QRegularExpression charsetRegularExpression("charset\\s*\\=[\\s\\\"\\\']*([^\\s\\\"\\\'\\,>]*)");
    QRegularExpressionMatchIterator matchIterator = charsetRegularExpression.globalMatch(contentTypeHeader.toString());
    QStringList availableCharsets;
    while (matchIterator.hasNext()) {
        QRegularExpressionMatch nextMatch = matchIterator.next();
        QString currentCharset = nextMatch.captured(1).toUpper();
        LOG("Available page source charset: " << currentCharset);
        availableCharsets.append(currentCharset);
    }
    if (availableCharsets.size() > 0 && !availableCharsets.contains("UTF-8")) {
        // If we haven't received the requested UTF-8, we simply use the last one which we received in the header
        charset = availableCharsets.last();
    }
    LOG("Charset for " << requestAddress << ": " << charset);

    QByteArray rawDocument = reply->readAll();
    QTextCodec *codec = QTextCodec::codecForName(charset.toUtf8());
    if (codec == nullptr){
      return;
    }
    QString resultDocument = codec->toUnicode(rawDocument);
    QRegExp urlRegex("href\\=\"(tg\\:[^\"]+)\\\"");
    if (urlRegex.indexIn(resultDocument) != -1) {
        LOG("TG URL found: " + urlRegex.cap(1));
        emit tgUrlFound(urlRegex.cap(1));
    }
}

void TDLibWrapper::handleApplicationStateChanged(Qt::ApplicationState state) {
    this->tdLibReceiver->setPowerSavingMode(this->windowClosed || state != Qt::ApplicationState::ApplicationActive);
}

void TDLibWrapper::setWindowClosed(bool closed)
{
    this->windowClosed = closed;
    this->handleApplicationStateChanged(qGuiApp->applicationState());
}

QVariantMap& TDLibWrapper::fillTdlibParameters(QVariantMap& parameters)
{
    parameters.insert("api_id", TDLIB_API_ID);
    parameters.insert("api_hash", TDLIB_API_HASH);
    parameters.insert("database_directory", QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/tdlib");
    bool onlineOnlyMode = this->appSettings->onlineOnlyMode();
    parameters.insert("use_file_database", !onlineOnlyMode);
    parameters.insert("use_chat_info_database", !onlineOnlyMode);
    parameters.insert("use_message_database", !onlineOnlyMode);
    parameters.insert("use_secret_chats", true);
    parameters.insert("system_language_code", QLocale::system().name());
    QSettings hardwareSettings("/etc/hw-release", QSettings::NativeFormat);
    parameters.insert("device_model", hardwareSettings.value("NAME", "Unknown Mobile Device").toString());
    parameters.insert("system_version", QSysInfo::prettyProductName());
    parameters.insert("application_version", "0.18");
    parameters.insert("enable_storage_optimizer", appSettings->storageOptimizer());
    // parameters.insert("use_test_dc", true);
    return parameters;
}

void TDLibWrapper::setInitialParameters()
{
    LOG("Sending initial parameters to TD Lib");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setTdlibParameters");
    // tdlibParameters were inlined between 1.8.5 and 1.8.6
    // See https://github.com/tdlib/td/commit/f6a2ecd
    if (versionNumber > VERSION_NUMBER(1,8,5)) {
        fillTdlibParameters(requestObject);
    } else {
        QVariantMap initialParameters;
        fillTdlibParameters(initialParameters);
        requestObject.insert("parameters", initialParameters);
    }
    this->sendRequest(requestObject);
}

void TDLibWrapper::setEncryptionKey()
{
    LOG("Setting database encryption key");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "checkDatabaseEncryptionKey");
    // see https://github.com/tdlib/td/issues/188#issuecomment-379536139
    requestObject.insert("encryption_key", "");
    this->sendRequest(requestObject);
}

void TDLibWrapper::setLogVerbosityLevel()
{
    LOG("Setting log verbosity level to something less chatty");
    QVariantMap requestObject;
    requestObject.insert(_TYPE, "setLogVerbosityLevel");
    requestObject.insert("new_verbosity_level", 2);
    this->sendRequest(requestObject);
}

void TDLibWrapper::initializeOpenWith()
{
    LOG("Initialize open-with");LOG("Checking standard open URL file...");

    const QStringList sailfishOSVersion = QSysInfo::productVersion().split(".");
    int sailfishOSMajorVersion = sailfishOSVersion.value(0).toInt();
    int sailfishOSMinorVersion = sailfishOSVersion.value(1).toInt();

    const QString applicationsLocation(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation));
    const QString openUrlFilePath(applicationsLocation + "/open-url.desktop");
    if (sailfishOSMajorVersion < 4 || ( sailfishOSMajorVersion == 4 && sailfishOSMinorVersion < 2 )) {
        if (QFile::exists(openUrlFilePath)) {
            LOG("Standard open URL file exists, good!");
        } else {
            LOG("Copying standard open URL file to " << openUrlFilePath);
            QFile::copy("/usr/share/applications/open-url.desktop", openUrlFilePath);
            QProcess::startDetached("update-desktop-database " + applicationsLocation);
        }
    } else {
        const QString sailfishBrowserFilePath(applicationsLocation + "/sailfish-browser.desktop");
        if (QFile::exists(sailfishBrowserFilePath)) {
            LOG("Removing existing local Sailfish browser file, that was not working as expected in 0.10...!");
            QFile::remove(sailfishBrowserFilePath);
            QProcess::startDetached("update-desktop-database " + applicationsLocation);
        }
        if (QFile::exists(openUrlFilePath)) {
            LOG("Old open URL file exists, that needs to go away...!");
            QFile::remove(openUrlFilePath);
            QProcess::startDetached("update-desktop-database " + applicationsLocation);
        }
        // Something special for Verla...
        if (sailfishOSMajorVersion == 4 && sailfishOSMinorVersion == 2) {
            LOG("Creating open URL file at " << openUrlFilePath);
            QFile openUrlFile(openUrlFilePath);
            if (openUrlFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
                QTextStream fileOut(&openUrlFile);
                fileOut.setCodec("UTF-8");
                fileOut << QString("[Desktop Entry]").toUtf8() << "\n";
                fileOut << QString("Type=Application").toUtf8() << "\n";
                fileOut << QString("Name=Browser").toUtf8() << "\n";
                fileOut << QString("Icon=icon-launcher-browser").toUtf8() << "\n";
                fileOut << QString("NoDisplay=true").toUtf8() << "\n";
                fileOut << QString("X-MeeGo-Logical-Id=sailfish-browser-ap-name").toUtf8() << "\n";
                fileOut << QString("X-MeeGo-Translation-Catalog=sailfish-browser").toUtf8() << "\n";
                fileOut << QString("MimeType=text/html;x-scheme-handler/http;x-scheme-handler/https;").toUtf8() << "\n";
                fileOut << QString("X-Maemo-Service=org.sailfishos.browser.ui").toUtf8() << "\n";
                fileOut << QString("X-Maemo-Object-Path=/ui").toUtf8() << "\n";
                fileOut << QString("X-Maemo-Method=org.sailfishos.browser.ui.openUrl").toUtf8() << "\n";
                fileOut.flush();
                openUrlFile.close();
                QProcess::startDetached("update-desktop-database " + applicationsLocation);
            }
        }
    }

    const QString desktopFilePath(applicationsLocation + "/harbour-gtgram-open-url.desktop");
    QFile desktopFile(desktopFilePath);
    if (desktopFile.exists()) {
        LOG("GTgram open-with file existing, removing...");
        desktopFile.remove();
        QProcess::startDetached("update-desktop-database " + applicationsLocation);
    }
    LOG("Creating GTgram open-with file at " << desktopFile.fileName());
    if (desktopFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream fileOut(&desktopFile);
        fileOut.setCodec("UTF-8");
        fileOut << QString("[Desktop Entry]").toUtf8() << "\n";
        fileOut << QString("Type=Application").toUtf8() << "\n";
        fileOut << QString("Name=GTgram").toUtf8() << "\n";
        fileOut << QString("Icon=harbour-gtgram").toUtf8() << "\n";
        fileOut << QString("NotShowIn=X-MeeGo;").toUtf8() << "\n";
        if (sailfishOSMajorVersion < 4 || ( sailfishOSMajorVersion == 4 && sailfishOSMinorVersion < 1 )) {
            fileOut << QString("MimeType=text/html;x-scheme-handler/http;x-scheme-handler/https;x-scheme-handler/tg;").toUtf8() << "\n";
        } else {
            fileOut << QString("MimeType=x-url-handler/t.me;x-scheme-handler/tg;").toUtf8() << "\n";
        }
        fileOut << QString("X-Maemo-Service=de.ygriega.gtgram").toUtf8() << "\n";
        fileOut << QString("X-Maemo-Object-Path=/de/ygriega/gtgram").toUtf8() << "\n";
        fileOut << QString("X-Maemo-Method=de.ygriega.gtgram.openUrl").toUtf8() << "\n";
        fileOut << QString("Hidden=true;").toUtf8() << "\n";
        fileOut.flush();
        desktopFile.close();
        QProcess::startDetached("update-desktop-database " + applicationsLocation);
    }

    QString dbusPathName = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/dbus-1/services";
    QDir dbusPath(dbusPathName);
    if (!dbusPath.exists()) {
        LOG("Creating D-Bus directory" << dbusPathName);
        dbusPath.mkpath(dbusPathName);
    }
    QString dbusServiceFileName = dbusPathName + "/de.ygriega.gtgram.service";
    QFile dbusServiceFile(dbusServiceFileName);
    if (dbusServiceFile.exists()) {
        LOG("D-BUS service file existing, removing to ensure proper re-creation...");
        dbusServiceFile.remove();
    }
    LOG("Creating D-Bus service file at" << dbusServiceFile.fileName());
    if (dbusServiceFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QTextStream fileOut(&dbusServiceFile);
        fileOut.setCodec("UTF-8");
        fileOut << QString("[D-BUS Service]").toUtf8() << "\n";
        fileOut << QString("Name=de.ygriega.gtgram").toUtf8() << "\n";
        // D-Bus activation execs this directly, with no shell and no PATH
        // lookup - a bare "sailjail" (as opposed to Jolla's own services,
        // which all use absolute paths) fails ExecFailed whenever this is
        // actually needed, i.e. whenever GTgram isn't already running. That
        // silently swallows notification taps while backgrounded/closed.
        fileOut << QString("Exec=/usr/bin/invoker -s --type=generic /usr/bin/sailjail -p harbour-gtgram.desktop /usr/bin/harbour-gtgram -prestart").toUtf8() << "\n";
        fileOut.flush();
        dbusServiceFile.close();
    }
}

void TDLibWrapper::removeOpenWith()
{
    LOG("Remove open-with");
    QFile::remove(QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation) + "/harbour-gtgram-open-url.desktop");
    QProcess::startDetached("update-desktop-database " + QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation));
}

const TDLibWrapper::Group *TDLibWrapper::updateGroup(qlonglong groupId, const QVariantMap &groupInfo, QHash<qlonglong,Group*> *groups)
{
    Group* group = groups->value(groupId);
    if (!group) {
        group = new Group(groupId);
        groups->insert(groupId, group);
    }
    group->groupInfo = groupInfo;
    return group;
}

const TDLibWrapper::Group* TDLibWrapper::getGroup(qlonglong groupId) const
{
    if (groupId) {
        const Group* group = superGroups.value(groupId);
        return group ? group : basicGroups.value(groupId);
    }
    return Q_NULLPTR;
}

TDLibWrapper::ChatType TDLibWrapper::chatTypeFromString(const QString &type)
{
    return (type == QStringLiteral("chatTypePrivate")) ? ChatTypePrivate :
        (type == QStringLiteral("chatTypeBasicGroup")) ? ChatTypeBasicGroup :
        (type == QStringLiteral("chatTypeSupergroup")) ? ChatTypeSupergroup :
        (type == QStringLiteral("chatTypeSecret")) ?  ChatTypeSecret :
        ChatTypeUnknown;
}

TDLibWrapper::ChatMemberStatus TDLibWrapper::chatMemberStatusFromString(const QString &status)
{
    // Most common ones first
    return (status == QStringLiteral("chatMemberStatusMember")) ? ChatMemberStatusMember :
        (status == QStringLiteral("chatMemberStatusLeft")) ? ChatMemberStatusLeft :
        (status == QStringLiteral("chatMemberStatusCreator")) ? ChatMemberStatusCreator :
        (status == QStringLiteral("chatMemberStatusAdministrator")) ?  ChatMemberStatusAdministrator :
        (status == QStringLiteral("chatMemberStatusRestricted")) ? ChatMemberStatusRestricted :
        (status == QStringLiteral("chatMemberStatusBanned")) ?  ChatMemberStatusBanned :
                                                                ChatMemberStatusUnknown;
}

TDLibWrapper::SecretChatState TDLibWrapper::secretChatStateFromString(const QString &state)
{
    return (state == QStringLiteral("secretChatStateClosed")) ? SecretChatStateClosed :
        (state == QStringLiteral("secretChatStatePending")) ? SecretChatStatePending :
        (state == QStringLiteral("secretChatStateReady")) ? SecretChatStateReady :
        SecretChatStateUnknown;
}

TDLibWrapper::ChatMemberStatus TDLibWrapper::Group::chatMemberStatus() const
{
    const QString statusType(groupInfo.value(STATUS).toMap().value(_TYPE).toString());
    return statusType.isEmpty() ? ChatMemberStatusUnknown : chatMemberStatusFromString(statusType);
}
