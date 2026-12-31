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
#ifndef TDLIBWRAPPER_H
#define TDLIBWRAPPER_H

#include <QCoreApplication>
#include <QUrl>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QSet>
#include <QNetworkAccessManager>
#include <QNetworkConfigurationManager>
#include <td/telegram/td_json_client.h>
#include "tdlibreceiver.h"
#include "dbusadaptor.h"
#include "dbusinterface.h"
#include "emojisearchworker.h"
#include "appsettings.h"
#include "mceinterface.h"

class TDLibWrapper : public QObject
{
    Q_OBJECT
    Q_PROPERTY(AuthorizationState authorizationState READ getAuthorizationState NOTIFY authorizationStateChanged)
    Q_PROPERTY(QVariantMap userInformation READ getUserInformation NOTIFY ownUserUpdated)
    Q_PROPERTY(QVariantMap speechRecognitionTrial READ getSpeechRecognitionTrial NOTIFY speechRecognitionTrialChanged)
    Q_PROPERTY(QVariantList chatFolders READ getChatFolders NOTIFY chatFoldersUpdated)
    Q_PROPERTY(int mainChatListPosition READ getMainChatListPosition NOTIFY chatFoldersUpdated)
    Q_PROPERTY(QVariantMap chatListUnreadCounts READ getChatListUnreadCounts NOTIFY chatListUnreadCountsUpdated)

public:
    explicit TDLibWrapper(AppSettings *appSettings, MceInterface *mceInterface, QObject *parent = nullptr);
    ~TDLibWrapper();

    enum AuthorizationState {
        Closed,
        Closing,
        LoggingOut,
        AuthorizationReady,
        WaitCode,
        WaitEncryptionKey,
        WaitOtherDeviceConfirmation,
        WaitPassword,
        WaitPhoneNumber,
        WaitRegistration,
        WaitTdlibParameters,
        AuthorizationStateClosed,
        AuthorizationStateLoggingOut
    };
    Q_ENUM(AuthorizationState)

    enum ConnectionState {
        Connecting,
        ConnectingToProxy,
        ConnectionReady,
        Updating,
        WaitingForNetwork
    };
    Q_ENUM(ConnectionState)

    enum ChatType {
        ChatTypeUnknown,
        ChatTypePrivate,
        ChatTypeBasicGroup,
        ChatTypeSupergroup,
        ChatTypeSecret
    };
    Q_ENUM(ChatType)

    enum ChatMemberStatus {
        ChatMemberStatusUnknown,
        ChatMemberStatusCreator,
        ChatMemberStatusAdministrator,
        ChatMemberStatusMember,
        ChatMemberStatusRestricted,
        ChatMemberStatusLeft,
        ChatMemberStatusBanned
    };
    Q_ENUM(ChatMemberStatus)

    enum SecretChatState {
        SecretChatStateUnknown,
        SecretChatStateClosed,
        SecretChatStatePending,
        SecretChatStateReady,
    };
    Q_ENUM(SecretChatState)

    enum UserPrivacySetting {
        SettingAllowCalls,
        SettingAllowChatInvites,
        SettingAllowFindingByPhoneNumber,
        SettingAllowPeerToPeerCalls,
        SettingShowBio,
        SettingShowBirthdate,
        SettingShowLinkInForwardedMessages,
        SettingShowPhoneNumber,
        SettingShowProfilePhoto,
        SettingShowStatus,
        SettingUnknown
    };
    Q_ENUM(UserPrivacySetting)

    enum UserPrivacySettingRule {
        RuleAllowAll,
        RuleAllowContacts,
        RuleRestrictAll
    };
    Q_ENUM(UserPrivacySettingRule)

    enum NetworkType {
        Mobile,
        MobileRoaming,
        None,
        Other,
        WiFi
    };
    Q_ENUM(NetworkType)

    // Identifies a chat list by a plain number. Telegram's own folder IDs start
    // at 2, so any larger value is the ID of a chat folder.
    enum ChatList {
        ChatListUnknown = -1,
        ChatListMain = 0,
        ChatListArchive = 1
    };
    Q_ENUM(ChatList)

    class Group {
    public:
        Group(qlonglong id) : groupId(id) { }
        ChatMemberStatus chatMemberStatus() const;
    public:
        const qlonglong groupId;
        QVariantMap groupInfo;
    };

