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
import QtGraphicalEffects 1.0
import Sailfish.Silica 1.0
import Sailfish.Pickers 1.0
import Nemo.Thumbnailer 1.0
import WerkWolf.GTgram 1.0
import "../components"
import "../js/debug.js" as Debug
import "../js/twemoji.js" as Emoji
import "../js/functions.js" as Functions
import "../js/translation.js" as Translation

Page {
    id: chatPage
    allowedOrientations: Orientation.All
    backNavigation: !stickerPickerLoader.active && !gifPickerLoader.active && !emojiPickerLoader.active

    property bool loading: true;
    property bool isInitialized: false;
    // chatModel is shared by every chat page. Until this page has loaded its own chat
    // into it, replies still arriving for the previously open chat (e.g. when jumping
    // via "Next unread chat") must not be taken for ours: they would mark this page
    // as initialized, so chatModel.initialize() was skipped and it stayed loading.
    property bool modelInitialized: false;
    readonly property double myUserId: tdLibWrapper.getUserInformation().id;
    property var chatInformation;
    property var secretChatDetails;
    property alias chatPicture: chatPictureThumbnail.photoData
    property bool isPrivateChat: false;
    property bool isSecretChat: false;
    property bool isSecretChatReady: false;
    property bool isBasicGroup: false;
    property bool isSuperGroup: false;
    property bool isChannel: false;
    property bool isDeletedUser: false;
    property bool containsSponsoredMessages: false;
    property var chatPartnerInformation;
    property var botInformation;
    property var chatGroupInformation;
    property int chatOnlineMemberCount: 0;
    property var emojiProposals;
    property bool iterativeInitialization: false;
    property var messageToShow;
    property string messageIdToShow;
    property string loadedDraftText;
    property string loadedDraftReplyToMessageId: "0";
    property string messageIdToScrollTo;
    // Search in chat: the matching message ids, newest first, and which one is shown
    property var inChatSearchMatches: []
    property int inChatSearchIndex: -1
    property int inChatSearchTotal: 0
    property int inChatSearchRequestId: 0
    property bool inChatSearchLoading: false
    property bool inChatSearchWantsOlder: false
    property string inChatSearchQuery: ""
    // Set by ChatSelectionPage when this page was pushed for the
    // "shareResources" flow (see harbour-gtgram.qml's Sailfish.Share
    // integration) - consumed once on the first PageStatus.Active below.
    property var pendingSharedResources: [];
    // Only set if this page shows a single topic of a group, see ForumTopicsPage
    readonly property int forumTopicId: chatInformation.forum_topic_id || 0
    property var forumTopicInfo: chatInformation.forum_topic_info
    // Topics can follow the notification setting of their group
    property int groupMuteFor: 0
    readonly property bool isMuted: (forumTopicId > 0 && chatInformation.notification_settings.use_default_mute_for
                                     ? groupMuteFor : chatInformation.notification_settings.mute_for) > 0
    readonly property bool canWriteInTopic: {
        if (!forumTopicInfo || !forumTopicInfo.is_closed) {
            return true;
        }
        var status = chatGroupInformation ? chatGroupInformation.status : null;
        return !!forumTopicInfo.is_outgoing || (!!status && (status["@type"] === "chatMemberStatusCreator"
                || (status["@type"] === "chatMemberStatusAdministrator" && !!status.rights && status.rights.can_manage_topics)));
    }
    readonly property bool userIsMember: ((isPrivateChat || isSecretChat) && chatInformation["@type"]) || // should be optimized
                                (isBasicGroup || isSuperGroup) && (
                                    (chatGroupInformation.status["@type"] === "chatMemberStatusMember")
                                    || (chatGroupInformation.status["@type"] === "chatMemberStatusAdministrator")
                                    || (chatGroupInformation.status["@type"] === "chatMemberStatusRestricted" && chatGroupInformation.status.is_member)
                                    || (chatGroupInformation.status["@type"] === "chatMemberStatusCreator" && chatGroupInformation.status.is_member)
                                    )
    property var selectedMessages: []
    // can_be_forwarded/can_be_deleted_* are no longer part of the message itself,
    // so the selection toolbar collects them per selected message, keyed by message id.
    property var selectedMessageProperties: ({})
    readonly property bool isSelecting: selectedMessages.length > 0
    readonly property bool canSendMessages: canWriteInTopic && hasSendPrivilege("can_send_basic_messages")
    property bool doSendBotStartMessage
    property string sendBotStartMessageParameter
    property var availableReactions
    property int scheduledMessagesCount: 0
    // Telegram only offers "send when online" where the other person's last seen is visible
    readonly property bool canSendWhenOnline: {
        var partner = chatPartnerInformation;
        return isPrivateChat && chatInformation.id !== myUserId && !!partner && !!partner.type && !!partner.status
            && partner.type["@type"] === "userTypeRegular"
            && (partner.status["@type"] === "userStatusOnline" || partner.status["@type"] === "userStatusOffline");
    }
    // Everything sent to this chat arrives without a notification sound
    property bool silentByDefault: false
    readonly property bool showScheduledMessagesMenuItem: scheduledMessagesCount > 0
    // With "send by Enter" the send button, and so its long-press, isn't there
    readonly property bool showSendOptionsMenuItems: appSettings.sendByEnter && newMessageColumn.isNeeded
                                                     && newMessageColumn.editMessageId === "0" && newMessageTextField.text.length > 0
    // Reading a whole chat translated is part of Telegram Premium, except in channels that have it turned on for everybody
    readonly property bool canTranslateChat: !isSecretChat && (!!tdLibWrapper.userInformation.is_premium
                                                               || (isChannel && !!chatGroupInformation && !!chatGroupInformation.has_automatic_translation))
    property bool translateChat: false
    property alias messageTranslator: chatMessageTranslator
    signal resetElements()
    signal elementSelected(int elementIndex)
    signal navigatedTo(int targetIndex)

    states: [
        State {
            name: "selectMessages"
            when: isSelecting
            PropertyChanges {
                target: chatNameText
                text: qsTr("Select Messages")
            }
            PropertyChanges {
                target: chatStatusText
                text: qsTr("%Ln messages selected", "number of messages selected", chatPage.selectedMessages.length)
            }
            PropertyChanges {
                target: newMessageTextField
                focus: false
            }
        }

    ]

    function toggleMessageSelection(message) {
        var selectionArray = selectedMessages;
        var foundIndex = -1
        if(selectionArray.length > 0) {
            for(var i = 0; i < selectionArray.length; i += 1) {
                if(selectionArray[i].id === message.id) {
                    foundIndex = i;
                    continue;
                }
            }
        }
        if(foundIndex > -1) {
            selectionArray.splice(foundIndex, 1);
        } else {
            selectionArray.push(message);
            if (!selectedMessageProperties[message.id]) {
                tdLibWrapper.getMessageProperties(Number(chatInformation.id), Number(message.id));
            }
        }
        selectedMessages = selectionArray;
    }

    function updateChatPartnerStatusText() {
        if (chatPage.isSelecting) {
            return
        }
        var statusText = Functions.getChatPartnerStatusText(chatPartnerInformation.status['@type'], chatPartnerInformation.status.was_online);
        if (chatPage.secretChatDetails) {
            var secretChatStatus = Functions.getSecretChatStatus(chatPage.secretChatDetails);
            if (statusText && secretChatStatus) {
                statusText += " - ";
            }
            if (secretChatStatus) {
                statusText += secretChatStatus;
            }
        }
        if (statusText) {
            chatStatusText.text = statusText;
        }
        if (chatPartnerInformation.type['@type'] === "userTypeDeleted") {
            chatNameText.text = qsTr("Deleted User");
            chatPage.isDeletedUser = true;
        }
    }

    function updateGroupStatusText() {
        if (chatPage.isSelecting) {
            return
        }
        if (forumTopicId > 0) {
            chatStatusText.text = Emoji.emojify(Functions.enhanceHtmlEntities(chatInformation.title), chatStatusText.font.pixelSize)
                    + (forumTopicInfo && forumTopicInfo.is_closed ? " - " + qsTr("topic closed") : "");
        } else if (chatOnlineMemberCount > 0) {
            chatStatusText.text = qsTr("%1, %2", "combination of '[x members], [y online]', which are separate translations")
                .arg(qsTr("%1 members", "", chatGroupInformation.member_count)
                    .arg(Functions.getShortenedCount(chatGroupInformation.member_count)))
                .arg(qsTr("%1 online", "", chatOnlineMemberCount)
                    .arg(Functions.getShortenedCount(chatOnlineMemberCount)));
        } else {
            if (isChannel) {
                chatStatusText.text = qsTr("%1 subscribers", "", chatGroupInformation.member_count).arg(Functions.getShortenedCount(chatGroupInformation.member_count));
            } else {
                chatStatusText.text = qsTr("%1 members", "", chatGroupInformation.member_count).arg(Functions.getShortenedCount(chatGroupInformation.member_count));
            }
        }
        joinLeaveChatMenuItem.text = chatPage.userIsMember ? qsTr("Leave Chat") : qsTr("Join Chat");
    }

    function initializePage() {
        Debug.log("[ChatPage] Initializing chat page...");
        tdLibWrapper.setOpenedForumTopic(chatInformation.id, forumTopicId);
        chatView.currentIndex = -1;
        chatView.lastReadSentIndex = -1;
        silentByDefault = tdLibWrapper.isChatSilentByDefault(chatInformation.id);
        var chatType = chatInformation.type['@type'];
        isPrivateChat = chatType === "chatTypePrivate";
        isSecretChat = chatType === "chatTypeSecret";
        isBasicGroup = ( chatType === "chatTypeBasicGroup" );
        isSuperGroup = ( chatType === "chatTypeSupergroup" );
        if (isPrivateChat || isSecretChat) {
            chatPartnerInformation = tdLibWrapper.getUserInformation(chatInformation.type.user_id);
            updateChatPartnerStatusText();
            if (isSecretChat) {
                tdLibWrapper.getSecretChat(chatInformation.type.secret_chat_id);
            }
            if(chatPartnerInformation.type["@type"] === "userTypeBot") {
                tdLibWrapper.getUserFullInfo(chatPartnerInformation.id)
            }
        }
        else if (isBasicGroup) {
            chatGroupInformation = tdLibWrapper.getBasicGroup(chatInformation.type.basic_group_id);
            updateGroupStatusText();
        }
        else if (isSuperGroup) {
            chatGroupInformation = tdLibWrapper.getSuperGroup(chatInformation.type.supergroup_id);
            isChannel = chatGroupInformation.is_channel;
            updateGroupStatusText();
        }
        if (stickerManager.needsReload()) {
            Debug.log("[ChatPage] Recent stickers will be reloaded!");
            tdLibWrapper.getRecentStickers();
            stickerManager.setNeedsReload(false);
        }
        if (forumTopicId > 0) {
            // The chat's pinned message can be one of another topic
            tdLibWrapper.getChatPinnedMessages(chatInformation.id);
        } else {
            tdLibWrapper.getChatPinnedMessage(chatInformation.id);
        }
        tdLibWrapper.toggleChatIsMarkedAsUnread(chatInformation.id, false);
        availableReactions = tdLibWrapper.getChatReactions(chatInformation.id);
        translateChat = appSettings.isChatTranslated(chatInformation.id);
        if (!isSecretChat && canSendMessages) {
            tdLibWrapper.getChatScheduledMessages(chatInformation.id);
        }
    }

    function toggleTranslateChat() {
        translateChat = !translateChat;
        appSettings.setChatTranslated(chatInformation.id, translateChat);
        if (translateChat) {
            appNotification.show(qsTr("Translating messages to %1").arg(Translation.getLanguageName(chatMessageTranslator.targetLanguage)));
        }
    }

    function isEditedMessage(message) {
        // A live location counts as edited with every new position
        return message.edit_date > 0 && !(message.content && message.content['@type'] === "messageLiveLocation");
    }

    function getMessageStatusText(message, listItemIndex, lastReadSentIndex, useElapsed) {
        Debug.log("Last read sent index: " + lastReadSentIndex);
        var messageStatusSuffix = "";
        if(!message) {
            return "";
        }

        if (message['@type'] === "sponsoredMessage") {
            return qsTr("Sponsored Message");
        }

        if (AndroidTheme.active) {
            var messageDate = useElapsed ? AndroidTheme.formatMessageDate(message.date) : Functions.getDateTimeTranslated(message.date);
            if (isEditedMessage(message)) {
                messageDate = qsTr("edited") + " " + messageDate;
            }
            if (chatPage.myUserId !== message.sender_id.user_id) {
                return messageDate;
            }
            return messageDate + "&nbsp;" + AndroidTheme.statusImage(listItemIndex <= lastReadSentIndex ? "✅"
                : !message.sending_state ? "☑️"
                : message.sending_state['@type'] === "messageSendingStatePending" ? "🕙" : "❌", TextSize.tiny);
        }

        if (isEditedMessage(message)) {
            messageStatusSuffix += " - " + qsTr("edited");
        }

        if (chatPage.myUserId === message.sender_id.user_id) {
            messageStatusSuffix += "&nbsp;&nbsp;"
            if (listItemIndex <= lastReadSentIndex) {
                // Read by other party
                messageStatusSuffix += Emoji.emojify("✅", TextSize.tiny);
            } else {
                // Not yet read by other party
                if (message.sending_state) {
                    if (message.sending_state['@type'] === "messageSendingStatePending") {
                        messageStatusSuffix += Emoji.emojify("🕙", TextSize.tiny);
                    } else {
                        // Sending failed...
                        messageStatusSuffix += Emoji.emojify("❌", TextSize.tiny);
                    }
                } else {
                    messageStatusSuffix += Emoji.emojify("☑️", TextSize.tiny);
                }
            }
        }
        return ( useElapsed ? Functions.getDateTimeElapsed(message.date) : Functions.getDateTimeTranslated(message.date) ) + messageStatusSuffix;
    }

    function clearAttachmentPreviewRow() {
        attachmentPreviewRow.isPicture = false;
        attachmentPreviewRow.isVideo = false;
        attachmentPreviewRow.isDocument = false;
        attachmentPreviewRow.isVoiceNote = false;
        attachmentPreviewRow.voiceNoteDurationSeconds = 0;
        attachmentPreviewRow.isLocation = false;
        attachmentPreviewRow.fileProperties = null;
        attachmentPreviewRow.files = [];
        attachmentPreviewRow.locationData = null;
        attachmentPreviewRow.attachmentDescription = "";
        gtgramUtils.stopGeoLocationUpdates();
    }

    function normalizeSharedFilePath(filePath) {
        if (!filePath) {
            return "";
        }
        var normalizedPath = filePath.toString();
        if (normalizedPath.indexOf("file://") === 0) {
            var encodedPath = normalizedPath.substring(7);
            try {
                normalizedPath = decodeURIComponent(encodedPath);
            } catch (error) {
                normalizedPath = encodedPath;
            }
        }
        return normalizedPath;
    }

    function getSharedFileName(filePath) {
        if (!filePath) {
            return "";
        }
        var slashIndex = filePath.lastIndexOf("/");
        if (slashIndex === -1 || slashIndex === (filePath.length - 1)) {
            return filePath;
        }
        return filePath.substring(slashIndex + 1);
    }

    function isSharedPicture(filePath) {
        return /\.(jpg|jpeg|png|gif|webp|bmp|heic|heif)$/i.test(filePath);
    }

    function isSharedVideo(filePath) {
        return /\.(mp4|m4v|mov|mkv|webm|avi|3gp|mpeg|mpg)$/i.test(filePath);
    }

    function getSharedFileType(filePath) {
        return isSharedPicture(filePath) ? "photo" : isSharedVideo(filePath) ? "video" : "document";
    }

    // Pre-fills the attachment preview (the same one the photo/video/document
    // pickers use) rather than sending immediately, so the user can add a
    // caption or back out - matches how attaching a file already works.
    function prepareSharedAttachments(filePaths) {
        var files = [];
        for (var i = 0; i < filePaths.length; i += 1) {
            var normalizedPath = normalizeSharedFilePath(filePaths[i]);
            if (normalizedPath !== "") {
                files.push({ type: getSharedFileType(normalizedPath), filePath: normalizedPath });
            }
        }
        if (files.length === 0) {
            return;
        }
        // The preview shows a thumbnail, so prefer a photo or video for it
        var previewFile = files[0];
        for (var j = 0; j < files.length; j += 1) {
            if (files[j].type !== "document") {
                previewFile = files[j];
                break;
            }
        }
        clearAttachmentPreviewRow();
        attachmentPreviewRow.fileProperties = {
            filePath: previewFile.filePath,
            fileName: getSharedFileName(previewFile.filePath),
            mimeType: "",
            url: "file://" + encodeURI(previewFile.filePath)
        };
        attachmentPreviewRow.files = files;
        attachmentPreviewRow.isPicture = previewFile.type === "photo";
        attachmentPreviewRow.isVideo = previewFile.type === "video";
        attachmentPreviewRow.isDocument = previewFile.type === "document";
    }

    // Shared files are prepared as attachments, shared text is dropped
    // straight into the message field.
    function handleSharedResources(resources) {
        if (!resources || resources.length === 0) {
            return;
        }
        var sharedTextParts = [];
        var sharedFilePaths = [];
        for (var i = 0; i < resources.length; i += 1) {
            var resource = resources[i];
            if (!resource || !resource.type) {
                continue;
            }
            if (resource.type === "text") {
                var textData = resource.data ? resource.data.toString().trim() : "";
                if (textData !== "") {
                    sharedTextParts.push(textData);
                }
            } else if (resource.type === "file" && resource.filePath) {
                sharedFilePaths.push(resource.filePath);
            }
        }
        if (sharedTextParts.length > 0) {
            setMessageText(sharedTextParts.join("\n"), false);
        }
        prepareSharedAttachments(sharedFilePaths);
        controlSendButton();
    }

    function controlSendButton() {
        if (newMessageTextField.text.length !== 0
                || attachmentPreviewRow.isPicture
                || attachmentPreviewRow.isDocument
                || attachmentPreviewRow.isVideo
                || attachmentPreviewRow.isVoiceNote
                || attachmentPreviewRow.isLocation) {
            newMessageSendButton.enabled = true;
        } else {
            newMessageSendButton.enabled = false;
        }
    }

    function sendMessage(sendOptions) {
        var options = sendOptions || ({});
        if (newMessageColumn.editMessageId !== "0") {
            if (newMessageColumn.editMessageIsCaption) {
                tdLibWrapper.editMessageCaption(chatInformation.id, newMessageColumn.editMessageId, newMessageTextField.text,
                                                newMessageColumn.editMessageCaptionAboveMedia);
            } else {
                tdLibWrapper.editMessageText(chatInformation.id, newMessageColumn.editMessageId, newMessageTextField.text);
            }
        } else {
            if (attachmentPreviewRow.visible) {
                if (attachmentPreviewRow.hasSeveralFiles) {
                    tdLibWrapper.sendFiles(chatInformation.id, attachmentPreviewRow.files, newMessageTextField.text, newMessageColumn.replyToMessageId, options);
                } else if (attachmentPreviewRow.isPicture) {
                    tdLibWrapper.sendPhotoMessage(chatInformation.id, attachmentPreviewRow.fileProperties.filePath, newMessageTextField.text, newMessageColumn.replyToMessageId, options);
                } else if (attachmentPreviewRow.isVideo) {
                    tdLibWrapper.sendVideoMessage(chatInformation.id, attachmentPreviewRow.fileProperties.filePath, newMessageTextField.text, newMessageColumn.replyToMessageId, options);
                } else if (attachmentPreviewRow.isDocument) {
                    tdLibWrapper.sendDocumentMessage(chatInformation.id, attachmentPreviewRow.fileProperties.filePath, newMessageTextField.text, newMessageColumn.replyToMessageId, options);
                }
                if (attachmentPreviewRow.isVoiceNote) {
                    tdLibWrapper.sendVoiceNoteMessage(chatInformation.id, gtgramUtils.voiceNotePath(), newMessageTextField.text, newMessageColumn.replyToMessageId, options, attachmentPreviewRow.voiceNoteDurationSeconds);
                }
                if (attachmentPreviewRow.isLocation) {
                    tdLibWrapper.sendLocationMessage(chatInformation.id, attachmentPreviewRow.locationData.latitude, attachmentPreviewRow.locationData.longitude, attachmentPreviewRow.locationData.horizontalAccuracy, newMessageColumn.replyToMessageId, options);
                }
                clearAttachmentPreviewRow();
            } else {
                tdLibWrapper.sendTextMessage(chatInformation.id, newMessageTextField.text, newMessageColumn.replyToMessageId, options);
            }

            if(appSettings.focusTextAreaAfterSend) {
                lostFocusTimer.start();
            }
        }
        controlSendButton();
        newMessageInReplyToRow.inReplyToMessage = null;
        newMessageColumn.editMessageId = "0";
        gtgramUtils.stopGeoLocationUpdates();
        sendOptionsColumn.open = false;
        emojiPickerLoader.active = false;
    }

    // Puts an emoji from the emoji picker at the cursor of the message field
    function insertEmoji(emoji) {
        var text = newMessageTextField.text;
        var position = Math.max(0, Math.min(newMessageTextField.cursorPosition, text.length));
        newMessageTextField.text = text.substring(0, position) + emoji + text.substring(position);
        newMessageTextField.cursorPosition = position + emoji.length;
    }

    function sendMessageWithOptions(sendOptions) {
        sendMessage(sendOptions);
        newMessageTextField.text = "";
        if(!appSettings.focusTextAreaAfterSend) {
            newMessageTextField.focus = false;
        }
    }

    function scheduleMessage() {
        sendOptionsColumn.open = false;
        var dialog = pageStack.push(Qt.resolvedUrl("ScheduleMessageDialog.qml"));
        dialog.accepted.connect(function() {
            var sendDate = dialog.sendTimestamp;
            sendMessageWithOptions({ "sendDate": sendDate });
            appNotification.show(qsTr("Message scheduled for %1").arg(Functions.getScheduledDateText(sendDate)));
            scheduledMessagesCountTimer.restart();
        });
    }

    function sendMessageWhenOnline() {
        sendMessageWithOptions({ "whenOnline": true });
        appNotification.show(qsTr("Message will be sent when %1 is online").arg(Emoji.emojify(Functions.getUserName(chatPartnerInformation), TextSize.small)));
        scheduledMessagesCountTimer.restart();
    }

    function getWordBoundaries(text, cursorPosition) {
        var wordBoundaries = { beginIndex : 0, endIndex : text.length};
        var currentIndex = 0;
        for (currentIndex = (cursorPosition - 1); currentIndex > 0; currentIndex--) {
            if (text.charAt(currentIndex) === ' ') {
                wordBoundaries.beginIndex = currentIndex + 1;
                break;
            }
        }
        for (currentIndex = cursorPosition; currentIndex < text.length; currentIndex++) {
            if (text.charAt(currentIndex) === ' ') {
                wordBoundaries.endIndex = currentIndex;
                break;
            }
        }
        return wordBoundaries;
    }

    function handleMessageTextReplacement(text, cursorPosition) {
        if(!newMessageTextField.focus) {
            return;
        }

        var wordBoundaries = getWordBoundaries(text, cursorPosition);

        var currentWord = text.substring(wordBoundaries.beginIndex, wordBoundaries.endIndex);
        if (currentWord.length > 1 && currentWord.charAt(0) === ':') {
            tdLibWrapper.searchEmoji(currentWord.substring(1));
        } else {
            chatPage.emojiProposals = null;
        }
        if (currentWord.length > 1 && currentWord.charAt(0) === '@') {
            knownUsersRepeater.model = knownUsersProxyModel;
            knownUsersProxyModel.setFilterWildcard("*" + currentWord.substring(1) + "*");
        } else {
            knownUsersRepeater.model = undefined;
        }

    }

    function replaceMessageText(text, cursorPosition, newText) {
        var wordBoundaries = getWordBoundaries(text, cursorPosition);
        var newCompleteText = text.substring(0, wordBoundaries.beginIndex) + newText + " " + text.substring(wordBoundaries.endIndex);
        var newIndex = wordBoundaries.beginIndex + newText.length + 1;
        newMessageTextField.text = newCompleteText;
        newMessageTextField.cursorPosition = newIndex;
        lostFocusTimer.start();
    }

    function setMessageText(text, doSend) {
        if(doSend) {
            tdLibWrapper.sendTextMessage(chatInformation.id, text, "0");
        }
        else {
            newMessageTextField.text = text
            newMessageTextField.cursorPosition = text.length
            lostFocusTimer.start();
        }

    }

    function startForwardingMessages(messages, silently) {
        var ids = Functions.getMessagesArrayIds(messages);
        var neededPermissions = Functions.getMessagesNeededForwardPermissions(messages);
        var chatId = chatInformation.id;
        pageStack.push(Qt.resolvedUrl("../pages/ChatSelectionPage.qml"), {
            myUserId: chatPage.myUserId,
            headerDescription: silently ? qsTr("Forward %Ln messages silently", "dialog header", ids.length)
                                        : qsTr("Forward %Ln messages", "dialog header", ids.length),
            payload: {fromChatId: chatId, messageIds:ids, neededPermissions: neededPermissions, silently: !!silently},
            state: "forwardMessages"
        });
    }

    function forwardMessages(fromChatId, messageIds, silently) {
        forwardMessagesTimer.fromChatId = fromChatId;
        forwardMessagesTimer.messageIds = messageIds;
        forwardMessagesTimer.silently = !!silently;
        forwardMessagesTimer.start();
    }
    function hasSendPrivilege(privilege) {
        var groupStatus = chatGroupInformation ? chatGroupInformation.status : null
        var groupStatusType = groupStatus ? groupStatus["@type"] : null
        return chatPage.isPrivateChat
                    || (groupStatusType === "chatMemberStatusMember" && chatInformation.permissions[privilege])
                    || groupStatusType === "chatMemberStatusAdministrator"
                    || groupStatusType === "chatMemberStatusCreator"
                    || (groupStatusType === "chatMemberStatusRestricted" && groupStatus.permissions[privilege])
                    || (chatPage.isSecretChat && chatPage.isSecretChatReady)
    }
    function canPinMessages() {
        Debug.log("Can we pin messages?");
        if (chatPage.isPrivateChat || chatPage.isSecretChat) {
            Debug.log("Private/Secret Chat: No!");
            return false;
        }
        if (chatPage.chatGroupInformation.status["@type"] === "chatMemberStatusCreator") {
            Debug.log("Creator of this chat: Yes!");
            return true;
        }
        if (chatPage.chatInformation.permissions.can_pin_messages) {
            Debug.log("All people can pin: Yes!");
            return true;
        }
        if (chatPage.chatGroupInformation.status["@type"] === "chatMemberStatusAdministrator") {
            Debug.log("Admin with privileges? ", chatPage.chatGroupInformation.status.can_pin_messages);
            return chatPage.chatGroupInformation.status.can_pin_messages;
        }
        if (chatPage.chatGroupInformation.status["@type"] === "chatMemberStatusRestricted") {
            Debug.log("Restricted, but can pin messages? ", chatPage.chatGroupInformation.status.permissions.can_pin_messages);
            return chatPage.chatGroupInformation.status.permissions.can_pin_messages;
        }
        Debug.log("Something else: No!");
        return false;
    }

    function resetFocus() {
        if (searchInChatField.text === "") {
            chatOverviewItem.visible = true;
        }
        searchInChatField.focus = false;
        chatPage.focus = true;
    }

    function readAllChatMentionsAndReactions() {
        tdLibWrapper.readAllChatMentions(chatInformation.id);
        tdLibWrapper.readAllChatReactions(chatInformation.id);
    }

    function startInChatSearch(query) {
        chatPage.inChatSearchRequestId++;
        chatPage.inChatSearchMatches = [];
        chatPage.inChatSearchIndex = -1;
        chatPage.inChatSearchTotal = 0;
        chatPage.inChatSearchWantsOlder = false;
        chatPage.inChatSearchQuery = query;
        if (query === "") {
            chatPage.inChatSearchLoading = false;
            return;
        }
        chatPage.inChatSearchLoading = true;
        tdLibWrapper.searchChatMessageIds(chatInformation.id, query, chatPage.inChatSearchRequestId, 0);
    }

    function goToInChatSearchMatch(matchIndex) {
        chatPage.inChatSearchIndex = matchIndex;
        showMessage(chatPage.inChatSearchMatches[matchIndex], true);
    }

    // "Previous" is the older match (further up in the chat)
    function goToOlderInChatSearchMatch() {
        if (chatPage.inChatSearchIndex + 1 < chatPage.inChatSearchMatches.length) {
            goToInChatSearchMatch(chatPage.inChatSearchIndex + 1);
        } else if (chatPage.inChatSearchMatches.length < chatPage.inChatSearchTotal && !chatPage.inChatSearchLoading) {
            // Matches come in pages; fetch the next older page and jump once it is here
            chatPage.inChatSearchLoading = true;
            chatPage.inChatSearchWantsOlder = true;
            tdLibWrapper.searchChatMessageIds(chatInformation.id, chatPage.inChatSearchQuery, chatPage.inChatSearchRequestId,
                                              chatPage.inChatSearchMatches[chatPage.inChatSearchMatches.length - 1]);
        }
    }

    function goToNewerInChatSearchMatch() {
        if (chatPage.inChatSearchIndex > 0) {
            goToInChatSearchMatch(chatPage.inChatSearchIndex - 1);
        }
    }

    function showMessage(messageId, initialRun) {
        // Means we tapped a quoted message and had to load it.
        if(initialRun) {
            chatPage.messageIdToScrollTo = messageId
        }
        if (chatPage.messageIdToScrollTo && chatPage.messageIdToScrollTo != "") {
            var index = chatModel.getMessageIndex(chatPage.messageIdToScrollTo);
            if(index !== -1) {
                chatPage.messageIdToScrollTo = "";
                // index is a row in chatModel; album entries other than the first are
                // filtered out of chatProxyModel, so map to the proxy row (falling back
                // to the album's representative entry if this row itself is hidden).
                var proxyIndex = chatProxyModel.mapRowFromSource(index, -1);
                chatView.scrollToIndex(proxyIndex);
                navigatedTo(proxyIndex);
            } else if(initialRun) {
                // we only want to do this once.
                chatModel.triggerLoadHistoryForMessage(chatPage.messageIdToScrollTo)
            }
        }
    }

    function findNextUnreadChat() {
        var chatCount = chatListModel.count;
        var currentChatId = String(chatPage.chatInformation.id);
        var currentIndex = -1;
        var i;
        for (i = 0; i < chatCount; i++) {
            if (String(chatListModel.get(i).chat_id) === currentChatId) {
                currentIndex = i;
                break;
            }
        }
        // Walk the chat list onwards from the current chat and wrap around. This is
        // the full list, not the overview's filtered view, so it also finds unread
        // chats outside the category currently selected there. Archived chats don't
        // count, like in the overview.
        for (i = 1; i <= chatCount; i++) {
            var chat = chatListModel.get((currentIndex + i) % chatCount);
            if (String(chat.chat_id) !== currentChatId && !chat.is_archived
                    && (chat.unread_count > 0 || chat.is_marked_as_unread)) {
                return chat;
            }
        }
        return null;
    }

    function openNextUnreadChat() {
        var nextChat = findNextUnreadChat();
        if (!nextChat) {
            appNotification.show(qsTr("No other chats with unread messages"));
            return;
        }
        // Replace rather than push, so going back still leads to the overview page
        // instead of walking back through every chat visited this way.
        var nextPage = Qt.resolvedUrl("../pages/" + Functions.getChatPage(nextChat.display));
        var nextPageProperties = { "chatInformation": nextChat.display };
        if (forumTopicId > 0) {
            // The list of topics below has to go as well
            pageStack.replaceAbove(Functions.getFirstPage(), nextPage, nextPageProperties);
        } else {
            pageStack.replace(nextPage, nextPageProperties);
        }
    }

    // The chat the "next unread chat" banner at the bottom points to, or null
    // when it should not be shown. Only worked out while the user sits at the
    // end of a fully read chat: scanning the chat list is not cheap.
    property var nextUnreadChatForBanner: null
    // The banner goes away on its own after a few seconds; it is offered again
    // the next time the user scrolls to (or pulls at) the end.
    property bool nextUnreadBannerDismissed: false
    function refreshNextUnreadBanner() {
        var nextChat = null;
        if (chatPage.status === PageStatus.Active && !chatPage.loading && chatView.nearEnd) {
            if (chatInformation.unread_count > 0) {
                chatPage.readUpToEnd();
            } else {
                nextChat = chatPage.findNextUnreadChat();
            }
        }
        if (!nextChat) {
            chatPage.nextUnreadBannerDismissed = false;
        }
        chatPage.nextUnreadChatForBanner = nextChat;
    }

    // Number of messages in the view when newer ones were last requested from here,
    // so that a chat which has no newer ones isn't asked again and again
    property int newerRequestedAtCount: -1
    // The user sits at the end, yet the chat still counts as unread: the last message
    // wasn't reported as read, or newer messages aren't loaded yet. Catch up on both
    // instead of waiting for the user to scroll away and back.
    function readUpToEnd() {
        if (!chatPage.isInitialized || Qt.application.state !== Qt.ApplicationActive) {
            return;
        }
        chatView.handleScrollPositionChanged();
        if (!chatView.inCooldown && chatPage.newerRequestedAtCount !== chatView.count) {
            chatPage.newerRequestedAtCount = chatView.count;
            chatView.inCooldown = true;
            chatModel.triggerLoadMoreFuture();
        }
    }

    onLoadingChanged: nextUnreadRefreshTimer.start()

    Timer {
        // Collects the changes while the view is still moving or being laid out
        id: nextUnreadRefreshTimer
        interval: 200
        onTriggered: chatPage.refreshNextUnreadBanner()
    }

    Timer {
        // Another chat may become unread while this one is open
        interval: 5000
        repeat: true
        running: chatPage.status === PageStatus.Active
        onTriggered: chatPage.refreshNextUnreadBanner()
    }

    MessageTranslator {
        id: chatMessageTranslator
        chatId: chatPage.chatInformation.id
        enabled: !chatPage.isSecretChat
        translateAll: chatPage.canTranslateChat && chatPage.translateChat
        targetLanguage: Translation.getTargetLanguage(appSettings.translationLanguage, Qt.locale().name)
    }

    Timer {
        id: scheduledMessagesCountTimer
        // Telegram only reports the first scheduled message of a chat by itself, so recount
        // shortly after scheduling another one
        interval: 1500
        onTriggered: tdLibWrapper.getChatScheduledMessages(chatInformation.id)
    }

    Timer {
        id: forwardMessagesTimer
        interval: 200

        property string fromChatId
        property var messageIds
        property bool silently
        onTriggered: {
            if(chatPage.loading) {
                forwardMessagesTimer.start()
            } else {
                var forwardedToSecretChat = chatInformation.type["@type"] === "chatTypeSecret";
                tdLibWrapper.forwardMessages(chatInformation.id, fromChatId, messageIds, forwardedToSecretChat, false, silently, chatPage.forumTopicId);
            }
        }
    }

    Timer {
        id: searchInChatTimer
        interval: 300
        running: false
        repeat: false
        onTriggered: {
            Debug.log("Searching for '" + searchInChatField.text + "'");
            startInChatSearch(searchInChatField.text);
        }
    }

    ChatActivity {
        id: chatActivity
        chatId: chatInformation.id
        forumTopicId: chatPage.forumTopicId
        showSender: !chatPage.isPrivateChat && !chatPage.isSecretChat
        pixelSize: chatPage.isPortrait ? TextSize.extraSmall : TextSize.tiny
    }

    TypingNotifier {
        chatId: chatInformation.id
        textField: newMessageTextField
        active: chatPage.status === PageStatus.Active && Qt.application.state === Qt.ApplicationActive
                && chatPage.canSendMessages && !chatPage.isChannel && !chatPage.isDeletedUser
                && newMessageColumn.editMessageId === "0" && !inlineQuery.userNameIsValid
    }

    Component.onCompleted: {
        initializePage();
    }

    Component.onDestruction: {
        // Leave an unchanged draft alone, it may contain things that we can't show (e.g. a voice note)
        if (chatPage.canSendMessages && !chatPage.isDeletedUser && newMessageColumn.editMessageId === "0" &&
                (newMessageTextField.text !== chatPage.loadedDraftText || newMessageColumn.replyToMessageId !== chatPage.loadedDraftReplyToMessageId)) {
            tdLibWrapper.setChatDraftMessage(chatInformation.id, forumTopicId, newMessageColumn.replyToMessageId, newMessageTextField.text);
        }
        gtgramUtils.stopGeoLocationUpdates();
        tdLibWrapper.unsetOpenedForumTopic(chatInformation.id, forumTopicId);
        tdLibWrapper.closeChat(chatInformation.id);
    }

    onStatusChanged: {
        switch(status) {
        case PageStatus.Activating:
            tdLibWrapper.setOpenedForumTopic(chatInformation.id, forumTopicId);
            tdLibWrapper.openChat(chatInformation.id);
            if(!chatPage.isInitialized) {
                var draftMessage = chatInformation.draft_message;
                // TDLib renamed "input_message_text" to "content"
                var draftContent = draftMessage ? (draftMessage.content || draftMessage.input_message_text) : null;
                if(draftContent && draftContent.text) {
                    chatPage.loadedDraftText = draftContent.text.text;
                    newMessageTextField.text = draftContent.text.text;
                    var draftReplyToMessageId = draftMessage.reply_to_message_id || (draftMessage.reply_to ? draftMessage.reply_to.message_id : 0);
                    if(draftReplyToMessageId) {
                        chatPage.loadedDraftReplyToMessageId = draftReplyToMessageId.toString();
                        tdLibWrapper.getMessage(chatInformation.id, draftReplyToMessageId);
                    }
                }
            }
            break;
        case PageStatus.Deactivating:
            messageOptionsDrawer.open = false
            break;
        case PageStatus.Active:
            if (!chatPage.isInitialized) {
                chatModel.initialize(chatInformation);
                chatPage.modelInitialized = true;

                pageStack.pushAttached(Qt.resolvedUrl("ChatInformationPage.qml"), { "chatInformation" : forumTopicId > 0 ? tdLibWrapper.getChat(chatInformation.id) : chatInformation, "privateChatUserInformation": chatPartnerInformation, "groupInformation": chatGroupInformation, "chatOnlineMemberCount": chatOnlineMemberCount});

                if(doSendBotStartMessage) {
                    tdLibWrapper.sendBotStartMessage(chatInformation.id, chatInformation.id, sendBotStartMessageParameter, "")
                }

                if (chatPage.pendingSharedResources && chatPage.pendingSharedResources.length > 0) {
                    chatPage.handleSharedResources(chatPage.pendingSharedResources);
                    chatPage.pendingSharedResources = [];
                }
            }
            break;
        case PageStatus.Inactive:
            if (pageStack.depth === 1) {
                // Only clear chat model if navigated back to overview page. In other cases we keep the information...
                chatModel.clear();
            } else {
                resetElements();
            }

            break;
        }
    }

    Connections {
        target: tdLibWrapper
        onScheduledMessagesReceived: {
            if (String(chatId) === String(chatPage.chatInformation.id)) {
                chatPage.scheduledMessagesCount = messages.length;
            }
        }
        onChatSearchResultsReceived: {
            if (String(chatId) !== String(chatPage.chatInformation.id) || requestId !== chatPage.inChatSearchRequestId) {
                // An answer for an older query, or another chat
                return;
            }
            chatPage.inChatSearchLoading = false;
            var wantsOlder = chatPage.inChatSearchWantsOlder;
            chatPage.inChatSearchWantsOlder = false;
            var newMatches = [];
            for (var i = 0; i < messageIds.length; i++) {
                if (chatPage.inChatSearchMatches.indexOf(messageIds[i]) === -1) {
                    newMatches.push(messageIds[i]);
                }
            }
            chatPage.inChatSearchMatches = chatPage.inChatSearchMatches.concat(newMatches);
            // TDLib's total can be an estimate: stop asking for more once a page comes back empty
            chatPage.inChatSearchTotal = newMatches.length === 0 ? chatPage.inChatSearchMatches.length
                                                                 : Math.max(totalCount, chatPage.inChatSearchMatches.length);
            if (chatPage.inChatSearchIndex === -1 && chatPage.inChatSearchMatches.length > 0) {
                goToInChatSearchMatch(0);
            } else if (wantsOlder && newMatches.length > 0) {
                goToInChatSearchMatch(chatPage.inChatSearchIndex + 1);
            }
        }
        onPinnedMessagesReceived: {
            if (String(chatId) === String(chatPage.chatInformation.id)) {
                Debug.log("[ChatPage] Received", messages.length, "pinned message(s)");
                pinnedMessageItem.pinnedMessagesList = messages;
                if (chatPage.forumTopicId > 0) {
                    pinnedMessageItem.pinnedMessage = messages.length > 0 ? messages[0] : undefined;
                }
            }
        }
        onChatSilentByDefaultUpdated: {
            if (String(chatId) === String(chatPage.chatInformation.id)) {
                chatPage.silentByDefault = silent;
            }
        }
        onChatHasScheduledMessagesUpdated: {
            if (chatId === String(chatPage.chatInformation.id) && !chatPage.isSecretChat && chatPage.canSendMessages) {
                tdLibWrapper.getChatScheduledMessages(chatPage.chatInformation.id);
            }
        }
        onMessagePropertiesReceived: {
            if (String(chatId) !== String(chatPage.chatInformation.id)) {
                return;
            }
            var knownProperties = {};
            for (var knownId in chatPage.selectedMessageProperties) {
                knownProperties[knownId] = chatPage.selectedMessageProperties[knownId];
            }
            knownProperties[messageId] = messageProperties;
            chatPage.selectedMessageProperties = knownProperties;
        }
        onUserUpdated: {
            if ((isPrivateChat || isSecretChat) && chatPartnerInformation.id.toString() === userId ) {
                chatPartnerInformation = userInformation;
                updateChatPartnerStatusText();
            }
        }
        onBasicGroupUpdated: {
            if (isBasicGroup && chatGroupInformation.id.toString() === groupId ) {
                chatGroupInformation = groupInformation;
                updateGroupStatusText();
            }
        }
        onSuperGroupUpdated: {
            if (isSuperGroup && chatGroupInformation.id.toString() === groupId ) {
                chatGroupInformation = groupInformation;
                updateGroupStatusText();
            }
        }
        onChatOnlineMemberCountUpdated: {
            Debug.log(isSuperGroup, "/", isBasicGroup, "/", chatInformation.id.toString(), "/", chatId);
            if ((isSuperGroup || isBasicGroup) && chatInformation.id.toString() === chatId) {
                chatOnlineMemberCount = onlineMemberCount;
                updateGroupStatusText();
            }
        }
        onFileUpdated: {
            uploadStatusRow.visible = fileInformation.remote.is_uploading_active;
            if (uploadStatusRow.visible) {
                uploadingProgressBar.maximumValue = fileInformation.size;
                uploadingProgressBar.value = fileInformation.remote.uploaded_size;
            }
        }
        onEmojiSearchSuccessful: {
            chatPage.emojiProposals = result;
        }
        onErrorReceived: {
            Functions.handleErrorMessage(code, message);
        }
        onReceivedMessage: {
            if (message.is_pinned && chatPage.forumTopicId === 0) {
                Debug.log("[ChatPage] Received pinned message");
                pinnedMessageItem.pinnedMessage = message;
            }
            if (!newMessageInReplyToRow.inReplyToMessage && chatPage.loadedDraftReplyToMessageId === String(messageId)) {
                newMessageInReplyToRow.inReplyToMessage = message;
            }
            Debug.log("Received message ID: " + messageId + ", message ID to show: " + chatPage.messageIdToShow)
            if (chatPage.messageIdToShow && chatPage.messageIdToShow === String(messageId)) {
                messageOverlayLoader.overlayMessage = message;
                messageOverlayLoader.active = true;
            }
        }
        onSecretChatReceived: {
            if (secretChatId === chatInformation.type.secret_chat_id) {
                Debug.log("[ChatPage] Received detailed information about this secret chat");
                chatPage.secretChatDetails = secretChat;
                updateChatPartnerStatusText();
                chatPage.isSecretChatReady = chatPage.secretChatDetails.state["@type"] === "secretChatStateReady";
            }
        }
        onSecretChatUpdated: {
            if (secretChatId.toString() === chatInformation.type.secret_chat_id.toString()) {
                Debug.log("[ChatPage] Detailed information about this secret chat was updated");
                chatPage.secretChatDetails = secretChat;
                updateChatPartnerStatusText();
                chatPage.isSecretChatReady = chatPage.secretChatDetails.state["@type"] === "secretChatStateReady";
            }
        }
        onCallbackQueryAnswer: {
            if(text.length > 0) { // ignore bool "alert", just show as notification:
                appNotification.show(Emoji.emojify(text, TextSize.small));
            }
            if(url.length > 0) {
                Functions.handleLink(url);
            }
        }
        onUserFullInfoReceived: {
            if ((isPrivateChat || isSecretChat) && userFullInfo["@extra"] === chatPartnerInformation.id.toString()) {
                chatPage.botInformation = userFullInfo;
            }
        }
        onUserFullInfoUpdated: {
            if ((isPrivateChat || isSecretChat) && userId === chatPartnerInformation.id) {
                chatPage.botInformation = userFullInfo;
            }
        }
        onSponsoredMessageReceived: {
            chatPage.containsSponsoredMessages = true;
        }
        onReactionsUpdated: {
            availableReactions = tdLibWrapper.getChatReactions(chatInformation.id);
        }
        onChatUnreadReactionCountUpdated: {
            if (chatId.toString() === chatInformation.id.toString() && unreadReactionCount > 0
                    && chatPage.isInitialized && chatPage.status === PageStatus.Active) {
                Debug.log("[ChatPage] Reactions received while the chat is open, reading them...");
                tdLibWrapper.readAllChatReactions(chatInformation.id);
            }
        }
    }

    Connections {
        target: chatModel
        onMessagesReceived: {
            if (!chatPage.modelInitialized) {
                return;
            }
            var proxyIndex = chatProxyModel.mapRowFromSource(modelIndex, -1);
            Debug.log("[ChatPage] Messages received, view has ", chatView.count, " messages, last known message index ", proxyIndex, "("+modelIndex+"), own messages were read before index ", lastReadSentIndex);
            if (totalCount === 0) {
                if (chatPage.iterativeInitialization) {
                    chatPage.iterativeInitialization = false;
                    Debug.log("[ChatPage] actually, skipping that: No Messages in Chat.");
                    chatView.positionViewAtEnd();
                    chatPage.loading = false;
                    return;
                } else {
                    chatPage.iterativeInitialization = true;
                }
            }

            chatView.lastReadSentIndex = lastReadSentIndex;
            chatView.scrollToIndex(proxyIndex);
            chatPage.loading = false;
            if (proxyIndex >= (chatView.count - 10)) {
                chatView.inCooldown = true;
                chatModel.triggerLoadMoreFuture();
            }

            if (chatView.height > chatView.contentHeight) {
                Debug.log("[ChatPage] Chat content quite small...");
                viewMessageTimer.queueViewMessage(chatView.count - 1);
            }

            chatViewCooldownTimer.restart();
            chatViewStartupReadTimer.restart();

            /*
            // Double-tap for reactions is currently disabled, let's see if we'll ever need it again
            var remainingDoubleTapHints = appSettings.remainingDoubleTapHints;
            Debug.log("Remaining double tap hints: " + remainingDoubleTapHints);
            if (remainingDoubleTapHints > 0) {
                doubleTapHintTimer.start();
                tapHint.visible = true;
                tapHintLabel.visible = true;
                appSettings.remainingDoubleTapHints = remainingDoubleTapHints - 1;
            }
             */

        }
        onNewMessageReceived: {
            if (( chatView.manuallyScrolledToBottom && Qt.application.state === Qt.ApplicationActive ) || message.sender_id.user_id === chatPage.myUserId) {
                Debug.log("[ChatPage] Own message received or was scrolled to bottom, scrolling down to see it...");
                chatView.scrollToIndex(chatView.count - 1);
                viewMessageTimer.queueViewMessage(chatView.count - 1);
            }
        }
        onUnreadCountUpdated: {
            Debug.log("[ChatPage] Unread count updated, new count: ", unreadCount);
            chatInformation.unread_count = unreadCount;
            chatUnreadMessagesItem.visible = ( !chatPage.loading && unreadCount > 0 && chatOverviewItem.visible );
            chatUnreadMessagesCount.text = Functions.formatUnreadCount(unreadCount)
            chatPage.newerRequestedAtCount = -1;
            if (unreadCount === 0) {
                chatPage.refreshNextUnreadBanner();
                // Mentions and reactions are only read once the chat has no unread messages left.
                // While we were viewing the messages, the unread count was still greater than zero,
                // so the attempts above were skipped - now is the time to catch up on them.
                readAllChatMentionsAndReactions();
            } else {
                nextUnreadRefreshTimer.start();
            }
        }
        onLastReadSentMessageUpdated: {
            Debug.log("[ChatPage] Updating last read sent index, new index: ", lastReadSentIndex);
            chatView.lastReadSentIndex = lastReadSentIndex;
        }
        onMessagesIncrementalUpdate: {
            if (!chatPage.modelInitialized) {
                return;
            }
            var proxyIndex = chatProxyModel.mapRowFromSource(modelIndex, -1);
            Debug.log("Incremental update received. View now has ", chatView.count, " messages, view is on index ", proxyIndex, "("+modelIndex+"), own messages were read before index ", lastReadSentIndex);
            chatView.lastReadSentIndex = lastReadSentIndex;
            if (!chatPage.isInitialized) {
                if (proxyIndex > -1) {
                    chatView.scrollToIndex(proxyIndex);
                }
            }
            if (chatView.height > chatView.contentHeight) {
                Debug.log("[ChatPage] Chat content quite small...");
                viewMessageTimer.queueViewMessage(chatView.count - 1);
            } else if (chatPage.messageIdToScrollTo && chatPage.messageIdToScrollTo != "") {
                showMessage(chatPage.messageIdToScrollTo, false)
            }
            chatViewCooldownTimer.restart();
            chatViewStartupReadTimer.restart();
        }
        onNotificationSettingsUpdated: {
            chatInformation = chatModel.getChatInformation();
        }
        onForumTopicInfoChanged: {
            chatPage.forumTopicInfo = topicInfo;
            updateGroupStatusText();
        }
        onPinnedMessageChanged: {
            chatInformation = chatModel.getChatInformation();
            if (chatInformation.pinned_message_id.toString() !== "0") {
                Debug.log("[ChatPage] Loading pinned message ", chatInformation.pinned_message_id);
                tdLibWrapper.getMessage(chatInformation.id, chatInformation.pinned_message_id);
                tdLibWrapper.getChatPinnedMessages(chatInformation.id);
            } else {
                pinnedMessageItem.pinnedMessage = undefined;
                pinnedMessageItem.pinnedMessagesList = [];
            }
        }
    }

    Connections {
        target: chatListModel
        onChatJoined: {
            appNotification.show(qsTr("You joined the chat %1").arg(chatTitle));
        }
    }

    Timer {
        id: lostFocusTimer
        interval: 200
        running: false
        repeat: false
        onTriggered: {
            newMessageTextField.forceActiveFocus();
        }
    }

    Timer {
        id: textReplacementTimer
        interval: 600
        running: false
        repeat: false
        onTriggered: {
            handleMessageTextReplacement(newMessageTextField.text, newMessageTextField.cursorPosition);
        }
    }

    Timer {
        id: chatContactTimeUpdater
        interval: 60000
        running: isPrivateChat || isSecretChat
        repeat: true
        onTriggered: {
            updateChatPartnerStatusText();
        }
    }
    Timer {
        id: viewMessageTimer
        interval: appSettings.delayMessageRead ? 1000 : 0
        property int lastQueuedIndex: -1
        function queueViewMessage(index) {
            if (index > lastQueuedIndex) {
                lastQueuedIndex = index;
                start();
            }
        }

        onTriggered: {
            Debug.log("scroll position changed, message index: ", lastQueuedIndex);
            Debug.log("unread count: ", chatInformation.unread_count);
            var modelIndex = chatProxyModel.mapRowToSource(lastQueuedIndex);
            // Always start over: an index left behind here would block all later requests
            // for the same or an earlier message, and the chat would stay unread
            lastQueuedIndex = -1;
            var messageToRead = chatModel.getMessage(modelIndex);
            while (messageToRead['@type'] === "sponsoredMessage") {
                Debug.log("sponsored message to read: ", messageToRead.id);
                tdLibWrapper.viewMessage(chatInformation.id, messageToRead.message_id, false);
                // The chat's own last message is the one before
                modelIndex--;
                messageToRead = chatModel.getMessage(modelIndex);
            }
            if (chatInformation.unread_count > 0 && messageToRead.id) {
                Debug.log("message to read: ", messageToRead.id);
                var messageId = messageToRead.id;
                if (messageToRead.media_album_id !== '0') {
                    var albumIds = chatModel.getMessageIdsForAlbum(messageToRead.media_album_id);
                    if (albumIds.length > 0) {
                        messageId = albumIds[albumIds.length - 1];
                        Debug.log("message to read last album message id: ", messageId);
                    }
                }
                tdLibWrapper.viewMessage(chatInformation.id, messageId, false);
            }
            if (chatInformation.unread_count === 0) {
                readAllChatMentionsAndReactions();
            }
        }
    }

    StateGroup {
        states: State {
            when: AndroidTheme.active
            PropertyChanges {
                target: searchInChatField
                color: AndroidTheme.headerInk
                placeholderColor: AndroidTheme.headerInkDimmed
            }
        }
    }

    IrisBackground {}
    AndroidBackground {
        wallpaper: true
    }

    // The Android look has a back button
    showNavigationIndicator: !AndroidTheme.active

    Drawer {
        id: messageOptionsDrawer

        property var myMessage: ({})
        property var userInformation: ({})
        property var messageProperties: ({})
        property var additionalItemsModel: 0
        property var sourceItem
        property bool showCopyMessageToClipboardMenuItem
        property bool showTranslateMessageMenuItem
        property bool showForwardMessageMenuItem
        property bool showForwardMessageSilentlyMenuItem
        property bool showDeleteMessageMenuItem

        property list<NamedAction> messageOptionsModel: [
            NamedAction {
                visible: messageOptionsDrawer.showCopyMessageToClipboardMenuItem
                name: qsTr("Copy")
                action: function () {
                    if(messageOptionsDrawer.sourceItem) {
                        messageOptionsDrawer.sourceItem.copyMessageToClipboard()
                    }
                }
            },
            NamedAction {
                visible: messageOptionsDrawer.showTranslateMessageMenuItem
                name: messageOptionsDrawer.sourceItem ? messageOptionsDrawer.sourceItem.translateActionText : ""
                action: function () {
                    if(messageOptionsDrawer.sourceItem) {
                        messageOptionsDrawer.sourceItem.toggleTranslation()
                    }
                }
            },
            NamedAction {
                visible: messageOptionsDrawer.showForwardMessageMenuItem && messageOptionsDrawer.messageProperties.can_be_forwarded !== false
                name: qsTr("Forward Message")
                action: function () {
                    startForwardingMessages([messageOptionsDrawer.myMessage])
                }
            },
            NamedAction {
                visible: messageOptionsDrawer.showForwardMessageSilentlyMenuItem && messageOptionsDrawer.messageProperties.can_be_forwarded !== false
                name: qsTr("Forward Silently")
                action: function () {
                    startForwardingMessages([messageOptionsDrawer.myMessage], true)
                }
            },
            NamedAction {
                visible: !!canPinMessages()
                name: messageOptionsDrawer.myMessage.is_pinned ? qsTr("Unpin Message") : qsTr("Pin Message")
                action: function () {
                    if (messageOptionsDrawer.myMessage.is_pinned) {
                        Remorse.popupAction(page, qsTr("Message unpinned"), function() { tdLibWrapper.unpinMessage(chatPage.chatInformation.id, messageOptionsDrawer.myMessage.id);
                                                                                         pinnedMessageItem.requestCloseMessage(); } );
                    } else {
                        tdLibWrapper.pinMessage(chatPage.chatInformation.id, messageOptionsDrawer.myMessage.id);
                    }
                }
            },
            NamedAction {
                visible: messageOptionsDrawer.showDeleteMessageMenuItem
                name: qsTr("Delete Message")
                action: function () {
                    if(messageOptionsDrawer.sourceItem) {
                        messageOptionsDrawer.sourceItem.deleteMessage()
                    }
                }
            }
        ]

        onOpenChanged: {
            if (open) {
                var jointModel = [];
                for (var j = 0; j < additionalItemsModel.length; j++) {
                    jointModel.push(additionalItemsModel[j]);
                }
                for (var i = 0; i < messageOptionsModel.length; i++) {
                    var item = messageOptionsModel[i]
                    if (item.visible) jointModel.push(item)
                }
                drawerListView.model = jointModel;
                focus = true // Take the focus away from the text field
            }
        }

        anchors.fill: parent
        dock: chatPage.isPortrait ? Dock.Bottom : Dock.Right
        backgroundSize: chatPage.isPortrait ? height / 3 : width / 2

        background: SilicaListView {
            id: drawerListView

            anchors.fill: parent
            clip: true

            VerticalScrollDecorator {}

            header: Row {
                id: drawerHeaderRow
                width: parent.width - ( 2 * Theme.horizontalPageMargin)
                height: messageOptionsLabel.height + Theme.paddingLarge + ( chatPage.isPortrait ? ( 2 * Theme.paddingSmall ) : 0 )
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: Theme.paddingMedium
                Label {
                    id: messageOptionsLabel
                    text: qsTr("Additional Options")
                    color: Theme.highlightColor
                    font.pixelSize: TextSize.large
                    width: parent.width - closeMessageOptionsButton.width - Theme.paddingMedium
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: Text.AlignRight

                }
                IconButton {
                    id: closeMessageOptionsButton
                    icon.source: "image://theme/icon-m-clear"
                    anchors.verticalCenter: parent.verticalCenter
                    onClicked: {
                        messageOptionsDrawer.open = false
                    }
                }
            }

            delegate: ListItem {
                Label {
                    font.pixelSize: TextSize.medium
                    width: parent.width - ( 2 * Theme.horizontalPageMargin )
                    text: modelData.name
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.horizontalCenter: parent.horizontalCenter
                    horizontalAlignment: Text.AlignHCenter
                }
                onClicked: {
                    modelData.action();
                    messageOptionsDrawer.open = false
                }
                hidden: !modelData.visible
            }
        }

        SilicaFlickable {
            id: chatContainer

            onContentYChanged: {
                // For some strange reason contentY sometimes is > 0 which doesn't make sense without a PushUpMenu (?)
                // That leads to the problem that the whole flickable is moved slightly (or sometimes considerably) up
                // which creates UX issues... As a workaround we are setting it to 0 in such cases.
                // Better solutions are highly appreciated, contributions always welcome! ;)
                if (contentY > 0) {
                    contentY = 0;
                }
            }

            anchors.fill: parent
            contentHeight: height
            contentWidth: width

            PullDownMenu {
                visible: (chatInformation.id !== chatPage.myUserId || chatPage.showScheduledMessagesMenuItem || chatPage.showSendOptionsMenuItems) && !stickerPickerLoader.active && !gifPickerLoader.active && !emojiPickerLoader.active && !voiceNoteOverlayLoader.active && !messageOverlayLoader.active && !stickerSetOverlayLoader.active

                MenuItem {
                    id: deleteChatMenuItem
                    visible: chatPage.isPrivateChat && appSettings.showDeleteChat && chatInformation.id !== chatPage.myUserId
                    onClicked: {
                        var privateChatId = chatInformation.id;
                        var confirmationDialog = pageStack.push(deleteChatConfirmationDialog);
                        confirmationDialog.accepted.connect(function() {
                            Remorse.popupAction(chatPage, qsTr("Deleting chat"), function() {
                                tdLibWrapper.deleteChat(privateChatId);
                                pageStack.pop(pageStack.find( function(page){ return(page._depth === 0)} ));
                            }, 10000);
                        });
                    }
                    text: qsTr("Delete Chat")
                }

                MenuItem {
                    id: closeSecretChatMenuItem
                    visible: chatPage.isSecretChat && chatPage.secretChatDetails.state["@type"] !== "secretChatStateClosed"
                    onClicked: {
                        var secretChatId = chatPage.secretChatDetails.id;
                        Remorse.popupAction(chatPage, qsTr("Closing chat"), function() { tdLibWrapper.closeSecretChat(secretChatId) });
                    }
                    text: qsTr("Close Chat")
                }

                MenuItem {
                    id: joinLeaveChatMenuItem
                    visible: (chatPage.isSuperGroup || chatPage.isBasicGroup) && chatGroupInformation && chatGroupInformation.status["@type"] !== "chatMemberStatusBanned"
                    onClicked: {
                        if (chatPage.userIsMember) {
                            var chatId = chatInformation.id;
                            Remorse.popupAction(chatPage, qsTr("Leaving chat"), function() {
                                tdLibWrapper.leaveChat(chatId);
                                // this does not care about the response (ideally type "ok" without further reference) for now
                                pageStack.pop(pageStack.find( function(page){ return(page._depth === 0)} ));
                            });
                        } else {
                            tdLibWrapper.joinChat(chatInformation.id);
                        }
                    }
                    text: chatPage.userIsMember ? qsTr("Leave Chat") : qsTr("Join Chat")
                }

                MenuItem {
                    id: muteChatMenuItem
                    visible: chatPage.userIsMember && chatInformation.id !== chatPage.myUserId
                    onClicked: {
                        var newNotificationSettings = chatInformation.notification_settings;
                        newNotificationSettings.mute_for = chatPage.isMuted ? 0 : 6666666;
                        newNotificationSettings.use_default_mute_for = false;
                        if (chatPage.forumTopicId > 0) {
                            tdLibWrapper.setForumTopicNotificationSettings(chatInformation.id, chatPage.forumTopicId, newNotificationSettings);
                        } else {
                            tdLibWrapper.setChatNotificationSettings(chatInformation.id, newNotificationSettings);
                        }
                    }
                    text: chatPage.forumTopicId > 0 ? (chatPage.isMuted ? qsTr("Unmute Topic") : qsTr("Mute Topic"))
                                                    : (chatPage.isMuted ? qsTr("Unmute Chat") : qsTr("Mute Chat"))
                }

                MenuItem {
                    visible: chatPage.forumTopicId === 0 && !!chatPage.chatGroupInformation && !!chatPage.chatGroupInformation.is_forum
                    text: qsTr("Show topics")
                    onClicked: pageStack.replace(Qt.resolvedUrl("ForumTopicsPage.qml"), { "chatInformation": tdLibWrapper.getChat(chatInformation.id) })
                }

                MenuItem {
                    visible: chatPage.canSendMessages && !chatPage.isDeletedUser && chatInformation.id !== chatPage.myUserId
                    onClicked: tdLibWrapper.setChatSilentByDefault(chatInformation.id, !chatPage.silentByDefault)
                    text: chatPage.silentByDefault ? qsTr("Send with sound") : qsTr("Always send silently")
                }

                MenuItem {
                    visible: chatPage.canTranslateChat && chatInformation.id !== chatPage.myUserId
                    onClicked: chatPage.toggleTranslateChat()
                    text: chatPage.translateChat ? qsTr("Stop translating chat") : qsTr("Translate chat")
                }

                MenuItem {
                    id: searchInChatMenuItem
                    visible: !chatPage.isSecretChat && chatOverviewItem.visible && chatInformation.id !== chatPage.myUserId
                    onClicked: {
                        // This automatically shows the search field as well
                        chatOverviewItem.visible = false;
                        searchInChatField.focus = true;
                    }
                    text: qsTr("Search in Chat")
                }

                MenuItem {
                    visible: chatPage.showScheduledMessagesMenuItem
                    text: qsTr("Scheduled messages (%1)").arg(chatPage.scheduledMessagesCount)
                    onClicked: pageStack.push(Qt.resolvedUrl("ScheduledMessagesPage.qml"), { chatInformation: chatPage.chatInformation })
                }

                MenuItem {
                    visible: chatPage.showSendOptionsMenuItems && chatPage.canSendWhenOnline
                    text: qsTr("Send when online")
                    onClicked: chatPage.sendMessageWhenOnline()
                }

                MenuItem {
                    visible: chatPage.showSendOptionsMenuItems && !chatPage.isSecretChat
                    text: qsTr("Schedule message...")
                    onClicked: chatPage.scheduleMessage()
                }

                MenuItem {
                    visible: chatPage.showSendOptionsMenuItems && !chatPage.silentByDefault
                    text: qsTr("Send silently")
                    onClicked: chatPage.sendMessageWithOptions({ "silent": true })
                }

                MenuItem {
                    // Also in the push-up menu at the end of the messages, but that one only
                    // appears once the list has settled at its very end
                    text: qsTr("Next unread chat")
                    onClicked: chatPage.openNextUnreadChat()
                }
            }

            Rectangle {
                // Title bar of the Android look
                width: parent.width
                height: headerRow.height
                visible: AndroidTheme.active
                color: AndroidTheme.header
            }

            Rectangle {
                // Input bar of the Android look
                y: newMessageColumn.y
                width: parent.width
                height: parent.height - y
                visible: AndroidTheme.active && newMessageColumn.visible
                color: AndroidTheme.surface
            }

            BackgroundItem {
                id: headerMouseArea
                height: headerRow.height
                width: parent.width
                onClicked: {
                    if (chatPage.isSelecting) {
                        chatPage.selectedMessages = [];
                    } else {
                        pageStack.navigateForward();
                    }
                }
            }

            Column {
                id: chatColumn
                width: parent.width
                height: parent.height

                Row {
                    id: headerRow
                    width: parent.width - (AndroidTheme.active ? 2 * Theme.paddingMedium : 3 * Theme.horizontalPageMargin)
                    height: chatOverviewItem.height +
                            ( chatPage.isPortrait ?
                                 ( Theme.paddingMedium + (!Screen.hasCutouts ? Theme.paddingMedium : Screen.topCutout.height) )
                               : Theme.paddingSmall * 2
                             )
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: Theme.paddingMedium
                    readonly property real androidBackWidth: AndroidTheme.active ? androidBackButton.width + spacing : 0

                    IconButton {
                        id: androidBackButton
                        visible: AndroidTheme.active
                        width: Theme.itemSizeExtraSmall
                        height: chatOverviewItem.height
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: chatPage.isPortrait ? Theme.paddingMedium : Theme.paddingSmall
                        icon.source: "image://theme/icon-m-back?" + AndroidTheme.headerInk
                        onClicked: pageStack.pop()
                    }

                    Item {
                        width: chatOverviewItem.height
                        height: chatOverviewItem.height
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: chatPage.isPortrait ? Theme.paddingMedium : Theme.paddingSmall

                        ProfileThumbnail {
                            id: chatPictureThumbnail
                            replacementStringHint: chatNameText.text
                            width: parent.height
                            height: parent.height

                            // Setting it directly may cause an stale state for the thumbnail in case the chat page
                            // was previously loaded with a picture and now it doesn't have one. Instead setting it
                            // when the ChatModel indicates a change. This also avoids flickering when the page is loaded...
                            Connections {
                                target: chatModel
                                onSmallPhotoChanged: {
                                    chatPictureThumbnail.photoData = chatModel.smallPhoto;
                                }
                            }
                        }

                        Rectangle {
                            id: chatSecretBackground
                            color: Theme.rgba(Theme.overlayBackgroundColor, Theme.opacityFaint)
                            width: chatPage.isPortrait ? TextSize.large : TextSize.medium
                            height: width
                            anchors.left: parent.left
                            anchors.bottom: parent.bottom
                            radius: parent.width / 2
                            visible: chatPage.isSecretChat
                        }

                        Image {
                            source: "image://theme/icon-s-secure"
                            width: chatPage.isPortrait ? TextSize.small : TextSize.extraSmall
                            height: width
                            anchors.centerIn: chatSecretBackground
                            visible: chatPage.isSecretChat
                        }

                    }

                    Item {
                        id: chatOverviewItem
                        opacity: visible ? 1 : 0
                        Behavior on opacity { FadeAnimation {} }
                        width: parent.width - headerRow.androidBackWidth - chatPictureThumbnail.width - Theme.paddingMedium
                        height: chatNameText.height + chatStatusText.height
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: chatPage.isPortrait ? Theme.paddingMedium : Theme.paddingSmall
                        Label {
                            id: chatNameText
                            width: Math.min(implicitWidth, parent.width)
                            anchors.right: AndroidTheme.active ? undefined : parent.right
                            text: chatPage.forumTopicId > 0 && chatPage.forumTopicInfo ? Emoji.emojify(Functions.enhanceHtmlEntities(chatPage.forumTopicInfo.name), font.pixelSize)
                                  : chatInformation.title !== "" ? Emoji.emojify(chatInformation.title, font.pixelSize) : qsTr("Unknown")
                            textFormat: Text.StyledText
                            font.pixelSize: chatPage.isPortrait ? TextSize.large : TextSize.medium
                            font.family: AndroidTheme.active ? AndroidTheme.fontFamily : IrisTheme.active ? IrisTheme.fontFamily : Theme.fontFamilyHeading
                            font.bold: AndroidTheme.active
                            color: AndroidTheme.active ? AndroidTheme.headerInk : IrisTheme.active ? IrisTheme.accent : Theme.highlightColor
                            truncationMode: TruncationMode.Fade
                            maximumLineCount: 1
                        }
                        Label {
                            id: chatStatusText
                            visible: !chatActivityText.visible
                            width: Math.min(implicitWidth, parent.width)
                            anchors {
                                right: AndroidTheme.active ? undefined : parent.right
                                bottom: parent.bottom
                            }
                            text: ""
                            textFormat: Text.StyledText
                            font.pixelSize: chatPage.isPortrait ? TextSize.extraSmall : TextSize.tiny
                            font.family: AndroidTheme.active ? AndroidTheme.fontFamily : IrisTheme.active ? IrisTheme.fontFamily : Theme.fontFamilyHeading
                            color: AndroidTheme.active ? AndroidTheme.headerInkDimmed : IrisTheme.active ? IrisTheme.inkSecondary : (headerMouseArea.pressed ? Theme.secondaryHighlightColor : Theme.secondaryColor)
                            truncationMode: TruncationMode.Fade
                            maximumLineCount: 1
                        }
                        Label {
                            // Takes the place of the status while someone is typing
                            id: chatActivityText
                            width: Math.min(implicitWidth, parent.width)
                            anchors {
                                right: AndroidTheme.active ? undefined : parent.right
                                bottom: parent.bottom
                            }
                            visible: text !== "" && !chatPage.isSelecting
                            text: chatActivity.text
                            textFormat: Text.StyledText
                            font.pixelSize: chatActivity.pixelSize
                            font.family: chatStatusText.font.family
                            color: AndroidTheme.active ? AndroidTheme.headerInk : IrisTheme.active ? IrisTheme.accent : Theme.highlightColor
                            truncationMode: TruncationMode.Fade
                            maximumLineCount: 1
                        }
                    }

                    Item {
                        id: searchInChatItem
                        visible: !chatOverviewItem.visible
                        opacity: visible ? 1 : 0
                        Behavior on opacity { FadeAnimation {} }
                        width: parent.width - headerRow.androidBackWidth - chatPictureThumbnail.width - Theme.paddingMedium
                        height: searchInChatField.height
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: chatPage.isPortrait ? Theme.paddingSmall : 0

                        SearchField {
                            id: searchInChatField
                            visible: false
                            width: visible ? parent.width - inChatSearchNavigation.width : 0
                            placeholderText: qsTr("Search in chat...")
                            active: searchInChatItem.visible
                            canHide: text === ""

                            onTextChanged: {
                                searchInChatTimer.restart();
                            }

                            onHideClicked: {
                                resetFocus();
                            }

                            EnterKey.iconSource: "image://theme/icon-m-enter-close"
                            EnterKey.onClicked: {
                                resetFocus();
                            }
                        }

                        Row {
                            id: inChatSearchNavigation
                            visible: chatPage.inChatSearchQuery !== ""
                            width: visible ? implicitWidth : 0
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter

                            Label {
                                anchors.verticalCenter: parent.verticalCenter
                                font.pixelSize: TextSize.extraSmall
                                color: AndroidTheme.active ? AndroidTheme.headerInkDimmed : Theme.secondaryColor
                                text: chatPage.inChatSearchMatches.length > 0
                                      ? qsTr("%1 of %2").arg(chatPage.inChatSearchIndex + 1).arg(chatPage.inChatSearchTotal)
                                      : (chatPage.inChatSearchLoading ? "…" : qsTr("No matches"))
                            }

                            IconButton {
                                anchors.verticalCenter: parent.verticalCenter
                                icon.source: "image://theme/icon-m-up" + (AndroidTheme.active ? "?" + AndroidTheme.headerInk : "")
                                icon.sourceSize: Qt.size(Theme.iconSizeMedium, Theme.iconSizeMedium)
                                enabled: chatPage.inChatSearchIndex + 1 < chatPage.inChatSearchMatches.length
                                         || (chatPage.inChatSearchMatches.length < chatPage.inChatSearchTotal && !chatPage.inChatSearchLoading)
                                onClicked: goToOlderInChatSearchMatch()
                            }

                            IconButton {
                                anchors.verticalCenter: parent.verticalCenter
                                icon.source: "image://theme/icon-m-down" + (AndroidTheme.active ? "?" + AndroidTheme.headerInk : "")
                                icon.sourceSize: Qt.size(Theme.iconSizeMedium, Theme.iconSizeMedium)
                                enabled: chatPage.inChatSearchIndex > 0
                                onClicked: goToNewerInChatSearchMatch()
                            }
                        }
                    }
                }


                PinnedMessageItem {
                    id: pinnedMessageItem
                    onRequestShowMessage: {
                        messageOverlayLoader.overlayMessage = pinnedMessageItem.displayedMessage;
                        messageOverlayLoader.active = true;
                    }
                    onRequestCloseMessage: {
                        messageOverlayLoader.overlayMessage = undefined;
                        messageOverlayLoader.active = false;
                    }
                }

                Item {
                    id: chatViewItem
                    width: parent.width
                    height: parent.height - headerRow.height - pinnedMessageItem.height - newMessageColumn.height - selectedMessagesActions.height

                    property int previousHeight;

                    Component.onCompleted: {
                        previousHeight = height;
                    }

                    onHeightChanged: {
                        if (previousHeight > height) {
                            var deltaHeight = previousHeight - height;
                            chatView.contentY = chatView.contentY + deltaHeight;
                        } else {
                            chatView.handleScrollPositionChanged();
                        }
                        previousHeight = height;
                    }

                    Timer {
                        id: chatViewCooldownTimer
                        interval: 2000
                        repeat: false
                        running: false
                        onTriggered: {
                            Debug.log("[ChatPage] Cooldown completed...");
                            chatView.inCooldown = false;

                            if (!chatPage.isInitialized) {
                                Debug.log("Page is initialized!");
                                chatPage.isInitialized = true;
                                chatView.handleScrollPositionChanged();
                            }
                            nextUnreadRefreshTimer.start();
                        }
                    }

                    Timer {
                        id: chatViewStartupReadTimer
                        interval: 200
                        repeat: false
                        running: false
                        onTriggered: {
                            if (!chatPage.isInitialized) {
                                Debug.log("Page is initialized!");
                                chatPage.isInitialized = true;
                                chatView.handleScrollPositionChanged();
                                if (chatPage.isChannel) {
                                    tdLibWrapper.getChatSponsoredMessage(chatInformation.id);
                                }
                                if (typeof chatPage.messageToShow !== "undefined" && chatPage.messageToShow !== {}) {
                                    messageOverlayLoader.overlayMessage = chatPage.messageToShow;
                                    messageOverlayLoader.active = true;
                                }
                                if (chatPage.messageIdToShow) {
                                    tdLibWrapper.getMessage(chatPage.chatInformation.id, chatPage.messageIdToShow);
                                }
                            }
                        }
                    }

                    Loader {
                        asynchronous: true
                        active: chatView.blurred
                        anchors.fill: chatView
                        sourceComponent: Component {
                            FastBlur {
                                source: chatView
                                radius: Theme.paddingLarge
                            }
                        }
                    }

                    SilicaListView {
                        id: chatView

                        visible: !blurred
                        property bool blurred: messageOverlayLoader.item || stickerPickerLoader.item || gifPickerLoader.item || emojiPickerLoader.item || voiceNoteOverlayLoader.item || inlineQuery.hasOverlay || stickerSetOverlayLoader.item

                        anchors.fill: parent
                        opacity: chatPage.loading ? 0 : 1
                        Behavior on opacity { FadeAnimation {} }
                        clip: true
                        highlightMoveDuration: 0
                        highlightResizeDuration: 0
                        property int lastReadSentIndex: -1
                        property bool inCooldown: false
                        property bool manuallyScrolledToBottom
                        // atYEnd needs the very last pixel, which a message that is still being
                        // laid out (picture, link preview) or a short flick easily misses
                        readonly property bool nearEnd: contentY + height >= originY + contentHeight - Theme.itemSizeSmall / 2
                        property QtObject precalculatedValues: QtObject {
                            readonly property alias page: chatPage
                            readonly property bool showUserInfo: page.isBasicGroup || ( page.isSuperGroup && !page.isChannel)
                            readonly property int profileThumbnailDimensions: showUserInfo ? Theme.itemSizeSmall : 0
                            readonly property int pageMarginDouble: 2 * Theme.horizontalPageMargin
                            readonly property int paddingMediumDouble: 2 * Theme.paddingMedium
                            readonly property int entryWidth: chatView.width - pageMarginDouble
                            readonly property int textItemWidth: entryWidth - profileThumbnailDimensions - Theme.paddingSmall
                            readonly property int backgroundWidth: page.isChannel ? textItemWidth : textItemWidth - pageMarginDouble
                            readonly property int backgroundRadius: textItemWidth/50
                            readonly property int textColumnWidth: backgroundWidth - Theme.horizontalPageMargin
                            readonly property int messageInReplyToHeight: TextSize.extraSmall * 2.571428571 + Theme.paddingSmall;
                            readonly property int webPagePreviewHeight: ( (textColumnWidth * 2 / 3) + (6 * TextSize.extraSmall) + ( 7 * Theme.paddingSmall) )
                            readonly property bool pageIsSelecting: chatPage.isSelecting
                        }

                        function handleScrollPositionChanged() {
                            Debug.log("Current position: ", chatView.contentY);
                            Debug.log("Contains sponsored messages?", chatPage.containsSponsoredMessages);
                            if (chatOverviewItem.visible && ( chatInformation.unread_count > 0 || chatPage.containsSponsoredMessages ) ) {
                                var bottomIndex = chatView.nearEnd ? chatView.count - 1
                                                                   : chatView.indexAt(chatView.contentX, ( chatView.contentY + chatView.height - Theme.horizontalPageMargin ));
                                if (bottomIndex > -1) {
                                    viewMessageTimer.queueViewMessage(bottomIndex)
                                }
                            } else {
                                readAllChatMentionsAndReactions();
                            }
                            manuallyScrolledToBottom = chatView.atYEnd
                        }

                        function scrollToIndex(index, mode) {
                            if(index > 0 && index < chatView.count) {
                                positionViewAtIndex(index, (mode === undefined) ? ListView.Contain : mode)
                                if(index === chatView.count - 1) {
                                    manuallyScrolledToBottom = true;
                                    if(!chatView.atYEnd) {
                                        chatView.positionViewAtEnd();
                                    }
                                }
                            }
                        }

                        onContentYChanged: {
                            if (!chatPage.loading && !chatView.inCooldown) {
                                if (chatView.indexAt(chatView.contentX, chatView.contentY) < 10) {
                                    Debug.log("[ChatPage] Trying to get older history items...");
                                    chatView.inCooldown = true;
                                    chatModel.triggerLoadMoreHistory();
                                } else if (chatView.nearEnd || chatView.indexAt(chatView.contentX, chatView.contentY) > ( count - 10)) {
                                    Debug.log("[ChatPage] Trying to get newer history items...");
                                    chatView.inCooldown = true;
                                    chatModel.triggerLoadMoreFuture();
                                }
                            }
                        }

                        onMovementEnded: {
                            handleScrollPositionChanged();
                            if (nearEnd) {
                                // Offer the banner again, also after it went away on its own
                                chatPage.nextUnreadBannerDismissed = false;
                                nextUnreadRefreshTimer.start();
                            }
                        }

                        onNearEndChanged: {
                            if (nearEnd) {
                                nextUnreadRefreshTimer.start();
                            } else {
                                chatPage.refreshNextUnreadBanner();
                            }
                        }

                        onQuickScrollAnimatingChanged: {
                            if (!quickScrollAnimating) {
                                handleScrollPositionChanged();
                                if(atYEnd) { // handle some false guesses from quick scroll
                                    chatView.scrollToIndex(chatView.count - 2)
                                    chatView.scrollToIndex(chatView.count - 1)
                                }
                            }
                        }

                        PushUpMenu {
                            MenuItem {
                                text: qsTr("Next unread chat")
                                onClicked: chatPage.openNextUnreadChat()
                            }
                        }

                        BoolFilterModel {
                            id: chatProxyModel
                            sourceModel: chatModel
                            filterRoleName: "album_entry_filter"
                            filterValue: false
                        }
                        model: chatProxyModel
                        header: Component {
                            Loader {
                                active: !!chatPage.botInformation
                                        && !!chatPage.botInformation.bot_info && chatPage.botInformation.bot_info.description.length > 0
                                asynchronous: true
                                width: chatView.width
                                sourceComponent: Component {
                                    Label {
                                        id: botInfoLabel
                                        topPadding: Theme.paddingLarge
                                        bottomPadding: Theme.paddingLarge
                                        leftPadding: Theme.horizontalPageMargin
                                        rightPadding: Theme.horizontalPageMargin
                                        text: Emoji.emojify(chatPage.botInformation.bot_info.description, font.pixelSize)
                                        font.pixelSize: TextSize.small
                                        color: Theme.highlightColor
                                        wrapMode: Text.Wrap
                                        textFormat: Text.StyledText
                                        horizontalAlignment: Text.AlignHCenter
                                        onLinkActivated: {
                                            var chatCommand = Functions.handleLink(link);
                                            if(chatCommand) {
                                                tdLibWrapper.sendTextMessage(chatInformation.id, chatCommand);
                                            }
                                        }
                                        linkColor: Theme.primaryColor
                                        visible: (text !== "")
                                    }
                                }
                            }
                        }

                        function getContentComponentHeight(contentType, content, parentWidth, albumEntries) {
                            var unit;
                            switch(contentType) {
                            case "messageAnimatedEmoji":
                                return content.animated_emoji.sticker.height;
                            case "messageAnimation":
                                return Functions.getVideoHeight(parentWidth, content.animation);
                            case "messageAudio":
                            case "messageVoiceNote":
                            case "messageDocument":
                                return Theme.itemSizeLarge;
                            case "messageContact":
                                return Theme.itemSizeLarge + Theme.itemSizeExtraSmall;
                            case "messageGame":
                                return parentWidth * 0.66666666 + Theme.itemSizeLarge; // 2 / 3;
                            case "messageLiveLocation":
                            case "messageLocation":
                            case "messageVenue":
                                return parentWidth * 0.66666666; // 2 / 3;
                            case "messagePhoto":
                                if(albumEntries > 0) {
                                    unit = (parentWidth * 0.66666666)
                                    return (albumEntries % 2 !== 0 ? unit * 0.75 : 0) + unit * albumEntries * 0.25
                                }
                                var biggest = content.photo.sizes[content.photo.sizes.length - 1];
                                if (!(biggest.width > 0 && biggest.height > 0)) {
                                    return parentWidth * 0.66666666;
                                }
                                var aspectRatio = biggest.width/biggest.height;
                                return Math.max(Theme.itemSizeExtraSmall, Math.min(parentWidth * 0.66666666, parentWidth / aspectRatio));
                            case "messagePoll":
                                return Theme.itemSizeSmall * (4 + content.poll.options);
                            case "messageSticker":
                                return content.sticker.height;
                            case "messageVideo":
                                if(albumEntries > 0) {
                                    unit = (parentWidth * 0.66666666)
                                    return (albumEntries % 2 !== 0 ? unit * 0.75 : 0) + unit * albumEntries * 0.25
                                }
                                return Functions.getVideoHeight(parentWidth, content.video);
                            case "messageVideoNote":
                                return parentWidth
                            }
                        }

                        readonly property var delegateMessagesContent: [
                            "messageAnimatedEmoji",
                            "messageAnimation",
                            "messageAudio",
                            "messageContact",
                            // "messageDice"
                            "messageDocument",
                            "messageGame",
                            // "messageInvoice",
                            "messageLiveLocation",
                            "messageLocation",
                            // "messagePassportDataSent",
                            // "messagePaymentSuccessful",
                            "messagePhoto",
                            "messagePoll",
                            // "messageProximityAlertTriggered",
                            "messageSticker",
                            "messageVenue",
                            "messageVideo",
                            "messageVideoNote",
                            "messageVoiceNote"
                        ]

                        readonly property var simpleDelegateMessages: ["messageBasicGroupChatCreate",
                                                                       "messageChatAddMembers",
                                                                       "messageChatChangePhoto",
                                                                       "messageChatChangeTitle",
                                                                       "messageChatDeleteMember",
                                                                       "messageChatDeletePhoto",
                                                                       "messageChatJoinByLink",
                                                                       "messageChatSetTtl",
                                                                       "messageChatSetMessageAutoDeleteTime",
                                                                       "messageChatUpgradeFrom",
                                                                       "messageContactRegistered",
                                                                       // "messageExpiredPhoto", "messageExpiredVideo","messageWebsiteConnected"
                                                                       "messageGameScore",
                                                                       "messageChatUpgradeTo",
                                                                       "messageCustomServiceAction",
                                                                       "messagePinMessage",
                                                                       "messageScreenshotTaken",
                                                                       "messageSupergroupChatCreate",
                                                                       "messageForumTopicCreated",
                                                                       "messageForumTopicEdited",
                                                                       "messageForumTopicIsClosedToggled",
                                                                       "messageForumTopicIsHiddenToggled",
                                                                       "messageUnsupported"]
                        delegate: Loader {
                            width: chatView.width
                            Component {
                                id: messageListViewItemComponent
                                MessageListViewItem {
                                    precalculatedValues: chatView.precalculatedValues
                                    chatId: chatModel.chatId
                                    myMessage: model.display
                                    messageId: model.message_id
                                    messageAlbumMessageIds: model.album_message_ids
                                    messageViewCount: model.view_count
                                    reactions: model.reactions
                                    chatReactions: availableReactions
                                    messageIndex: chatProxyModel.mapRowToSource(model.index)
                                    hasContentComponent: !!myMessage.content && chatView.delegateMessagesContent.indexOf(model.content_type) > -1
                                    canReplyToMessage: chatPage.canSendMessages
                                    onReplyToMessage: {
                                        newMessageInReplyToRow.inReplyToMessage = myMessage
                                        newMessageTextField.focus = true
                                    }
                                    onEditMessage: {
                                        newMessageColumn.editMessageId = messageId
                                        // Media messages have a caption (possibly empty) instead of a text
                                        var caption = myMessage.content ? myMessage.content.caption : undefined
                                        newMessageColumn.editMessageIsCaption = !!caption
                                        newMessageColumn.editMessageCaptionAboveMedia = !!(myMessage.content && myMessage.content.show_caption_above_media)
                                        newMessageTextField.text = caption ? caption.text : Functions.getMessageText(myMessage, false, chatPage.myUserId, true)
                                        newMessageTextField.focus = true
                                    }
                                    onForwardMessage: {
                                        startForwardingMessages([myMessage])
                                    }
                                    onForwardMessageSilently: {
                                        startForwardingMessages([myMessage], true)
                                    }
                                }
                            }
                            Component {
                                id: messageListViewItemSimpleComponent
                                MessageListViewItemSimple {}
                            }
                            Component {
                                id: messageListViewItemHiddenComponent
                                Item {
                                    property var myMessage: display
                                    property bool senderIsUser: myMessage.sender_id["@type"] === "messageSenderUser"
                                    property var userInformation: senderIsUser ? tdLibWrapper.getUserInformation(myMessage.sender_id.user_id) : null
                                    property bool isOwnMessage: senderIsUser && chatPage.myUserId === myMessage.sender_id.user_id
                                    height: 1
                                }
                            }
                            sourceComponent: chatView.simpleDelegateMessages.indexOf(model.content_type) > -1
                                               ? messageListViewItemSimpleComponent
                                               : messageListViewItemComponent
                        }
                        VerticalScrollDecorator { flickable: chatView }

                        ViewPlaceholder {
                            id: chatViewPlaceholder
                            enabled: chatView.count === 0
                            text: (chatPage.isSecretChat && !chatPage.isSecretChatReady) ? qsTr("This secret chat is not yet ready. Your chat partner needs to go online first.") : qsTr("This chat is empty.")
                        }
                    }

                    Column {
                        width: parent.width
                        height: loadingLabel.height + loadingBusyIndicator.height + Theme.paddingMedium
                        spacing: Theme.paddingMedium
                        anchors.verticalCenter: parent.verticalCenter

                        opacity: chatPage.loading ? 1 : 0
                        Behavior on opacity { FadeAnimation {} }
                        visible: chatPage.loading

                        InfoLabel {
                            id: loadingLabel
                            text: qsTr("Loading messages...")
                        }

                        BusyIndicator {
                            id: loadingBusyIndicator
                            anchors.horizontalCenter: parent.horizontalCenter
                            running: chatPage.loading
                            size: BusyIndicatorSize.Large
                        }
                    }

                    Item {
                        id: chatUnreadMessagesItem
                        width: TextSize.huge
                        height: TextSize.huge
                        anchors.right: parent.right
                        anchors.rightMargin: Theme.paddingMedium
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: Theme.paddingMedium
                        visible: !chatPage.loading && chatInformation.unread_count > 0 && chatOverviewItem.visible
                        Rectangle {
                            id: chatUnreadMessagesCountBackground
                            color: Theme.highlightBackgroundColor
                            anchors.fill: parent
                            radius: width / 2
                            visible: chatUnreadMessagesItem.visible
                        }

                        Text {
                            id: chatUnreadMessagesCount
                            font.pixelSize: TextSize.medium
                            font.bold: true
                            color: Theme.primaryColor
                            anchors.centerIn: chatUnreadMessagesCountBackground
                            visible: chatUnreadMessagesItem.visible
                            text: Functions.formatUnreadCount(chatInformation.unread_count)
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                chatView.scrollToIndex(chatView.count - 1 - chatInformation.unread_count)
                            }
                        }
                    }

                    // Shown at the bottom once this chat is read and another one is waiting.
                    // A tap-able banner instead of the push-up menu, which only opens when the
                    // list sits exactly at its end.
                    BackgroundItem {
                        id: nextUnreadBanner
                        readonly property bool wanted: !!chatPage.nextUnreadChatForBanner && !chatPage.loading && chatOverviewItem.visible
                                 && !stickerPickerLoader.active && !gifPickerLoader.active && !emojiPickerLoader.active && !voiceNoteOverlayLoader.active
                                 && !chatPage.nextUnreadBannerDismissed
                        opacity: wanted ? 1.0 : 0.0
                        visible: opacity > 0
                        Behavior on opacity { FadeAnimation {} }
                        // Untouched for 5 seconds: let it go
                        onWantedChanged: {
                            if (wanted) {
                                nextUnreadHideTimer.restart();
                            } else {
                                nextUnreadHideTimer.stop();
                            }
                        }
                        onDownChanged: {
                            if (down) {
                                nextUnreadHideTimer.stop();
                            } else if (wanted) {
                                nextUnreadHideTimer.restart();
                            }
                        }
                        Timer {
                            id: nextUnreadHideTimer
                            interval: 5000
                            onTriggered: chatPage.nextUnreadBannerDismissed = true
                        }
                        anchors {
                            left: parent.left
                            right: parent.right
                            bottom: parent.bottom
                        }
                        height: Theme.itemSizeSmall
                        onClicked: chatPage.openNextUnreadChat()

                        Rectangle {
                            anchors.fill: parent
                            color: Theme.rgba(Theme.highlightBackgroundColor, nextUnreadBanner.down ? 0.95 : 0.85)
                        }
                        Label {
                            font.pixelSize: TextSize.medium
                            anchors {
                                left: parent.left
                                leftMargin: Theme.horizontalPageMargin
                                right: nextUnreadIcon.left
                                rightMargin: Theme.paddingMedium
                                verticalCenter: parent.verticalCenter
                            }
                            truncationMode: TruncationMode.Fade
                            color: Theme.primaryColor
                            text: chatPage.nextUnreadChatForBanner
                                  ? qsTr("Next unread chat: %1").arg(chatPage.nextUnreadChatForBanner.title)
                                  : ""
                        }
                        Icon {
                            id: nextUnreadIcon
                            source: "image://theme/icon-m-right"
                            anchors {
                                right: parent.right
                                rightMargin: Theme.horizontalPageMargin
                                verticalCenter: parent.verticalCenter
                            }
                        }
                    }

                    Loader {
                        id: stickerPickerLoader
                        active: false
                        asynchronous: true
                        width: parent.width
                        height: active ? parent.height : 0
                        source: "../components/StickerPicker.qml"
                    }

                    Connections {
                        target: stickerPickerLoader.item
                        onStickerPicked: {
                            Debug.log("Sticker picked: " + stickerId);
                            stickerManager.setNeedsReload(true);
                            tdLibWrapper.sendStickerMessage(chatInformation.id, stickerId, newMessageColumn.replyToMessageId);
                            stickerPickerLoader.active = false;
                            attachmentOptionsFlickable.isNeeded = false;
                            newMessageInReplyToRow.inReplyToMessage = null;
                            newMessageColumn.editMessageId = "0";
                        }
                    }

                    Loader {
                        id: emojiPickerLoader
                        active: false
                        asynchronous: true
                        width: parent.width
                        height: active ? parent.height : 0
                        source: "../components/EmojiPicker.qml"
                    }

                    Connections {
                        target: emojiPickerLoader.item
                        onEmojiPicked: chatPage.insertEmoji(emoji)
                    }

                    Loader {
                        id: gifPickerLoader
                        active: false
                        asynchronous: true
                        width: parent.width
                        height: active ? parent.height : 0
                        source: "../components/GifPicker.qml"
                        onLoaded: item.chatId = chatInformation.id
                    }

                    Connections {
                        target: gifPickerLoader.item
                        onGifPicked: {
                            if (gif.kind === "saved") {
                                tdLibWrapper.sendAnimationMessage(chatInformation.id, gif.fileId, newMessageColumn.replyToMessageId);
                            } else {
                                tdLibWrapper.sendInlineQueryResultMessage(chatInformation.id, 0, newMessageColumn.replyToMessageId, gif.queryId, gif.resultId);
                            }
                            gifPickerLoader.active = false;
                            attachmentOptionsFlickable.isNeeded = false;
                            newMessageInReplyToRow.inReplyToMessage = null;
                            newMessageColumn.editMessageId = "0";
                        }
                    }

                    Loader {
                        id: messageOverlayLoader

                        property var overlayMessage;

                        active: false
                        asynchronous: true
                        width: parent.width
                        height: active ? parent.height : 0
                        sourceComponent: Component {
                            MessageOverlayFlickable {
                                overlayMessage: messageOverlayLoader.overlayMessage
                                showHeader: !chatPage.isChannel
                                onRequestClose: {
                                    messageOverlayLoader.active = false;
                                }
                            }
                        }
                    }

                    Loader {
                        id: voiceNoteOverlayLoader
                        active: false
                        asynchronous: true
                        width: parent.width
                        height: active ? parent.height : 0
                        source: "../components/VoiceNoteOverlay.qml"
                        onActiveChanged: {
                            if (!active) {
                                gtgramUtils.stopRecordingVoiceNote();
                            }
                        }
                    }

                    Loader {
                        id: stickerSetOverlayLoader

                        property string stickerSetId;

                        active: false
                        asynchronous: true
                        width: parent.width
                        height: active ? parent.height : 0
                        sourceComponent: Component {
                            StickerSetOverlay {
                                stickerSetId: stickerSetOverlayLoader.stickerSetId
                                onRequestClose: {
                                    stickerSetOverlayLoader.active = false;
                                }
                            }
                        }

                        onActiveChanged: {
                            if (active) {
                                attachmentOptionsFlickable.isNeeded = false;
                            }
                        }
                    }

                    InlineQuery {
                        id: inlineQuery
                        textField: newMessageTextField
                        chatId: chatInformation.id
                    }
                }

                Column {
                    id: newMessageColumn
                    spacing: Theme.paddingSmall
                    topPadding: Theme.paddingSmall + inlineQuery.buttonPadding
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: height > 0
                    width: parent.width - ( 2 * Theme.horizontalPageMargin )
                    height: isNeeded ? implicitHeight : 0
                    Behavior on height { SmoothedAnimation { duration: 200 } }

                    readonly property bool isNeeded: !chatPage.isSelecting && chatPage.canSendMessages
                    property string replyToMessageId: "0";
                    property string editMessageId: "0";
                    property bool editMessageIsCaption: false
                    property bool editMessageCaptionAboveMedia: false

                    InReplyToRow {
                        onInReplyToMessageChanged: {
                            if (inReplyToMessage) {
                                newMessageColumn.replyToMessageId = newMessageInReplyToRow.inReplyToMessage.id.toString()
                                newMessageInReplyToRow.visible = true;
                            } else {
                                newMessageInReplyToRow.visible = false;
                                newMessageColumn.replyToMessageId = "0";
                            }
                        }

                        editable: true

                        onClearRequested: {
                            newMessageInReplyToRow.inReplyToMessage = null;
                        }

                        id: newMessageInReplyToRow
                        myUserId: chatPage.myUserId
                        visible: false
                    }

                    Flickable {
                        id: attachmentOptionsFlickable

                        property bool isNeeded: false
                        width: chatPage.width
                        x: -Theme.horizontalPageMargin
                        height: isNeeded && !inlineQuery.userNameIsValid ? attachmentOptionsRow.height : 0
                        Behavior on height { SmoothedAnimation { duration: 200 } }
                        visible: height > 0
                        contentHeight: attachmentOptionsRow.height
                        contentWidth: Math.max(width, attachmentOptionsRow.width)
                        property bool fadeRight: (attachmentOptionsRow.width-contentX) > width
                        property bool fadeLeft: !fadeRight && contentX > 0
                        layer.enabled: fadeRight || fadeLeft
                        layer.effect: OpacityRampEffectBase {
                            direction: attachmentOptionsFlickable.fadeRight ? OpacityRamp.LeftToRight : OpacityRamp.RightToLeft
                            source: attachmentOptionsFlickable
                            slope: 1 + 6 * (chatPage.width) / Screen.width
                            offset: 1 - 1 / slope
                        }


                        Row {
                            id: attachmentOptionsRow

                            height: attachImageIconButton.height

                            anchors.right: parent.right
                            layoutDirection: Qt.RightToLeft
                            spacing: Theme.paddingMedium
                            leftPadding: Theme.horizontalPageMargin
                            rightPadding: Theme.horizontalPageMargin

                            IconButton {
                                id: attachImageIconButton
                                visible: chatPage.hasSendPrivilege("can_send_photos")
                                icon.source: "image://theme/icon-m-image"
                                onClicked: {
                                    // Multi-select picker: tap several photos, then accept.
                                    // Two or more are sent together as an album.
                                    var picker = pageStack.push("Sailfish.Pickers.MultiImagePickerDialog", {
                                        allowedOrientations: chatPage.allowedOrientations
                                    })
                                    picker.accepted.connect(function(){
                                        var selectedPictures = [];
                                        var selectedPaths = [];
                                        for (var i = 0; i < picker.selectedContent.count; i += 1) {
                                            var item = picker.selectedContent.get(i);
                                            var itemPath = item.filePath ? item.filePath.toString() : chatPage.normalizeSharedFilePath(item.url);
                                            if (itemPath !== "") {
                                                selectedPictures.push(item);
                                                selectedPaths.push(itemPath);
                                            }
                                        }
                                        if (selectedPaths.length === 0) {
                                            return;
                                        }
                                        Debug.log("Selected pictures: ", selectedPaths.join(", "));
                                        clearAttachmentPreviewRow();
                                        attachmentOptionsFlickable.isNeeded = false;
                                        var first = selectedPictures[0];
                                        attachmentPreviewRow.fileProperties = {
                                            filePath: selectedPaths[0],
                                            fileName: first.fileName || chatPage.getSharedFileName(selectedPaths[0]),
                                            mimeType: first.mimeType || "",
                                            url: first.url ? first.url.toString() : "file://" + encodeURI(selectedPaths[0])
                                        };
                                        attachmentPreviewRow.files = selectedPaths.map(function(path) { return { type: "photo", filePath: path }; });
                                        attachmentPreviewRow.isPicture = true;
                                        controlSendButton();
                                    })
                                }
                            }
                            IconButton {
                                visible: chatPage.hasSendPrivilege("can_send_videos")
                                icon.source: "image://theme/icon-m-video"
                                onClicked: {
                                    var picker = pageStack.push("Sailfish.Pickers.VideoPickerPage", {
                                        allowedOrientations: chatPage.allowedOrientations
                                    })
                                    picker.selectedContentPropertiesChanged.connect(function(){
                                        attachmentOptionsFlickable.isNeeded = false;
                                        clearAttachmentPreviewRow();
                                        Debug.log("Selected video: ", picker.selectedContentProperties.filePath );
                                        attachmentPreviewRow.fileProperties = picker.selectedContentProperties;
                                        attachmentPreviewRow.isVideo = true;
                                        controlSendButton();
                                    })
                                }
                            }
                            IconButton {
                                visible: chatPage.hasSendPrivilege("can_send_voice_notes")
                                icon.source: "image://theme/icon-m-mic"
                                icon.sourceSize {
                                    width: Theme.iconSizeMedium
                                    height: Theme.iconSizeMedium
                                }
                                highlighted: down || voiceNoteOverlayLoader.active
                                onClicked: {
                                    voiceNoteOverlayLoader.active = !voiceNoteOverlayLoader.active;
                                    stickerPickerLoader.active = false;
                                    gifPickerLoader.active = false;
                                    emojiPickerLoader.active = false;
                                }
                            }
                            IconButton {
                                visible: chatPage.hasSendPrivilege("can_send_documents")
                                icon.source: "image://theme/icon-m-document"
                                onClicked: {
                                    var picker = pageStack.push("Sailfish.Pickers.FilePickerPage", {
                                        allowedOrientations: chatPage.allowedOrientations
                                    })
                                    picker.selectedContentPropertiesChanged.connect(function(){
                                        attachmentOptionsFlickable.isNeeded = false;
                                        clearAttachmentPreviewRow();
                                        Debug.log("Selected document: ", picker.selectedContentProperties.filePath );
                                        attachmentPreviewRow.fileProperties = picker.selectedContentProperties;
                                        attachmentPreviewRow.isDocument = true;
                                        controlSendButton();
                                    })
                                }
                            }
                            IconButton {
                                visible: chatPage.hasSendPrivilege("can_send_other_messages")
                                icon.source: "../../images/icon-m-sticker.svg"
                                icon.sourceSize {
                                    width: Theme.iconSizeMedium
                                    height: Theme.iconSizeMedium
                                }
                                highlighted: down || stickerPickerLoader.active
                                onClicked: {
                                    stickerPickerLoader.active = !stickerPickerLoader.active;
                                    gifPickerLoader.active = false;
                                    voiceNoteOverlayLoader.active = false;
                                    emojiPickerLoader.active = false;
                                }
                            }
                            BackgroundItem {
                                id: gifButton
                                visible: chatPage.hasSendPrivilege("can_send_other_messages")
                                width: Theme.itemSizeSmall
                                height: Theme.itemSizeSmall
                                highlighted: down || gifPickerLoader.active
                                onClicked: {
                                    gifPickerLoader.active = !gifPickerLoader.active;
                                    stickerPickerLoader.active = false;
                                    voiceNoteOverlayLoader.active = false;
                                    emojiPickerLoader.active = false;
                                }
                                Label {
                                    anchors.centerIn: parent
                                    text: "GIF"
                                    font.pixelSize: TextSize.small
                                    font.bold: true
                                    color: gifButton.highlighted ? Theme.highlightColor : Theme.primaryColor
                                }
                            }
                            IconButton {
                                visible: !(chatPage.isPrivateChat || chatPage.isSecretChat) && chatPage.hasSendPrivilege("can_send_polls")
                                icon.source: "image://theme/icon-m-question"
                                onClicked: {
                                    pageStack.push(Qt.resolvedUrl("../pages/PollCreationPage.qml"), { "chatId" : chatInformation.id, groupName: chatInformation.title});
                                    attachmentOptionsFlickable.isNeeded = false;
                                }
                            }
                            IconButton {
                                visible: gtgramUtils.supportsGeoLocation() && newMessageTextField.text === ""
                                icon.source: "image://theme/icon-m-location"
                                icon.sourceSize {
                                    width: Theme.iconSizeMedium
                                    height: Theme.iconSizeMedium
                                }
                                onClicked: {
                                    gtgramUtils.startGeoLocationUpdates();
                                    attachmentOptionsFlickable.isNeeded = false;
                                    attachmentPreviewRow.isLocation = true;
                                    attachmentPreviewRow.attachmentDescription = qsTr("Location: Obtaining position...");
                                    controlSendButton();
                                }
                            }
                        }

                    }


                    Row {
                        id: attachmentPreviewRow
                        visible: (!!locationData || !!fileProperties || isVoiceNote) && !inlineQuery.userNameIsValid
                        spacing: Theme.paddingMedium
                        width: parent.width
                        layoutDirection: Qt.RightToLeft
                        anchors.right: parent.right

                        property bool isPicture: false;
                        property bool isVideo: false;
                        property bool isDocument: false;
                        property bool isVoiceNote: false;
                        property int voiceNoteDurationSeconds: 0;
                        property bool isLocation: false;
                        property var locationData: null;
                        property var geocodedAddress: qsTr("Unknown address")
                        property var fileProperties: null;
                        // Every chosen file as { type, filePath }, see TDLibWrapper::sendFiles
                        property var files: [];
                        readonly property bool hasSeveralFiles: files.length > 1
                        readonly property bool onlyPhotos: files.every(function(file) { return file.type === "photo"; })
                        property string attachmentDescription: "";

                        function getLocationDescription() {
                            return qsTr("Obtaining Position...") + " | " + qsTr("Accuracy: %1m").arg(attachmentPreviewRow.locationData.horizontalAccuracy) + "\n"
                                    + attachmentPreviewRow.geocodedAddress;
                        }

                        Connections {
                            target: gtgramUtils
                            onNewPositionInformation: {
                                attachmentPreviewRow.locationData = positionInformation;
                                if (attachmentPreviewRow.isLocation) {
                                    attachmentPreviewRow.attachmentDescription = attachmentPreviewRow.getLocationDescription();
                                }
                            }
                            onNewGeocodedAddress: {
                                attachmentPreviewRow.geocodedAddress = geocodedAddress;
                                if (attachmentPreviewRow.isLocation) {
                                    attachmentPreviewRow.attachmentDescription = attachmentPreviewRow.getLocationDescription();
                                }
                            }
                        }

                        IconButton {
                            id: removeAttachmentsIconButton
                            icon.source: "image://theme/icon-m-clear"
                            onClicked: {
                                clearAttachmentPreviewRow();
                                controlSendButton();
                            }
                        }

                        Thumbnail {
                            id: attachmentPreviewImage
                            width: Theme.itemSizeMedium
                            height: Theme.itemSizeMedium
                            sourceSize.width: width
                            sourceSize.height: height

                            fillMode: Thumbnail.PreserveAspectCrop
                            mimeType: !!attachmentPreviewRow.fileProperties ? attachmentPreviewRow.fileProperties.mimeType || "" : ""
                            source: !!attachmentPreviewRow.fileProperties ? attachmentPreviewRow.fileProperties.url || "" : ""
                            visible: attachmentPreviewRow.isPicture || attachmentPreviewRow.isVideo
                        }

                        Label {
                            id: attachmentPreviewText
                            font.pixelSize: TextSize.small
                            text: ( attachmentPreviewRow.isVoiceNote || attachmentPreviewRow.isLocation ) ? attachmentPreviewRow.attachmentDescription
                                  : attachmentPreviewRow.hasSeveralFiles ? ( attachmentPreviewRow.onlyPhotos
                                        ? qsTr("%Ln photos", "", attachmentPreviewRow.files.length)
                                        : qsTr("%Ln files", "", attachmentPreviewRow.files.length) )
                                  : ( !!attachmentPreviewRow.fileProperties ? attachmentPreviewRow.fileProperties.fileName || "" : "" );
                            anchors.verticalCenter: parent.verticalCenter

                            width: parent.width - removeAttachmentsIconButton.width - Theme.paddingMedium - (attachmentPreviewImage.visible ? attachmentPreviewImage.width + Theme.paddingMedium : 0)
                            maximumLineCount: 2
                            wrapMode: Text.Wrap
                            truncationMode: TruncationMode.Fade
                            color: Theme.secondaryColor
                            visible: attachmentPreviewRow.isDocument || attachmentPreviewRow.isVoiceNote || attachmentPreviewRow.isLocation
                                     || attachmentPreviewRow.hasSeveralFiles
                        }
                    }

                    Row {
                        id: uploadStatusRow
                        visible: false
                        spacing: Theme.paddingMedium
                        width: parent.width
                        anchors.right: parent.right

                        Text {
                            id: uploadingText
                            font.pixelSize: TextSize.small
                            text: qsTr("Uploading...")
                            anchors.verticalCenter: parent.verticalCenter
                            color: Theme.secondaryColor
                            visible: uploadStatusRow.visible
                        }

                        ProgressBar {
                            id: uploadingProgressBar
                            minimumValue: 0
                            maximumValue: 100
                            value: 0
                            visible: uploadStatusRow.visible
                            width: parent.width - uploadingText.width - Theme.paddingMedium
                        }

                    }

                    Column {
                        id: emojiColumn
                        width: parent.width
                        anchors.horizontalCenter: parent.horizontalCenter
                        visible: emojiProposals ? ( emojiProposals.length > 0 ? true : false ) : false
                        opacity: emojiProposals ? ( emojiProposals.length > 0 ? 1 : 0 ) : 0
                        Behavior on opacity { NumberAnimation {} }
                        spacing: Theme.paddingMedium

                        Flickable {
                            width: parent.width
                            height: emojiResultRow.height + Theme.paddingSmall
                            anchors.horizontalCenter: parent.horizontalCenter
                            contentWidth: emojiResultRow.width
                            clip: true
                            Row {
                                id: emojiResultRow
                                spacing: Theme.paddingMedium
                                Repeater {
                                    model: emojiProposals

                                    Item {
                                        height: singleEmojiRow.height
                                        width: singleEmojiRow.width

                                        Row {
                                            id: singleEmojiRow
                                            spacing: Theme.paddingSmall

                                            Image {
                                                id: emojiPicture
                                                source: "../js/emoji/" + modelData.file_name +".svg"
                                                width: TextSize.large
                                                height: TextSize.large
                                            }

                                        }

                                        MouseArea {
                                            anchors.fill: parent
                                            onClicked: {
                                                replaceMessageText(newMessageTextField.text, newMessageTextField.cursorPosition, modelData.emoji);
                                                emojiProposals = null;
                                            }
                                        }
                                    }

                                }
                            }
                        }
                    }

                    Column {
                        id: atMentionColumn
                        width: parent.width
                        anchors.horizontalCenter: parent.horizontalCenter
                        visible: opacity > 0
                        opacity: knownUsersRepeater.count > 0 ? 1 : 0
                        Behavior on opacity { NumberAnimation {} }
                        height: knownUsersRepeater.count > 0 ? childrenRect.height : 0
                        Behavior on height { SmoothedAnimation { duration: 200 } }
                        spacing: Theme.paddingMedium

                        Flickable {
                            width: parent.width
                            height: atMentionResultRow.height + Theme.paddingSmall
                            anchors.horizontalCenter: parent.horizontalCenter
                            contentWidth: atMentionResultRow.width
                            clip: true
                            Row {
                                id: atMentionResultRow
                                spacing: Theme.paddingMedium
                                Repeater {
                                    id: knownUsersRepeater

                                    Item {
                                        id: knownUserItem
                                        height: singleAtMentionRow.height
                                        width: singleAtMentionRow.width

                                        property string atMentionText: "@" + (user_name ? user_name : user_id + "(" + title + ")");

                                        Row {
                                            id: singleAtMentionRow
                                            spacing: Theme.paddingSmall

                                            Item {
                                                width: TextSize.huge
                                                height: TextSize.huge
                                                anchors.verticalCenter: parent.verticalCenter
                                                ProfileThumbnail {
                                                    id: atMentionThumbnail
                                                    replacementStringHint: title
                                                    width: parent.width
                                                    height: parent.width
                                                    photoData: photo_small
                                                }
                                            }

                                            Column {
                                                Text {
                                                    text: Emoji.emojify(title, TextSize.extraSmall)
                                                    textFormat: Text.StyledText
                                                    color: Theme.primaryColor
                                                    font.pixelSize: TextSize.extraSmall
                                                    font.bold: true
                                                }
                                                Text {
                                                    id: userHandleText
                                                    text: user_handle
                                                    textFormat: Text.StyledText
                                                    color: Theme.primaryColor
                                                    font.pixelSize: TextSize.extraSmall
                                                }
                                            }
                                        }

                                        MouseArea {
                                            anchors.fill: parent
                                            onClicked: {
                                                replaceMessageText(newMessageTextField.text, newMessageTextField.cursorPosition, knownUserItem.atMentionText);
                                                knownUsersRepeater.model = undefined;
                                            }
                                        }
                                    }

                                }
                            }
                        }
                    }

                    Row {
                        width: parent.width
                        spacing: Theme.paddingSmall
                        visible: newMessageColumn.editMessageId !== "0"

                        Text {
                            width: parent.width - Theme.paddingSmall - removeEditMessageIconButton.width

                            anchors.verticalCenter: parent.verticalCenter

                            id: editMessageText
                            font.pixelSize: TextSize.small
                            font.bold: true
                            text: qsTr("Edit Message")
                            color: Theme.secondaryColor
                        }

                        IconButton {
                            id: removeEditMessageIconButton
                            icon.source: "image://theme/icon-m-clear"
                            onClicked: {
                                newMessageColumn.editMessageId = "0";
                                newMessageTextField.text = "";
                            }
                        }
                    }

                    Row {
                        id: newMessageRow
                        width: parent.width
                        anchors.horizontalCenter: parent.horizontalCenter

                        TextArea {
                            id: newMessageTextField
                            width: parent.width - (emojiIconButton.visible ? emojiIconButton.width : 0) - (attachmentIconButton.visible ? attachmentIconButton.width : 0) - (newMessageSendButton.visible ? newMessageSendButton.width : 0) - (cancelInlineQueryButton.visible ? cancelInlineQueryButton.width : 0)
                            height: Math.min(chatContainer.height / 3, implicitHeight)
                            anchors.verticalCenter: parent.verticalCenter
                            font.pixelSize: TextSize.small
                            font.family: AndroidTheme.active ? AndroidTheme.fontFamily : IrisTheme.active ? IrisTheme.fontFamily : Theme.fontFamily
                            placeholderText: chatPage.silentByDefault ? qsTr("Your message (silent)") : qsTr("Your message")
                            labelVisible: false
                            textLeftMargin: 0
                            textTopMargin: 0
                            enabled: !attachmentPreviewRow.isLocation
                            focus: appSettings.focusTextAreaOnChatOpen
                            EnterKey.onClicked: {
                                if (appSettings.sendByEnter) {
                                    var messageText = newMessageTextField.text;
                                    newMessageTextField.text = messageText.substring(0, newMessageTextField.cursorPosition -1) + messageText.substring(newMessageTextField.cursorPosition);
                                    sendMessage();
                                    newMessageTextField.text = "";
                                    if(!appSettings.focusTextAreaAfterSend) {
                                        newMessageTextField.focus = false;
                                    }
                                }
                            }

                            EnterKey.enabled: !inlineQuery.userNameIsValid && (!appSettings.sendByEnter || text.length)
                            EnterKey.iconSource: appSettings.sendByEnter ? "image://theme/icon-m-chat" : "image://theme/icon-m-enter"

                            onTextChanged: {
                                controlSendButton();
                                textReplacementTimer.restart();
                            }
                            onActiveFocusChanged: {
                                if (activeFocus) {
                                    messageOptionsDrawer.open = false
                                }
                            }
                        }

                        IconButton {
                            id: emojiIconButton
                            icon.source: "../../images/icon-m-emoji.svg"
                            icon.sourceSize {
                                width: Theme.iconSizeMedium
                                height: Theme.iconSizeMedium
                            }
                            highlighted: down || emojiPickerLoader.active
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: Theme.paddingSmall
                            enabled: !stickerSetOverlayLoader.item && !attachmentPreviewRow.isLocation
                            visible: !inlineQuery.userNameIsValid
                            onClicked: {
                                emojiPickerLoader.active = !emojiPickerLoader.active;
                                if (emojiPickerLoader.active) {
                                    stickerPickerLoader.active = false;
                                    gifPickerLoader.active = false;
                                    voiceNoteOverlayLoader.active = false;
                                    // Let the emoji grid use the space of the keyboard
                                    newMessageTextField.focus = false;
                                }
                            }
                        }

                        IconButton {
                            id: attachmentIconButton
                            icon.source: "image://theme/icon-m-attach?" +  (AndroidTheme.active ? (attachmentOptionsFlickable.isNeeded ? AndroidTheme.accent : AndroidTheme.inkSecondary)
                                                                                    : (attachmentOptionsFlickable.isNeeded ? Theme.highlightColor : Theme.primaryColor))
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: Theme.paddingSmall
                            enabled: !attachmentPreviewRow.visible && !stickerSetOverlayLoader.item
                            visible: !inlineQuery.userNameIsValid
                            onClicked: {
                                if (attachmentOptionsFlickable.isNeeded) {
                                    attachmentOptionsFlickable.isNeeded = false;
                                    stickerPickerLoader.active = false;
                                    gifPickerLoader.active = false;
                                    voiceNoteOverlayLoader.active = false;
                                } else {
                                    attachmentOptionsFlickable.isNeeded = true;
                                }
                            }
                        }

                        IconButton {
                            id: newMessageSendButton
                            icon.source: AndroidTheme.active ? "../../images/android-send-" + (AndroidTheme.dark ? "dark" : "light") + ".svg" : "image://theme/icon-m-chat"
                            icon.sourceSize {
                                width: Theme.iconSizeMedium
                                height: Theme.iconSizeMedium
                            }
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: Theme.paddingSmall
                            visible: !inlineQuery.userNameIsValid && (!appSettings.sendByEnter || attachmentPreviewRow.visible)
                            enabled: false
                            onClicked: {
                                sendMessageWithOptions({});
                            }
                            // Send silently, schedule, send when online - not while editing a message
                            onPressAndHold: {
                                if (newMessageColumn.editMessageId === "0") {
                                    sendOptionsColumn.open = !sendOptionsColumn.open;
                                }
                            }
                            onEnabledChanged: {
                                if (!enabled) {
                                    sendOptionsColumn.open = false;
                                }
                            }
                        }

                        Item {
                            width: cancelInlineQueryButton.width
                            height: cancelInlineQueryButton.height
                            visible: inlineQuery.userNameIsValid
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: Theme.paddingSmall

                            IconButton {
                                id: cancelInlineQueryButton
                                icon.source: "image://theme/icon-m-cancel"
                                visible: parent.visible
                                opacity: inlineQuery.isLoading ? 0.2 : 1
                                Behavior on opacity { FadeAnimation {} }
                                onClicked: {
                                    if(inlineQuery.query !== "") {
                                        newMessageTextField.text = "@" + inlineQuery.userName + " "
                                        newMessageTextField.cursorPosition = newMessageTextField.text.length
                                        lostFocusTimer.start();
                                    } else {
                                        newMessageTextField.text = ""
                                    }
                                }
                                onPressAndHold: {
                                    newMessageTextField.text = ""
                                }
                            }

                            BusyIndicator {
                                size: BusyIndicatorSize.Small
                                anchors.centerIn: parent
                                running: inlineQuery.isLoading
                            }
                        }


                    }

                    Column {
                        id: sendOptionsColumn
                        width: parent.width
                        height: open ? implicitHeight : 0
                        visible: height > 0
                        clip: true
                        Behavior on height { SmoothedAnimation { duration: 200 } }

                        property bool open: false

                        BackgroundItem {
                            width: parent.width
                            height: Theme.itemSizeExtraSmall
                            visible: !chatPage.silentByDefault
                            onClicked: chatPage.sendMessageWithOptions({ "silent": true })
                            Label {
                                font.pixelSize: TextSize.medium
                                anchors.centerIn: parent
                                text: qsTr("Send silently")
                                color: parent.highlighted ? Theme.highlightColor : Theme.primaryColor
                            }
                        }

                        BackgroundItem {
                            width: parent.width
                            height: Theme.itemSizeExtraSmall
                            visible: !chatPage.isSecretChat
                            onClicked: chatPage.scheduleMessage()
                            Label {
                                font.pixelSize: TextSize.medium
                                anchors.centerIn: parent
                                text: qsTr("Schedule message...")
                                color: parent.highlighted ? Theme.highlightColor : Theme.primaryColor
                            }
                        }

                        BackgroundItem {
                            width: parent.width
                            height: Theme.itemSizeExtraSmall
                            visible: chatPage.canSendWhenOnline
                            onClicked: chatPage.sendMessageWhenOnline()
                            Label {
                                font.pixelSize: TextSize.medium
                                anchors.centerIn: parent
                                text: qsTr("Send when online")
                                color: parent.highlighted ? Theme.highlightColor : Theme.primaryColor
                            }
                        }
                    }
                }
            }
        }


    }


    Loader {
        id: selectedMessagesActions
        asynchronous: true
        anchors.bottom: parent.bottom
        readonly property bool isNeeded: chatPage.isSelecting
        active: height > 0
        width: parent.width
        height: isNeeded ? Theme.itemSizeMedium : 0
        Behavior on height { SmoothedAnimation { duration: 200 } }
        sourceComponent: Component {
            Item {
                clip: true

                IconButton {
                    anchors {
                        left: parent.left
                        leftMargin: Theme.horizontalPageMargin
                        verticalCenter: parent.verticalCenter
                    }
                    icon.source: "image://theme/icon-m-cancel"
                    onClicked: {
                        chatPage.selectedMessages = [];
                    }
                }

                Row {
                    spacing: Theme.paddingSmall
                    anchors {
                        right: parent.right
                        rightMargin: Theme.horizontalPageMargin
                        verticalCenter: parent.verticalCenter
                    }

                    IconButton {
                        icon.source: "../../images/icon-m-copy.svg"
                        icon.sourceSize: Qt.size(Theme.iconSizeMedium, Theme.iconSizeMedium)
                        onClicked: {
                            Clipboard.text = Functions.getMessagesArrayText(chatPage.selectedMessages);
                            appNotification.show(qsTr("%Ln messages have been copied", "", selectedMessages.length));
                            chatPage.selectedMessages = [];
                        }
                    }

                    IconButton {
                        // Hidden only once a selected message is known not to be forwardable,
                        // so a pending properties request never hides the button.
                        visible: !chatPage.isSecretChat && selectedMessages.every(function(message){
                            var properties = chatPage.selectedMessageProperties[message.id];
                            return !properties || properties.can_be_forwarded !== false
                        })
                        icon.sourceSize: Qt.size(Theme.iconSizeMedium, Theme.iconSizeMedium)
                        icon.source: "image://theme/icon-m-forward"
                        onClicked: {
                            startForwardingMessages(chatPage.selectedMessages);
                        }

                    }
                    IconButton {
                        icon.source: "image://theme/icon-m-delete"
                        // Deleting is destructive, so this one waits for confirmation
                        // rather than assuming it is allowed.
                        visible: chatInformation.id === chatPage.myUserId || selectedMessages.every(function(message){
                            var properties = chatPage.selectedMessageProperties[message.id];
                            return !!(properties && properties.can_be_deleted_for_all_users)
                        })
                        icon.sourceSize: Qt.size(Theme.iconSizeMedium, Theme.iconSizeMedium)
                        onClicked: {
                            var ids = Functions.getMessagesArrayIds(selectedMessages);
                            var chatId = chatInformation.id
                            var wrapper = tdLibWrapper;
                            Remorse.popupAction(chatPage, qsTr("%Ln Messages deleted", "", ids.length), function() {
                                wrapper.deleteMessages(chatId, ids);
                            });
                            chatPage.selectedMessages = [];
                        }
                    }
                }
            }
        }
    }

    Timer {
        id: doubleTapHintTimer
        running: true
        triggeredOnStart: false
        repeat: false
        interval: 6000
        onTriggered: {
            tapHint.visible = false;
            tapHintLabel.visible = false;
        }
    }

    TapInteractionHint {
        id: tapHint
        loops: Animation.Infinite
        taps: 2
        anchors.centerIn: parent
        visible: false
    }

    InteractionHintLabel {
        id: tapHintLabel
        anchors.bottom: parent.bottom
        text: qsTr("Double-tap on a message to choose a reaction")
        visible: false
    }

    Component {
        id: deleteChatConfirmationDialog
        Dialog {
            id: deleteChatDialog
            allowedOrientations: Orientation.All
            DialogHeader {
                id: deleteChatDialogHeader
                acceptText: qsTr("Delete Chat")
            }
            Label {
                font.pixelSize: TextSize.medium
                anchors {
                    top: deleteChatDialogHeader.bottom
                    left: parent.left
                    right: parent.right
                    margins: Theme.horizontalPageMargin
                }
                wrapMode: Text.Wrap
                color: Theme.highlightColor
                text: qsTr("Are you sure that you want to delete this chat? This action can't be undone and you lose the entire conversation forever!")
            }
        }
    }
}