    Q_INVOKABLE QString getVersion();
    Q_INVOKABLE TDLibWrapper::AuthorizationState getAuthorizationState();
    Q_INVOKABLE QVariantMap getAuthorizationStateData();
    Q_INVOKABLE TDLibWrapper::ConnectionState getConnectionState();
    Q_INVOKABLE QVariantMap getUserInformation();
    Q_INVOKABLE QVariantMap getUserInformation(const QString &userId);
    // What accounts without Premium may convert to text: weekly_count, left_count,
    // max_media_duration and next_reset_date. Empty until TDLib has told us.
    QVariantMap getSpeechRecognitionTrial() const;
    Q_INVOKABLE bool hasUserInformation(const QString &userId);
    Q_INVOKABLE QVariantMap getUserInformationByName(const QString &userName);
    Q_INVOKABLE UserPrivacySettingRule getUserPrivacySettingRule(UserPrivacySetting userPrivacySetting);
    Q_INVOKABLE QVariantMap getUnreadMessageInformation();
    Q_INVOKABLE QVariantMap getUnreadChatInformation();
    Q_INVOKABLE QVariantMap getBasicGroup(qlonglong groupId) const;
    Q_INVOKABLE QVariantMap getSuperGroup(qlonglong groupId) const;
    Q_INVOKABLE QVariantMap getChat(const QString &chatId);
    Q_INVOKABLE QVariantMap getSecretChatFromCache(qlonglong secretChatId);
    Q_INVOKABLE QStringList getChatReactions(const QString &chatId);
    Q_INVOKABLE QString getOptionString(const QString &optionName);
    Q_INVOKABLE void copyFileToDownloads(const QString &filePath, bool openAfterCopy = false);
    Q_INVOKABLE void openFileOnDevice(const QString &filePath);
    Q_INVOKABLE void controlScreenSaver(bool enabled);
    Q_INVOKABLE bool getJoinChatRequested();
    Q_INVOKABLE void registerJoinChat();
    QVariantList getChatFolders() const;
    int getMainChatListPosition() const;
    QVariantMap getChatListUnreadCounts() const;

    DBusAdaptor *getDBusAdaptor();

    // Direct TDLib functions
    Q_INVOKABLE void sendRequest(const QVariantMap &requestObject);
    // Closes TDLib cleanly and then ends the process (used by headless push
    // wake-ups and to quit while running in the background).
    void closeAndExit();
    // Without a window GTgram is in the background, whatever the application state says
    void setWindowClosed(bool closed);
    Q_INVOKABLE void setAuthenticationPhoneNumber(const QString &phoneNumber);
    Q_INVOKABLE void setAuthenticationCode(const QString &authenticationCode);
    Q_INVOKABLE void setAuthenticationPassword(const QString &authenticationPassword);
    Q_INVOKABLE void registerUser(const QString &firstName, const QString &lastName);
    Q_INVOKABLE void logout();
    Q_INVOKABLE void getChats();
    Q_INVOKABLE void loadChatList(int chatList);
    Q_INVOKABLE void addChatToList(qlonglong chatId, int chatList);
    Q_INVOKABLE void downloadFile(int fileId);
    Q_INVOKABLE void openChat(const QString &chatId);
    Q_INVOKABLE void closeChat(const QString &chatId);
    Q_INVOKABLE void sendChatAction(const QString &chatId, const QString &actionType);
    Q_INVOKABLE QVariantList getChatActions(const QString &chatId) const;
    Q_INVOKABLE void joinChat(const QString &chatId);
    Q_INVOKABLE void leaveChat(const QString &chatId);
    Q_INVOKABLE void deleteChat(qlonglong chatId);
    // Forum topics (groups split into topics)
    Q_INVOKABLE bool showsForumTopics(const QVariantMap &chatInformation) const;
    Q_INVOKABLE void getForumTopics(qlonglong chatId, const QVariantMap &offset = QVariantMap());
    Q_INVOKABLE void getForumTopic(qlonglong chatId, int topicId);
    Q_INVOKABLE void getForumTopicHistory(qlonglong chatId, int topicId, qlonglong fromMessageId = 0, int offset = -1, int limit = 50);
    Q_INVOKABLE void viewForumTopicMessage(qlonglong chatId, qlonglong messageId);
    Q_INVOKABLE void setForumTopicNotificationSettings(qlonglong chatId, int topicId, const QVariantMap &notificationSettings);
    Q_INVOKABLE void setOpenedForumTopic(qlonglong chatId, int topicId);
    Q_INVOKABLE void unsetOpenedForumTopic(qlonglong chatId, int topicId);
    Q_INVOKABLE void getChatHistory(qlonglong chatId, qlonglong fromMessageId = 0, int offset = -1, int limit = 50, bool onlyLocal = false);
    // Gets a part of the chat history, answered by lastIncomingMessageSearched()
    void searchLastIncomingMessage(qlonglong chatId, qlonglong fromMessageId, bool onlyLocal);
    Q_INVOKABLE void openMessageContent(qlonglong chatId, qlonglong messageId);
    Q_INVOKABLE void viewMessage(qlonglong chatId, qlonglong messageId, bool force);
    Q_INVOKABLE void pinMessage(const QString &chatId, const QString &messageId, bool disableNotification = false);
    Q_INVOKABLE void unpinMessage(const QString &chatId, const QString &messageId);
    Q_INVOKABLE void sendTextMessage(qlonglong chatId, const QString &message, qlonglong replyToMessageId = 0, const QVariantMap &sendOptions = QVariantMap());
    Q_INVOKABLE void sendPhotoMessage(qlonglong chatId, const QString &filePath, const QString &message, qlonglong replyToMessageId = 0, const QVariantMap &sendOptions = QVariantMap());
    // files: list of { type: "photo" | "video" | "document", filePath }
    Q_INVOKABLE void sendFiles(qlonglong chatId, const QVariantList &files, const QString &message, qlonglong replyToMessageId = 0, const QVariantMap &sendOptions = QVariantMap());
    Q_INVOKABLE void sendVideoMessage(qlonglong chatId, const QString &filePath, const QString &message, qlonglong replyToMessageId = 0, const QVariantMap &sendOptions = QVariantMap());
    Q_INVOKABLE void sendDocumentMessage(qlonglong chatId, const QString &filePath, const QString &message, qlonglong replyToMessageId = 0, const QVariantMap &sendOptions = QVariantMap());
    Q_INVOKABLE void sendVoiceNoteMessage(qlonglong chatId, const QString &filePath, const QString &message, qlonglong replyToMessageId = 0, const QVariantMap &sendOptions = QVariantMap(), int durationSeconds = 0);
    Q_INVOKABLE void sendLocationMessage(qlonglong chatId, double latitude, double longitude, double horizontalAccuracy, qlonglong replyToMessageId = 0, const QVariantMap &sendOptions = QVariantMap());
    Q_INVOKABLE void sendStickerMessage(qlonglong chatId, const QString &fileId, qlonglong replyToMessageId = 0);
    Q_INVOKABLE void sendPollMessage(qlonglong chatId, const QString &question, const QVariantList &options, bool anonymous, int correctOption, bool multiple, const QString &explanation, qlonglong replyToMessageId = 0);
    Q_INVOKABLE void forwardMessages(const QString &chatId, const QString &fromChatId, const QVariantList &messageIds, bool sendCopy, bool removeCaption, bool disableNotification = false, int topicId = 0);
    Q_INVOKABLE void getMessage(qlonglong chatId, qlonglong messageId);
    Q_INVOKABLE void getMessageProperties(qlonglong chatId, qlonglong messageId);
    // The text arrives as part of the message content (speech_recognition_result)
    Q_INVOKABLE void recognizeSpeech(qlonglong chatId, qlonglong messageId);
    // Returns the id with which messageTranslated or messageTranslationFailed will be emitted
    Q_INVOKABLE int translateMessageText(qlonglong chatId, qlonglong messageId, const QString &toLanguageCode);
    Q_INVOKABLE void getChatScheduledMessages(qlonglong chatId);
    Q_INVOKABLE void getChatPinnedMessages(qlonglong chatId);
    Q_INVOKABLE void searchChatSharedMessages(qlonglong chatId, const QString &filter, qlonglong fromMessageId = 0, int limit = 50);
    Q_INVOKABLE void searchChatMedia(qlonglong chatId, qlonglong fromMessageId, int offset, int limit, const QString &requestTag);
    Q_INVOKABLE bool isChatSilentByDefault(qlonglong chatId) const;
    Q_INVOKABLE void setChatSilentByDefault(qlonglong chatId, bool silent);
    Q_INVOKABLE void editMessageSchedulingState(qlonglong chatId, qlonglong messageId, const QVariantMap &sendOptions);
    Q_INVOKABLE void getMessageLinkInfo(const QString &url, const QString &extra = "");
    Q_INVOKABLE void getExternalLinkInfo(const QString &url, const QString &extra = "");
    Q_INVOKABLE void getCallbackQueryAnswer(const QString &chatId, const QString &messageId, const QVariantMap &payload);
    Q_INVOKABLE void getChatPinnedMessage(qlonglong chatId);
    Q_INVOKABLE void getChatSponsoredMessage(qlonglong chatId);
    Q_INVOKABLE void setOptionInteger(const QString &optionName, int optionValue);
    Q_INVOKABLE void setOptionBoolean(const QString &optionName, bool optionValue);
    Q_INVOKABLE void setChatNotificationSettings(const QString &chatId, const QVariantMap &notificationSettings);
    Q_INVOKABLE void editMessageText(const QString &chatId, const QString &messageId, const QString &message);
    Q_INVOKABLE void editMessageCaption(const QString &chatId, const QString &messageId, const QString &caption, bool showCaptionAboveMedia);
    Q_INVOKABLE void deleteMessages(const QString &chatId, const QVariantList messageIds);
    Q_INVOKABLE void getMapThumbnailFile(const QString &chatId, double latitude, double longitude, int width, int height, const QString &extra);
    Q_INVOKABLE void getRecentStickers();
    Q_INVOKABLE void getSavedAnimations();
    Q_INVOKABLE void sendAnimationMessage(qlonglong chatId, int animationFileId, qlonglong replyToMessageId = 0);
    Q_INVOKABLE void getInstalledStickerSets();
    Q_INVOKABLE void getStickerSet(const QString &setId);
    void getCustomEmojiStickers(const QStringList &customEmojiIds);
    Q_INVOKABLE void getSupergroupMembers(const QString &groupId, int limit, int offset);
    Q_INVOKABLE void getGroupFullInfo(const QString &groupId, bool isSuperGroup);
    Q_INVOKABLE void getUserFullInfo(const QString &userId);
    Q_INVOKABLE void createPrivateChat(const QString &userId, const QString &extra);
    Q_INVOKABLE void createNewSecretChat(const QString &userId, const QString &extra);
    Q_INVOKABLE void createSupergroupChat(const QString &supergroupId, const QString &extra);
    Q_INVOKABLE void createBasicGroupChat(const QString &basicGroupId, const QString &extra);
    Q_INVOKABLE void getGroupsInCommon(const QString &userId, int limit, int offset);
    Q_INVOKABLE void getUserProfilePhotos(const QString &userId, int limit, int offset);
    Q_INVOKABLE void setChatPermissions(const QString &chatId, const QVariantMap &chatPermissions);
    Q_INVOKABLE void setChatSlowModeDelay(const QString &chatId, int delay);
    Q_INVOKABLE void setChatDescription(const QString &chatId, const QString &description);
    Q_INVOKABLE void setChatTitle(const QString &chatId, const QString &title);
    Q_INVOKABLE void setBio(const QString &bio);
    Q_INVOKABLE void toggleSupergroupIsAllHistoryAvailable(const QString &groupId, bool isAllHistoryAvailable);
    Q_INVOKABLE void setPollAnswer(const QString &chatId, qlonglong messageId, QVariantList optionIds);
    Q_INVOKABLE void stopPoll(const QString &chatId, qlonglong messageId);
    Q_INVOKABLE void getPollVoters(const QString &chatId, qlonglong messageId, int optionId, int limit, int offset, const QString &extra);
    Q_INVOKABLE void searchPublicChat(const QString &userName, bool doOpenOnFound);
    Q_INVOKABLE void joinChatByInviteLink(const QString &inviteLink);
    Q_INVOKABLE void getDeepLinkInfo(const QString &link);
    Q_INVOKABLE void getContacts();
    Q_INVOKABLE void getSecretChat(qlonglong secretChatId);
    Q_INVOKABLE void closeSecretChat(qlonglong secretChatId);
    Q_INVOKABLE void importContacts(const QVariantList &contacts);
    Q_INVOKABLE void searchChatMessages(qlonglong chatId, const QString &query, qlonglong fromMessageId = 0);
    Q_INVOKABLE void searchChatMessageIds(qlonglong chatId, const QString &query, int requestId, qlonglong fromMessageId = 0);
    Q_INVOKABLE void searchPublicChats(const QString &query);
    Q_INVOKABLE void searchOwnChats(const QString &query);
    Q_INVOKABLE void readAllChatMentions(qlonglong chatId);
    Q_INVOKABLE void readAllChatReactions(qlonglong chatId);
    Q_INVOKABLE void toggleChatIsMarkedAsUnread(qlonglong chatId, bool isMarkedAsUnread);
    Q_INVOKABLE void toggleChatIsPinned(qlonglong chatId, bool isPinned, int chatList = ChatListMain);
    Q_INVOKABLE void setChatDraftMessage(qlonglong chatId, qlonglong threadId, qlonglong replyToMessageId, const QString &draft);
    Q_INVOKABLE void getInlineQueryResults(qlonglong botUserId, qlonglong chatId, const QVariantMap &userLocation, const QString &query, const QString &offset, const QString &extra);
    Q_INVOKABLE void sendInlineQueryResultMessage(qlonglong chatId, qlonglong threadId, qlonglong replyToMessageId, const QString &queryId, const QString &resultId);
    Q_INVOKABLE void sendBotStartMessage(qlonglong botUserId, qlonglong chatId, const QString &parameter, const QString &extra);
    Q_INVOKABLE void cancelDownloadFile(int fileId);
    Q_INVOKABLE void cancelUploadFile(int fileId);
    Q_INVOKABLE void deleteFile(int fileId);
    Q_INVOKABLE void setName(const QString &firstName, const QString &lastName);
    Q_INVOKABLE void setUsername(const QString &userName);
    Q_INVOKABLE void setUserPrivacySettingRule(UserPrivacySetting setting, UserPrivacySettingRule rule);
    Q_INVOKABLE void getUserPrivacySettingRules(UserPrivacySetting setting);
    Q_INVOKABLE void setProfilePhoto(const QString &filePath);
    Q_INVOKABLE void deleteProfilePhoto(const QString &profilePhotoId);
    Q_INVOKABLE void changeStickerSet(const QString &stickerSetId, bool isInstalled);
    Q_INVOKABLE void getActiveSessions();
    Q_INVOKABLE void terminateSession(const QString &sessionId);
    Q_INVOKABLE void getMessageAvailableReactions(qlonglong chatId, qlonglong messageId);
    Q_INVOKABLE void getPageSource(const QString &address);
    Q_INVOKABLE void addMessageReaction(qlonglong chatId, qlonglong messageId, const QString &reaction);
    Q_INVOKABLE void removeMessageReaction(qlonglong chatId, qlonglong messageId, const QString &reaction);
    Q_INVOKABLE void setNetworkType(NetworkType networkType);
    Q_INVOKABLE void setInactiveSessionTtl(int days);
    Q_INVOKABLE void createVoiceCall(const QString &userId, bool isVideo = false);
    Q_INVOKABLE void acceptVoiceCall(qlonglong callId, bool isVideo = false);
    Q_INVOKABLE void discardVoiceCall(qlonglong callId, bool isDisconnected = false, int duration = 0, bool isVideo = false, qlonglong connectionId = 0);
    Q_INVOKABLE void sendCallSignalingData(qlonglong callId, const QByteArray &data);

    // Others (candidates for extraction ;))
    Q_INVOKABLE void searchEmoji(const QString &queryString);
    Q_INVOKABLE void initializeOpenWith();
    Q_INVOKABLE void removeOpenWith();

public:
    const Group* getGroup(qlonglong groupId) const;
    static ChatType chatTypeFromString(const QString &type);
    static ChatMemberStatus chatMemberStatusFromString(const QString &status);
    static SecretChatState secretChatStateFromString(const QString &state);
    static int chatListFromMap(const QVariantMap &chatList);
    static QVariantMap chatListToMap(int chatList);

signals:
    void versionDetected(const QString &version);
    void ownUserIdFound(const QString &ownUserId);
    void authorizationStateChanged(const TDLibWrapper::AuthorizationState &authorizationState, const QVariantMap &authorizationStateData);
    void optionUpdated(const QString &optionName, const QVariant &optionValue);
    void connectionStateChanged(const TDLibWrapper::ConnectionState &connectionState);
    void fileUpdated(int fileId, const QVariantMap &fileInformation);
    void newChatDiscovered(const QString &chatId, const QVariantMap &chatInformation);
    void unreadMessageCountUpdated(const QVariantMap &messageCountInformation);
    void unreadChatCountUpdated(const QVariantMap &chatCountInformation);
    void chatLastMessageUpdated(const QString &chatId, const QString &order, const QVariantMap &lastMessage);
    void chatOrderUpdated(const QString &chatId, const QString &order);
    void chatPinnedUpdated(qlonglong chatId, bool isPinned);
    void chatPositionsUpdated(qlonglong chatId, const QVariantList &positions);
    void chatPositionUpdated(qlonglong chatId, const QVariantMap &position);
    void chatAddedToList(qlonglong chatId, const QVariantMap &chatList);
    void chatRemovedFromList(qlonglong chatId, const QVariantMap &chatList);
    void chatFoldersUpdated();
    void chatListUnreadCountsUpdated();
    void chatReadInboxUpdated(const QString &chatId, const QString &lastReadInboxMessageId, int unreadCount);
    void chatReadOutboxUpdated(const QString &chatId, const QString &lastReadOutboxMessageId);
    void chatAvailableReactionsUpdated(const qlonglong &chatId, const QVariantMap &availableReactions);
    void userUpdated(const QString &userId, const QVariantMap &userInformation);
    void ownUserUpdated(const QVariantMap &userInformation);
    void basicGroupUpdated(qlonglong groupId);
    void superGroupUpdated(qlonglong groupId);
    void chatOnlineMemberCountUpdated(const QString &chatId, int onlineMemberCount);
    void chatActionsUpdated(const QString &chatId, const QVariantList &chatActions);
    void messagesReceived(const QVariantList &messages, int totalCount);
    void lastIncomingMessageSearched(qlonglong chatId, bool onlyLocal, bool succeeded, const QVariantList &messages);
    void sponsoredMessageReceived(qlonglong chatId, const QVariantMap &message);
    void messageLinkInfoReceived(const QString &url, const QVariantMap &messageLinkInfo, const QString &extra);
    void newMessageReceived(qlonglong chatId, const QVariantMap &message);
    void copyToDownloadsSuccessful(const QString &fileName, const QString &filePath);
    void copyToDownloadsError(const QString &fileName, const QString &filePath);
    void receivedMessage(qlonglong chatId, qlonglong messageId, const QVariantMap &message);
    void messagePropertiesReceived(qlonglong chatId, qlonglong messageId, const QVariantMap &messageProperties);
    void messageTranslated(int requestId, const QVariantMap &formattedText);
    void messageTranslationFailed(int requestId, int code, const QString &message);
    void speechRecognitionFailed(qlonglong chatId, qlonglong messageId, const QString &message);
    void speechRecognitionTrialChanged();
    void scheduledMessagesReceived(qlonglong chatId, const QVariantList &messages);
    void pinnedMessagesReceived(qlonglong chatId, const QVariantList &messages);
    void sharedMessagesReceived(qlonglong chatId, const QString &filter, const QVariantList &messages, int totalCount, qlonglong nextFromMessageId);
    void chatSearchResultsReceived(qlonglong chatId, int requestId, const QVariantList &messageIds, int totalCount);
    void chatMediaReceived(qlonglong chatId, const QString &requestTag, const QVariantList &mediaMessages);
    void forumTopicsReceived(qlonglong chatId, const QVariantList &topics, int totalCount, const QVariantMap &nextOffset);
    void forumTopicReceived(qlonglong chatId, const QVariantMap &topic);
    void forumTopicUpdated(qlonglong chatId, int topicId, const QVariantMap &update);
    void forumTopicInfoUpdated(qlonglong chatId, const QVariantMap &topicInfo);
    void messageSendSucceeded(qlonglong messageId, qlonglong oldMessageId, const QVariantMap &message);
    void messageSendFailed(qlonglong messageId, qlonglong oldMessageId, const QVariantMap &message, const QString &errorMessage);
    void activeNotificationsUpdated(const QVariantList notificationGroups);
    void notificationGroupUpdated(const QVariantMap notificationGroupUpdate);
    void notificationUpdated(const QVariantMap updatedNotification);
    void messageUnreadReactionsUpdated(qlonglong chatId, qlonglong messageId, const QVariantList &unreadReactions);
    void reactionNotificationSettingsUpdated(const QVariantMap &settings);
    void chatNotificationSettingsUpdated(const QString &chatId, const QVariantMap chatNotificationSettings);
    void messageContentUpdated(qlonglong chatId, qlonglong messageId, const QVariantMap &newContent);
    void messageEditedUpdated(qlonglong chatId, qlonglong messageId, int editDate, const QVariantMap &replyMarkup);
    void messagesDeleted(qlonglong chatId, const QList<qlonglong> &messageIds);
    void chatsReceived(const QVariantMap &chats);
    void chatReceived(const QVariantMap &chat);
    void secretChatReceived(qlonglong secretChatId, const QVariantMap &secretChat);
    void secretChatUpdated(qlonglong secretChatId, const QVariantMap &secretChat);
    void recentStickersUpdated(const QVariantList &stickerIds);
    void stickersReceived(const QVariantList &stickers);
    void customEmojiStickersReceived(const QVariantList &stickers, bool successful);
    void savedAnimationsReceived(const QVariantList &animations);
    void installedStickerSetsUpdated(const QVariantList &stickerSetIds);
    void stickerSetsReceived(const QVariantList &stickerSets);
    void stickerSetReceived(const QVariantMap &stickerSet);
    void emojiSearchSuccessful(const QVariantList &result);
    void chatMembersReceived(const QString &extra, const QVariantList &members, int totalMembers);
    void userFullInfoReceived(const QVariantMap &userFullInfo);
    void userFullInfoUpdated(const QString &userId, const QVariantMap &userFullInfo);
    void basicGroupFullInfoReceived(const QString &groupId, const QVariantMap &groupFullInfo);
    void supergroupFullInfoReceived(const QString &groupId, const QVariantMap &groupFullInfo);
    void basicGroupFullInfoUpdated(const QString &groupId, const QVariantMap &groupFullInfo);
    void supergroupFullInfoUpdated(const QString &groupId, const QVariantMap &groupFullInfo);
    void userProfilePhotosReceived(const QString &extra, const QVariantList &photos, int totalPhotos);
    void chatPermissionsUpdated(const QString &chatId, const QVariantMap &permissions);
    void chatHasScheduledMessagesUpdated(const QString &chatId, bool hasScheduledMessages);
    void chatPhotoUpdated(qlonglong chatId, const QVariantMap &photo);
    void chatTitleUpdated(const QString &chatId, const QString &title);
    void chatPinnedMessageUpdated(qlonglong chatId, qlonglong pinnedMessageId);
    void usersReceived(const QString &extra, const QVariantList &userIds, int totalUsers);
    void messageSendersReceived(const QString &extra, const QVariantList &senders, int totalUsers);
    void errorReceived(int code, const QString &message, const QString &extra);
    void contactsImported(const QVariantList &importerCount, const QVariantList &userIds);
    void messageNotFound(qlonglong chatId, qlonglong messageId);
    void chatIsMarkedAsUnreadUpdated(qlonglong chatId, bool chatIsMarkedAsUnread);
    void chatSilentByDefaultUpdated(qlonglong chatId, bool silent);
    void chatDraftMessageUpdated(qlonglong chatId, const QVariantMap &draftMessage, const QString &order);
    void inlineQueryResults(const QString &inlineQueryId, const QString &nextOffset, const QVariantList &results, const QString &switchPmText, const QString &switchPmParameter, const QString &extra);
    void callbackQueryAnswer(const QString &text, bool alert, const QString &url);
    void callUpdated(const QVariantMap &call);
    void callSignalingDataReceived(qlonglong callId, const QByteArray &data);
    void userPrivacySettingUpdated(UserPrivacySetting setting, UserPrivacySettingRule rule);
    void messageInteractionInfoUpdated(qlonglong chatId, qlonglong messageId, const QVariantMap &updatedInfo);
    void okReceived(const QString &request);
    void sessionsReceived(int inactive_session_ttl_days, const QVariantList &sessions);
    void openFileExternally(const QString &filePath);
    void availableReactionsReceived(qlonglong messageId, const QStringList &reactions);
    void chatUnreadMentionCountUpdated(qlonglong chatId, int unreadMentionCount);
    void chatUnreadReactionCountUpdated(qlonglong chatId, int unreadReactionCount);
    void tgUrlFound(const QString &tgUrl);
    void reactionsUpdated();

public slots:
    void handleVersionDetected(const QString &version);
    void handleAuthorizationStateChanged(const QString &authorizationState, const QVariantMap authorizationStateData);
    void handleOptionUpdated(const QString &optionName, const QVariant &optionValue);
    void handleConnectionStateChanged(const QString &connectionState);
    void handleUserUpdated(const QVariantMap &updatedUserInformation);
    void handleUserStatusUpdated(const QString &userId, const QVariantMap &userStatusInformation);
    void handleFileUpdated(const QVariantMap &fileInformation);
    void handleNewChatDiscovered(const QVariantMap &chatInformation);
    void handleChatReceived(const QVariantMap &chatInformation);
    void handleChatViewAsTopicsUpdated(qlonglong chatId, bool viewAsTopics);
    void handleUnreadMessageCountUpdated(const QVariantMap &messageCountInformation);
    void handleUnreadChatCountUpdated(const QVariantMap &chatCountInformation);
    void handleChatDraftMessageUpdated(qlonglong chatId, const QVariantMap &draftMessage, const QString &order);
    void handleChatFoldersUpdated(const QVariantList &updatedChatFolders, int updatedMainChatListPosition);
    void handleOkReceived(const QString &request);
    void handleAvailableReactionsUpdated(qlonglong chatId, const QVariantMap &availableReactions);
    void handleChatDefaultDisableNotificationUpdated(qlonglong chatId, bool defaultDisableNotification);
    void handleBasicGroupUpdated(qlonglong groupId, const QVariantMap &groupInformation);
    void handleSuperGroupUpdated(qlonglong groupId, const QVariantMap &groupInformation);
    void handleStickerSets(const QVariantList &stickerSets);
    void handleEmojiSearchCompleted(const QString &queryString, const QVariantList &resultList);
    void handleOpenWithChanged();
    void handleSecretChatReceived(qlonglong secretChatId, const QVariantMap &secretChat);
    void handleSecretChatUpdated(qlonglong secretChatId, const QVariantMap &secretChat);
    void handleStorageOptimizerChanged();
    void handleChatActionUpdated(qlonglong chatId, int topicId, const QVariantMap &senderId, const QString &actionType);
    void handleSpeechRecognitionTrialUpdated(const QVariantMap &trial);
    void handleErrorReceived(int code, const QString &message, const QString &extra);
    void handleMessageInformation(qlonglong chatId, qlonglong messageId, const QVariantMap &receivedInformation);
    void handleMessageIsPinnedUpdated(qlonglong chatId, qlonglong messageId, bool isPinned);
    void handleUserPrivacySettingRules(const QVariantMap &rules);
    void handleUpdatedUserPrivacySettingRules(const QVariantMap &updatedRules);
    void handleSponsoredMessage(qlonglong chatId, const QVariantMap &message);
    void handleNetworkConfigurationChanged(const QNetworkConfiguration &config);
    void handleActiveEmojiReactionsUpdated(const QStringList& emojis);
    void handleGetPageSourceFinished();
    void handleApplicationStateChanged(Qt::ApplicationState state);

private:
    void setOption(const QString &name, const QString &type, const QVariant &value);
    void setInitialParameters();
    void setEncryptionKey();
    void setLogVerbosityLevel();
    QVariantMap &fillTdlibParameters(QVariantMap &parameters);
    const Group *updateGroup(qlonglong groupId, const QVariantMap &groupInfo, QHash<qlonglong,Group*> *groups);
    void sendPreparedFiles(qlonglong chatId, const QVariantList &files, const QString &message, qlonglong replyToMessageId, const QVariantMap &sendOptions);
    void sendPreparedPhoto(qlonglong chatId, const QString &filePath, const QString &message, qlonglong replyToMessageId, const QVariantMap &sendOptions);
    static QVariantMap newInputPhoto(const QString &filePath);
    void sendMediaAlbum(qlonglong chatId, const QVariantList &media, const QString &caption, qlonglong replyToMessageId, const QVariantMap &sendOptions);
    QVariantMap newSendMessageRequest(qlonglong chatId, qlonglong replyToMessageId, const QVariantMap &sendOptions = QVariantMap());
    int openedTopic(qlonglong chatId) const;
    void insertOpenedTopic(QVariantMap &requestObject, qlonglong chatId) const;
    void initializeTDLibReceiver();
    void updateUserInformation(const QString &userId, const QVariantMap &userInformation);

private:
    void *tdLibClient;
    QNetworkAccessManager *manager;
    QNetworkConfigurationManager *networkConfigurationManager;
    AppSettings *appSettings;
    MceInterface *mceInterface;
    TDLibReceiver *tdLibReceiver;
    DBusInterface *dbusInterface;
    QString versionString;
    bool exitAfterClose;
    bool windowClosed;
    TDLibWrapper::AuthorizationState authorizationState;
    QVariantMap authorizationStateData;
    TDLibWrapper::ConnectionState connectionState;
    QVariantMap options;
    QVariantMap userInformation;
    QVariantMap speechRecognitionTrial;
    QMap<UserPrivacySetting, QVariantList> userPrivacySettingRules;
    QVariantMap usersById;
    QVariantMap usersByName;
    QVariantMap chats;
    QMap<qlonglong, QVariantMap> secretChats;
    QVariantMap unreadMessageInformation;
    QVariantMap unreadChatInformation;
    QHash<qlonglong,Group*> basicGroups;
    QHash<qlonglong,Group*> superGroups;
    EmojiSearchWorker emojiSearchWorker;
    QStringList activeEmojiReactions;
    QHash<qlonglong,QVariantList> chatActions; // who is typing, recording... per chat, latest last
    QVariantList chatFolders;
    int mainChatListPosition;
    QVariantMap chatListUnreadCounts;
    QSet<int> loadingChatLists;
    QSet<int> loadedChatLists;

    int versionNumber;
    int lastTranslationRequestId;
    QString activeChatSearchName;
    bool joinChatRequested;
    bool isLoggingOut;

    // The forum topic the user is currently looking at, see setOpenedForumTopic()
    qlonglong openedTopicChatId;
    int openedTopicId;

};

#endif // TDLIBWRAPPER_H
