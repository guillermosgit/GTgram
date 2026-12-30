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

.pragma library
.import "debug.js" as Debug
.import "adfilter.js" as AdFilter
.import Sailfish.Silica 1.0 as Silica

var tdLibWrapper;
var appNotification;
var pageStack;
var joinChatDialogUrl;
var openLinkDialogUrl;
var appSettings;
var customEmojiManager;
function setGlobals(globals) {
    tdLibWrapper = globals.tdLibWrapper;
    appNotification = globals.appNotification;
    pageStack = globals.pageStack;
    joinChatDialogUrl = globals.joinChatDialogUrl;
    appSettings = globals.appSettings;
    openLinkDialogUrl = globals.openLinkDialogUrl;
    customEmojiManager = globals.customEmojiManager;
}

// The page at the bottom of the page stack, i.e. the chat list. Don't look for
// page._depth === 0 instead: that is a private property of Silica which is always
// -1 in current Sailfish OS versions, so nothing is found. pop() copes with that,
// but replaceAbove(null, ...) also removes the chat list, with no way back to it.
function getFirstPage() {
    var firstPage = null;
    pageStack.find(function(page) {
        firstPage = page;
        return false;
    });
    return firstPage;
}

// A link's URL ends up inside a double-quoted href attribute of the message's
// styled text. A quote in it would end the attribute early and let the rest
// of the URL be read as markup, so percent-encode it as URLs do anyway.
function escapeHref(url) {
    return String(url).replace(/"/g, "%22");
}

// A text link shows other text than where it leads. Unless the text is the
// address itself, its href is marked so that handleLink shows the address
// and asks before opening it, as other Telegram apps do.
var HIDDEN_LINK_PREFIX = "hiddenlink:";
function normalizeLinkForComparison(link) {
    return String(link).trim().toLowerCase().replace(/^[a-z]+:\/\//, "").replace(/^www\./, "").replace(/\/+$/, "");
}
function textUrlHref(url, shownText) {
    if (normalizeLinkForComparison(url) === normalizeLinkForComparison(shownText)) {
        return escapeHref(url);
    }
    return HIDDEN_LINK_PREFIX + encodeURIComponent(url);
}

// Links to Telegram itself stay in the app, everything else leaves it
function isTelegramLink(link) {
    var tMePrefix = tdLibWrapper.getOptionString("t_me_url");
    var tMePrefixHttp = tMePrefix.replace('https', 'http');
    return link.indexOf(tMePrefix) === 0 || link.indexOf(tMePrefixHttp) === 0
            || link.indexOf("tg://") === 0;
}

// Shows where a link leads and opens it only once that is accepted
function confirmOpenLink(link) {
    if (isTelegramLink(link)) {
        return handleLink(link);
    }
    Debug.log("Asking before opening link: ", link);
    if (pageStack && openLinkDialogUrl) {
        pageStack.push(openLinkDialogUrl, { link: link });
    }
}

// Joining a chat can't be undone silently (the other members see it), so a
// tapped invite link - or one another app opens - asks first.
function confirmJoinChat(inviteLink) {
    Debug.log("Asking before joining chat: ", inviteLink);
    if (pageStack && joinChatDialogUrl) {
        pageStack.push(joinChatDialogUrl, { inviteLink: inviteLink });
    }
}
function formatUnreadCount(value) {
    if(value < 1000) {
        return value;
    } else if(value > 9000) {
        return '9k+';
    }
    return ''+Math.floor(value / 1000)+'k'+((value % 1000)>0 ? '+' : '');
}

function getUserName(userInformation) {
    return ((userInformation.first_name || "") + " " + (userInformation.last_name || "")).trim();
}

// Channel posts (and posts forwarded from channels) shown without their
// trailing ad footer when Settings > Behavior > "Hide ad footers" is on.
// Display only: the message itself is not changed.
function isChannelContent(message) {
    if (!message || message['@type'] === "sponsoredMessage") {
        return false;
    }
    if (message.is_channel_post) {
        return true;
    }
    return !!(message.forward_info && message.forward_info.origin
              && message.forward_info.origin['@type'] === "messageOriginChannel");
}

function adFreeText(message, formattedText, allowEmpty) {
    if (!formattedText || !appSettings || !appSettings.stripChannelAds || !isChannelContent(message)) {
        return formattedText;
    }
    return AdFilter.stripAdFooter(formattedText, appSettings.adFilterKeywords, allowEmpty);
}

// Chat list preview of a channel's last text message without its ad footer.
// previewText is the model's plain text; it is only replaced when it still
// belongs to the given message (the model can update one before the other).
// The model has already hidden spoilers, so they are hidden here as well.
function adFreePreview(message, previewText) {
    if (!message || !message.content || message.content['@type'] !== 'messageText'
            || maskSpoilers(message.content.text).text !== previewText) {
        return previewText;
    }
    var text = adFreeText(message, message.content.text, false);
    if (text === message.content.text) {
        return previewText;
    }
    return text.adOnly ? qsTr("Ad hidden") : maskSpoilers(text).text;
}

// Spoilers the user tapped on stay visible until the app is closed
var revealedSpoilers = {};
var SPOILER_LINK = "spoiler:";

function getSpoilerKey(message) {
    return message.chat_id + "/" + message.id;
}

function isSpoilerRevealed(message) {
    return !!revealedSpoilers[getSpoilerKey(message)];
}

function revealSpoilers(message) {
    revealedSpoilers[getSpoilerKey(message)] = true;
}

// Photos, videos and animations can be hidden as well
function isMediaSpoilerHidden(message) {
    return !!(message && message.content && message.content.has_spoiler) && !isSpoilerRevealed(message);
}

// Returns the formattedText with its spoilers made unreadable. The length of
// the text stays the same, so the other entities still fit.
function maskSpoilers(formattedText) {
    if (!formattedText || !formattedText.entities) {
        return formattedText;
    }
    var spoilers = formattedText.entities.filter(function(entity) {
        return entity.type['@type'] === "textEntityTypeSpoiler";
    });
    if (spoilers.length === 0) {
        return formattedText;
    }
    var text = formattedText.text;
    spoilers.forEach(function(spoiler) {
        var end = spoiler.offset + spoiler.length;
        text = text.substring(0, spoiler.offset)
                + text.substring(spoiler.offset, end).replace(/\S/g, "\u2592")
                + text.substring(end);
    });
    // Links and pictures would give the hidden text away, or get in the way of
    // the link that reveals it. Plain formatting can stay.
    var harmlessTypes = ["textEntityTypeBold", "textEntityTypeItalic", "textEntityTypeUnderline",
                         "textEntityTypeStrikethrough", "textEntityTypeBlockQuote", "textEntityTypeExpandableBlockQuote"];
    var entities = formattedText.entities.filter(function(entity) {
        return harmlessTypes.indexOf(entity.type['@type']) !== -1 || !spoilers.some(function(spoiler) {
            return entity.offset < spoiler.offset + spoiler.length && spoiler.offset < entity.offset + entity.length;
        });
    });
    spoilers.forEach(function(spoiler) {
        entities.push({ '@type': "textEntity", offset: spoiler.offset, length: spoiler.length, type: { '@type': "hiddenSpoiler" } });
    });
    return { '@type': "formattedText", text: text, entities: entities };
}

function getCustomEmojiImage(customEmojiId) {
    var source = customEmojiManager ? customEmojiManager.getSource(customEmojiId, Silica.Theme.primaryColor) : "";
    // emojify() fills in the size
    return source ? "<img src=\"" + source + "\" align=\"middle\" width=\"\ufdd0\" height=\"\ufdd0\"/>" : "";
}

function hasCustomEmoji(formattedText) {
    return !!formattedText && !!formattedText.entities && formattedText.entities.some(function(entity) {
        return entity.type['@type'] === "textEntityTypeCustomEmoji";
    });
}

// Reactions are identified by their emoji, custom ones by "customEmoji:<id>"
var CUSTOM_EMOJI_PREFIX = "customEmoji:";

function getReactionKey(reaction) {
    if (reaction.reaction) {
        return reaction.reaction;
    }
    if (reaction.type && reaction.type.custom_emoji_id) {
        return CUSTOM_EMOJI_PREFIX + reaction.type.custom_emoji_id;
    }
    return (reaction.type && reaction.type.emoji) ? reaction.type.emoji : "";
}

function getCustomEmojiId(reactionKey) {
    return reactionKey.indexOf(CUSTOM_EMOJI_PREFIX) === 0 ? reactionKey.substring(CUSTOM_EMOJI_PREFIX.length) : "";
}

// The reactions to choose from, with the custom emoji other people already
// used on the message in front. Only Premium users can add those.
function addCustomReactions(availableReactions, messageReactions) {
    var isPremium = !!tdLibWrapper.getUserInformation().is_premium;
    var customReactions = [];
    for (var i = 0; i < messageReactions.length; i++) {
        var key = getReactionKey(messageReactions[i]);
        if (getCustomEmojiId(key) && (isPremium || messageReactions[i].is_chosen)) {
            customReactions.push(key);
        }
    }
    return customReactions.length > 0 ? customReactions.concat(availableReactions) : availableReactions;
}

// Text for what others are doing in a chat right now, e.g. "Ann is typing...".
// chatActions comes from tdLibWrapper, with the latest one at the end.
function getChatActionsText(chatActions, showSender) {
    if (!chatActions || chatActions.length === 0) {
        return "";
    }
    if (showSender && chatActions.length > 1) {
        var allTyping = true;
        for (var i = 0; i < chatActions.length; i++) {
            allTyping = allTyping && chatActions[i].action_type === "chatActionTyping";
        }
        if (allTyping) {
            return chatActions.length === 2
                    ? qsTr("%1 and %2 are typing...").arg(getChatActionSenderName(chatActions[0])).arg(getChatActionSenderName(chatActions[1]))
                    : qsTr("Several people are typing...");
        }
    }

    var latestAction = chatActions[chatActions.length - 1];
    var senderName = showSender ? getChatActionSenderName(latestAction) : "";
    switch (latestAction.action_type) {
    case "chatActionRecordingVideo":
        return senderName ? qsTr("%1 is recording a video...").arg(senderName) : qsTr("recording a video...");
    case "chatActionRecordingVoiceNote":
        return senderName ? qsTr("%1 is recording a voice message...").arg(senderName) : qsTr("recording a voice message...");
    case "chatActionRecordingVideoNote":
        return senderName ? qsTr("%1 is recording a video message...").arg(senderName) : qsTr("recording a video message...");
    case "chatActionUploadingPhoto":
        return senderName ? qsTr("%1 is sending a picture...").arg(senderName) : qsTr("sending a picture...");
    case "chatActionUploadingVideo":
        return senderName ? qsTr("%1 is sending a video...").arg(senderName) : qsTr("sending a video...");
    case "chatActionUploadingVoiceNote":
        return senderName ? qsTr("%1 is sending a voice message...").arg(senderName) : qsTr("sending a voice message...");
    case "chatActionUploadingVideoNote":
        return senderName ? qsTr("%1 is sending a video message...").arg(senderName) : qsTr("sending a video message...");
    case "chatActionUploadingDocument":
        return senderName ? qsTr("%1 is sending a file...").arg(senderName) : qsTr("sending a file...");
    case "chatActionChoosingSticker":
        return senderName ? qsTr("%1 is choosing a sticker...").arg(senderName) : qsTr("choosing a sticker...");
    case "chatActionChoosingLocation":
        return senderName ? qsTr("%1 is choosing a location...").arg(senderName) : qsTr("choosing a location...");
    case "chatActionChoosingContact":
        return senderName ? qsTr("%1 is choosing a contact...").arg(senderName) : qsTr("choosing a contact...");
    case "chatActionStartPlayingGame":
        return senderName ? qsTr("%1 is playing a game...").arg(senderName) : qsTr("playing a game...");
    default:
        return senderName ? qsTr("%1 is typing...").arg(senderName) : qsTr("typing...");
    }
}

function getChatActionSenderName(chatAction) {
    var sender = chatAction.sender_id;
    if (sender["@type"] === "messageSenderChat") {
        // Anonymous group admins, or people writing as one of their channels
        return tdLibWrapper.getChat(String(sender.chat_id)).title || "";
    }
    var userInformation = tdLibWrapper.getUserInformation(String(sender.user_id));
    // The first name is enough, there is little space
    return userInformation.first_name || getUserName(userInformation);
}

function formatCallDuration(seconds) {
    var hours = Math.floor(seconds / 3600);
    var minutes = Math.floor(seconds / 60) % 60;
    var twoDigits = function(number) { return (number < 10 ? "0" : "") + number; };
    return (hours ? hours + ":" + twoDigits(minutes) : minutes) + ":" + twoDigits(seconds % 60);
}

// The same texts are in GTgramUtils::getCallText (chat list and notifications).
// The sender of the message is the one who called.
function getCallText(call, myself) {
    var text;
    switch (call.discard_reason ? call.discard_reason['@type'] : "") {
    case 'callDiscardReasonMissed':
        if (myself) {
            return call.is_video ? qsTr("Cancelled video call") : qsTr("Cancelled call");
        }
        return call.is_video ? qsTr("Missed video call") : qsTr("Missed call");
    case 'callDiscardReasonDeclined':
        return call.is_video ? qsTr("Declined video call") : qsTr("Declined call");
    default:
        if (myself) {
            text = call.is_video ? qsTr("Outgoing video call") : qsTr("Outgoing call");
        } else {
            text = call.is_video ? qsTr("Incoming video call") : qsTr("Incoming call");
        }
        return call.duration > 0 ? text + " (" + formatCallDuration(call.duration) + ")" : text;
    }
}

function getMessageText(message, simple, currentUserId, ignoreEntities) {

    var myself = false;
    if ( message['@type'] !== "sponsoredMessage" ) {
        myself = ( message.sender_id['@type'] === "messageSenderUser" && message.sender_id.user_id.toString() === currentUserId.toString() );
    }

    // Copying and editing (ignoreEntities) work on the real text: it is never
    // filtered, so editing a post can't drop its footer or its spoilers.
    var text = message.content.text;
    var caption = message.content.caption;
    if (!ignoreEntities) {
        text = adFreeText(message, text, false);
        caption = adFreeText(message, caption, true);
        if (!isSpoilerRevealed(message)) {
            text = maskSpoilers(text);
            caption = maskSpoilers(caption);
        }
    }

    switch(message.content['@type']) {
    case 'messageText':
        if (text.adOnly) {
            return simple ? qsTr("Ad hidden") : "<i>" + qsTr("Ad hidden") + "</i>";
        }
        if (simple) {
            return text.text;
        } else {
            return enhanceMessageText(text, ignoreEntities);
        }
    case 'messageSticker':
        return simple ? message.content.sticker.emoji : ""
    case 'messageAnimatedEmoji':
        // The sticker can be missing for custom emoji
        return (simple || !message.content.animated_emoji.sticker) ? (message.content.emoji || message.content.animated_emoji.sticker.emoji) : ""
    case 'messagePhoto':
        if (caption.text !== "") {
            return simple ? qsTr("Picture: %1").arg(caption.text) : enhanceMessageText(caption, ignoreEntities)
        } else {
            return simple ? (myself ? qsTr("sent a picture", "myself") : qsTr("sent a picture")) : "";
        }
    case 'messageVideo':
        if (caption.text !== "") {
            return simple ? qsTr("Video: %1").arg(caption.text) : enhanceMessageText(caption, ignoreEntities)
        } else {
            return simple ? (myself ? qsTr("sent a video", "myself") : qsTr("sent a video")) : "";
        }
    case 'messageVideoNote':
        return simple ? (myself ? qsTr("sent a video note", "myself") : qsTr("sent a video note")) : "";
    case 'messageAnimation':
        if (caption.text !== "") {
            return simple ? qsTr("Animation: %1").arg(caption.text) : enhanceMessageText(caption, ignoreEntities)
        } else {
            return simple ? (myself ? qsTr("sent an animation", "myself") : qsTr("sent an animation")) : "";
        }
    case 'messageAudio':
        if (caption.text !== "") {
            return simple ? qsTr("Audio: %1").arg(caption.text) : enhanceMessageText(caption, ignoreEntities)
        } else {
            return simple ? (myself ? qsTr("sent an audio", "myself") : qsTr("sent an audio")) : "";
        }
    case 'messageVoiceNote':
        if (caption.text !== "") {
            return simple ? qsTr("Voice Note: %1").arg(caption.text) : enhanceMessageText(caption, ignoreEntities)
        } else {
            return simple ? (myself ? qsTr("sent a voice note", "myself") : qsTr("sent a voice note")) : "";
        }
    case 'messageDocument':
        if (message.content.document.file_name !== "") {
            return simple ? qsTr("Document: %1").arg(message.content.document.file_name) : (caption.text !== "" ? enhanceMessageText(caption, ignoreEntities) : "").trim();
        } else {
            return simple ? (myself ? qsTr("sent a document", "myself") : qsTr("sent a document")) : "";
        }
    case 'messageLocation':
        return simple ? (myself ? qsTr("sent a location", "myself") : qsTr("sent a location")) : "";
    case 'messageLiveLocation':
        return simple ? (myself ? qsTr("shared a live location", "myself") : qsTr("shared a live location")) : "";
    case 'messageVenue':
        return simple ? (myself ? qsTr("sent a venue", "myself") : qsTr("sent a venue")) : ( "<b>" + message.content.venue.title + "</b>, " + message.content.venue.address );
    case 'messageContact':
        return simple ? (myself ? qsTr("shared a contact", "myself") : qsTr("shared a contact")) : "";
    case 'messageContactRegistered':
        return myself ? qsTr("have registered with Telegram") : qsTr("has registered with Telegram");
    case 'messageChatJoinByLink':
        return myself ? qsTr("joined this chat", "myself") : qsTr("joined this chat");
    case 'messageChatAddMembers':
        if (message.sender_id['@type'] === "messageSenderUser" && message.sender_id.user_id === message.content.member_user_ids[0]) {
            return myself ? qsTr("were added to this chat", "myself") : qsTr("was added to this chat");
        } else {
            var addedUserNames = "";
            for (var i = 0; i < message.content.member_user_ids.length; i++) {
                if (i > 0) {
                    addedUserNames += ", ";
                }
                addedUserNames += getUserName(tdLibWrapper.getUserInformation(message.content.member_user_ids[i]));
            }
            return myself ? qsTr("have added %1 to the chat", "myself").arg(addedUserNames) : qsTr("has added %1 to the chat").arg(addedUserNames);
        }
    case 'messageChatDeleteMember':
        if (message.sender_id['@type'] === "messageSenderUser" && message.sender_id.user_id === message.content.user_id) {
            return myself ? qsTr("left this chat", "myself") : qsTr("left this chat");
        } else {
            return myself ? qsTr("have removed %1 from the chat", "myself").arg(getUserName(tdLibWrapper.getUserInformation(message.content.user_id))) : qsTr("has removed %1 from the chat").arg(getUserName(tdLibWrapper.getUserInformation(message.content.user_id)));
        }
    case 'messageChatChangeTitle':
        return myself ? qsTr("changed the chat title to %1", "myself").arg(message.content.title) : qsTr("changed the chat title to %1").arg(message.content.title);
    case 'messagePoll':
        if (message.content.poll.type['@type'] === "pollTypeQuiz") {
            if (message.content.poll.is_anonymous) {
                return simple ? (myself ? qsTr("sent an anonymous quiz", "myself") : qsTr("sent an anonymous quiz")) : ("<b>" + qsTr("Anonymous Quiz") + "</b>");
            }
            return simple ? (myself ? qsTr("sent a quiz", "myself") : qsTr("sent a quiz")) : ("<b>" + qsTr("Quiz") + "</b>");
        }
        if (message.content.poll.is_anonymous) {
            return simple ? (myself ? qsTr("sent an anonymous poll", "myself") : qsTr("sent an anonymous poll")) : ("<b>" + qsTr("Anonymous Poll") + "</b>");
        }
        return simple ? (myself ? qsTr("sent a poll", "myself") : qsTr("sent a poll")) : ("<b>" + qsTr("Poll") + "</b>");
    case 'messageBasicGroupChatCreate':
    case 'messageSupergroupChatCreate':
        return myself ? qsTr("created this group", "myself") : qsTr("created this group");
    case 'messageChatChangePhoto':
        return myself ? qsTr("changed the chat photo", "myself") : qsTr("changed the chat photo");
    case 'messageChatDeletePhoto':
        return myself ? qsTr("deleted the chat photo", "myself") : qsTr("deleted the chat photo");
    case 'messageChatSetTtl':
    case 'messageChatSetMessageAutoDeleteTime':
        return myself ? qsTr("changed the secret chat TTL setting", "myself; TTL = Time To Live") : qsTr("changed the secret chat TTL setting", "TTL = Time To Live");
    case 'messageChatUpgradeFrom':
    case 'messageChatUpgradeTo':
        return myself ? qsTr("upgraded this group to a supergroup", "myself") : qsTr("upgraded this group to a supergroup");
    case 'messageCustomServiceAction':
        return text;
    case 'messagePinMessage':
        return myself ? qsTr("changed the pinned message", "myself") : qsTr("changed the pinned message");
    case 'messageExpiredPhoto':
        return myself ? qsTr("sent a self-destructing photo that is expired", "myself") : qsTr("sent a self-destructing photo that is expired");
    case 'messageExpiredVideo':
        return myself ? qsTr("sent a self-destructing video that is expired", "myself") : qsTr("sent a self-destructing video that is expired");
    case 'messageScreenshotTaken':
        return myself ? qsTr("created a screenshot in this chat", "myself") : qsTr("created a screenshot in this chat");
    case 'messageGame':
        return simple ? (myself ? qsTr("sent a game", "myself") : qsTr("sent a game")) : "";
    case 'messageGameScore':
        return myself ? qsTr("scored %Ln points", "myself", message.content.score) : qsTr("scored %Ln points", "myself", message.content.score);
    case 'messageForumTopicCreated':
        return myself ? qsTr("created the topic %1", "myself").arg(message.content.name) : qsTr("created the topic %1").arg(message.content.name);
    case 'messageForumTopicEdited':
        if (message.content.name) {
            return myself ? qsTr("renamed the topic to %1", "myself").arg(message.content.name) : qsTr("renamed the topic to %1").arg(message.content.name);
        }
        return myself ? qsTr("changed the topic icon", "myself") : qsTr("changed the topic icon");
    case 'messageForumTopicIsClosedToggled':
        if (message.content.is_closed) {
            return myself ? qsTr("closed the topic", "myself") : qsTr("closed the topic");
        }
        return myself ? qsTr("reopened the topic", "myself") : qsTr("reopened the topic");
    case 'messageForumTopicIsHiddenToggled':
        if (message.content.is_hidden) {
            return myself ? qsTr("hid the General topic", "myself") : qsTr("hid the General topic");
        }
        return myself ? qsTr("showed the General topic again", "myself") : qsTr("showed the General topic again");
    case 'messageCall':
        return getCallText(message.content, myself);
    case 'messageUnsupported':
        return myself ? qsTr("sent an unsupported message", "myself") : qsTr("sent an unsupported message");
    default:
        return myself ? qsTr("sent an unsupported message: %1", "myself; %1 is message type").arg(message.content['@type'].substring(7)) : qsTr("sent an unsupported message: %1", "%1 is message type").arg(message.content['@type'].substring(7));
    }
}

// The page to open a chat with: groups with topics start with the list of them
function getChatPage(chatInformation) {
    return tdLibWrapper.showsForumTopics(chatInformation) ? "ForumTopicsPage.qml" : "ChatPage.qml";
}

// The color is a number like 0x6FB9F0. "General" has none of its own.
function getForumTopicColor(topicInfo) {
    var color = topicInfo.is_general || !topicInfo.icon ? 0x8E8E93 : topicInfo.icon.color;
    return "#" + ("000000" + color.toString(16)).slice(-6);
}

function getDraftText(draftMessage) {
    if (!draftMessage) {
        return "";
    }
    // Newer TDLib versions have the text in "content", older ones in "input_message_text"
    var draftContent = draftMessage.content || draftMessage.input_message_text;
    return draftContent && draftContent.text && draftContent.text.text ? draftContent.text.text : "";
}

function getChatPartnerStatusText(statusType, was_online) {
    switch(statusType) {
    case "userStatusEmpty":
        return qsTr("was never online");
    case "userStatusLastMonth":
        return qsTr("last online: last month");
    case "userStatusLastWeek":
        return qsTr("last online: last week");
    case "userStatusOffline":
        return qsTr("last online: %1").arg(getDateTimeElapsed(was_online));
    case "userStatusOnline":
        return qsTr("online");
    case "userStatusRecently":
        return qsTr("was recently online");
    }
}

function getSecretChatStatus(secretChatDetails) {
    switch (secretChatDetails.state["@type"]) {
    case "secretChatStateClosed":
        return "<b>" + qsTr("Closed!") + "</b>";
    case "secretChatStatePending":
        return qsTr("Pending acknowledgement");
    case "secretChatStateReady":
        return "";
    }
}

function getChatMemberStatusText(statusType) {
    switch(statusType) {
    case "chatMemberStatusAdministrator":
        return qsTr("Admin", "channel user role");
    case "chatMemberStatusBanned":
        return qsTr("Banned", "channel user role");
    case "chatMemberStatusCreator":
        return qsTr("Creator", "channel user role");
    case "chatMemberStatusRestricted":
        return qsTr("Restricted", "channel user role");
    case "chatMemberStatusLeft":
    case "chatMemberStatusMember":
        return ""
    }
    return statusType || "";
}

function getShortenedCount(count) {
    if (count >= 1000000) {
        return qsTr("%1M").arg((count / 1000000).toLocaleString(Qt.locale(), 'f', 0));
    } else if (count >= 1000 ) {
        return qsTr("%1K").arg((count / 1000).toLocaleString(Qt.locale(), 'f', 0));
    } else {
        return count;
    }
}

function getDateTimeElapsed(timestamp) {
    return Silica.Format.formatDate(new Date(timestamp * 1000), Silica.Formatter.DurationElapsed);
}

function getDateTimeTranslated(timestamp) {
    return new Date(timestamp * 1000).toLocaleString();
}

function getDateTimeTimepoint(timestamp) {
    return Silica.Format.formatDate(new Date(timestamp * 1000), Silica.Formatter.TimepointRelative);
}

// TDLib renamed webPage to linkPreview: a text message carries "link_preview" instead of
// "web_page", and the image moved into the type union (article, photo, embedded video player
// for a YouTube link, and so on). Both shapes are accepted here.
function getLinkPreview(messageContent) {
    if (!messageContent) {
        return null;
    }
    return messageContent.link_preview || messageContent.web_page || null;
}

function getLinkPreviewPhoto(linkPreview) {
    if (!linkPreview) {
        return null;
    }
    if (linkPreview.photo && linkPreview.photo.sizes) {
        return linkPreview.photo;
    }
    var type = linkPreview.type;
    for (var key in type) {
        var value = type[key];
        if (value && typeof value === "object" && value.sizes) {
            return value;
        }
    }
    return null;
}

// The file to download for the preview image: a photo size where there is one, otherwise the
// thumbnail of whatever the link points at
function getLinkPreviewImageFile(linkPreview, preferredWidth) {
    var photo = getLinkPreviewPhoto(linkPreview);
    if (photo) {
        var file = null;
        for (var i = 0; i < photo.sizes.length; i++) {
            file = photo.sizes[i].photo;
            if (photo.sizes[i].width >= preferredWidth) {
                break;
            }
        }
        return file;
    }
    var type = linkPreview ? linkPreview.type : null;
    for (var key in type) {
        var value = type[key];
        if (value && typeof value === "object") {
            if (value.thumbnail && value.thumbnail.file) {
                return value.thumbnail.file;
            }
            if (value.file && value.width) {
                return value.file;
            }
        }
    }
    return null;
}

function getScheduledDateText(timestamp) {
    var date = new Date(timestamp * 1000);
    return Silica.Format.formatDate(date, Silica.Formatter.DateMedium) + ", " + Silica.Format.formatDate(date, Silica.Formatter.TimeValue);
}

function handleHtmlEntity(messageText, messageInsertions, originalString, replacementString) {
    var nextIndex = -1;
    while ((nextIndex = messageText.indexOf(originalString, nextIndex + 1)) > -1) {
        messageInsertions.push({ offset: nextIndex, insertionString: replacementString, removeLength: originalString.length });
    }
}

var rawNewLineRegExp = /\r?\n/g;
var ampRegExp = /&/g;
var ltRegExp = /</g;
var gtRegExp = />/g;

function enhanceHtmlEntities(simpleText) {
    return simpleText.replace(ampRegExp, "&amp;").replace(ltRegExp, "&lt;").replace(gtRegExp, "&gt;");//.replace(rawNewLineRegExp, "<br>");
}

function messageInsertionSorter(a, b) {
    if ((b.offset + b.removeLength) > (a.offset + a.removeLength)) {
        return 1;
    }
    if ((b.offset + b.removeLength) < (a.offset + a.removeLength)) {
        return -1;
    }
    return b.offset - a.offset;
}

// Styled text has no block quotes, so mark each line of it with a bar
function insertQuote(messageText, entity, messageInsertions) {
    var end = entity.offset + entity.length;
    var bar = "<font color=\"" + Silica.Theme.highlightColor + "\">\u258e</font>";
    var startsLine = entity.offset === 0 || messageText.charAt(entity.offset - 1) === "\n";
    var endsLine = end >= messageText.length || messageText.charAt(end) === "\n" || messageText.charAt(end - 1) === "\n";
    messageInsertions.push({ offset: entity.offset, insertionString: (startsLine ? "" : "<br>") + bar, removeLength: 0 });
    for (var i = messageText.indexOf("\n", entity.offset); i !== -1 && i < end - 1; i = messageText.indexOf("\n", i + 1)) {
        messageInsertions.push({ offset: i + 1, insertionString: bar, removeLength: 0 });
    }
    messageInsertions.push({ offset: end, insertionString: endsLine ? "" : "<br>", removeLength: 0 });
}

function enhanceMessageText(formattedText, ignoreEntities) {

    var messageInsertions = [];
    var messageText = formattedText.text;
    var entity;
    if (ignoreEntities) {
        return messageText;
    }
    if(formattedText.entities.length === 0) {
        return messageText.replace(ampRegExp, "&amp;").replace(ltRegExp, "&lt;").replace(gtRegExp, "&gt;").replace(rawNewLineRegExp, "<br>");
    }

    for (var i = 0; i < formattedText.entities.length; i++) {
        entity = formattedText.entities[i];
        if (entity['@type'] !== "textEntity") {
            continue;
        }
        switch(entity.type['@type']) {
            case "textEntityTypeBold":
                messageInsertions.push(
                    { offset: entity.offset, insertionString: "<b>", removeLength: 0 },
                    { offset: (entity.offset + entity.length), insertionString: "</b>", removeLength: 0 }
                );
            break;
            case "textEntityTypeUrl":
                messageInsertions.push(
                    { offset: entity.offset, insertionString: "<a href=\"" + escapeHref(messageText.substring(entity.offset, ( entity.offset + entity.length ))) + "\">", removeLength: 0 },
                    { offset: (entity.offset + entity.length), insertionString: "</a>", removeLength: 0 }
                );
            break;
            case "textEntityTypeCode":
                messageInsertions.push(
                    { offset: entity.offset, insertionString: "<pre>", removeLength: 0 },
                    { offset: (entity.offset + entity.length), insertionString: "</pre>", removeLength: 0 }
                );
            break;
            case "textEntityTypeEmailAddress":
                messageInsertions.push(
                    { offset: entity.offset, insertionString: "<a href=\"mailto:" + messageText.substring(entity.offset, ( entity.offset + entity.length )) + "\">", removeLength: 0 },
                    { offset: (entity.offset + entity.length), insertionString: "</a>", removeLength: 0 }
                );
            break;
            case "textEntityTypeItalic":
                messageInsertions.push(
                    { offset: entity.offset, insertionString: "<i>", removeLength: 0 },
                    { offset: (entity.offset + entity.length), insertionString: "</i>", removeLength: 0 }
                );
            break;
            case "textEntityTypeStrikethrough":
                messageInsertions.push(
                    { offset: entity.offset, insertionString: "<s>", removeLength: 0 },
                    { offset: (entity.offset + entity.length), insertionString: "</s>", removeLength: 0 }
                );
            break;
            case "textEntityTypeMention":
                messageInsertions.push(
                    { offset: entity.offset, insertionString: "<a href=\"user://" + messageText.substring(entity.offset, ( entity.offset + entity.length )) + "\">", removeLength: 0 },
                    { offset: (entity.offset + entity.length), insertionString: "</a>", removeLength: 0 }
                );
            break;
            case "textEntityTypeMentionName":
                messageInsertions.push(
                    { offset: entity.offset, insertionString: "<a href=\"userId://" + entity.type.user_id + "\">", removeLength: 0 },
                    { offset: (entity.offset + entity.length), insertionString: "</a>", removeLength: 0 }
                );
            break;
            case "textEntityTypePhoneNumber":
                messageInsertions.push(
                    { offset: entity.offset, insertionString: "<a href=\"tel:" + messageText.substring(entity.offset, ( entity.offset + entity.length )) + "\">", removeLength: 0 },
                    { offset: (entity.offset + entity.length), insertionString: "</a>", removeLength: 0 }
                );
            break;
            case "textEntityTypePre":
                messageInsertions.push(
                    { offset: entity.offset, insertionString: "<pre>", removeLength: 0 },
                    { offset: (entity.offset + entity.length), insertionString: "</pre>", removeLength: 0 }
                );
            break;
            case "textEntityTypePreCode":
                messageInsertions.push(
                    { offset: entity.offset, insertionString: "<pre>", removeLength: 0 },
                    { offset: (entity.offset + entity.length), insertionString: "</pre>", removeLength: 0 }
                );
            break;
            case "textEntityTypeTextUrl":
                messageInsertions.push(
                    { offset: entity.offset, insertionString: "<a href=\"" + textUrlHref(entity.type.url, messageText.substring(entity.offset, ( entity.offset + entity.length ))) + "\">", removeLength: 0 },
                    { offset: (entity.offset + entity.length), insertionString: "</a>", removeLength: 0 }
                );
            break;
            case "textEntityTypeUnderline":
                messageInsertions.push(
                    { offset: entity.offset, insertionString: "<u>", removeLength: 0 },
                    { offset: (entity.offset + entity.length), insertionString: "</u>", removeLength: 0 }
                );
            break;
            case "textEntityTypeCustomEmoji":
                var customEmoji = getCustomEmojiImage(entity.type.custom_emoji_id);
                if (customEmoji) { // Otherwise its standard emoji stays
                    messageInsertions.push({ offset: entity.offset, insertionString: customEmoji, removeLength: entity.length });
                }
            break;
            case "hiddenSpoiler":
                messageInsertions.push(
                    { offset: entity.offset, insertionString: "<a href=\"" + SPOILER_LINK + "\">", removeLength: 0 },
                    { offset: (entity.offset + entity.length), insertionString: "</a>", removeLength: 0 }
                );
            break;
            case "textEntityTypeBlockQuote":
            case "textEntityTypeExpandableBlockQuote":
                insertQuote(messageText, entity, messageInsertions);
            break;
            case "textEntityTypeBotCommand":
                var command = messageText.substring(entity.offset, entity.offset + entity.length);
                messageInsertions.push(
                    { offset: entity.offset, insertionString: "<a href=\"botCommand://" + command + "\">", removeLength: 0 },
                    { offset: (entity.offset + entity.length), insertionString: "</a>", removeLength: 0 }
                );
            break;
        }
    }

    if(messageInsertions.length === 0) {
        return messageText.replace(ampRegExp, "&amp;").replace(ltRegExp, "&lt;").replace(gtRegExp, "&gt;").replace(rawNewLineRegExp, "<br>");
    }

    handleHtmlEntity(messageText, messageInsertions, "&", "&amp;");
    handleHtmlEntity(messageText, messageInsertions, "<", "&lt;");
    handleHtmlEntity(messageText, messageInsertions, ">", "&gt;");
    messageInsertions.sort(messageInsertionSorter);

    for (var z = 0; z < messageInsertions.length; z++) {
        messageText = messageText.substring(0, messageInsertions[z].offset)
         + messageInsertions[z].insertionString
         + messageText.substring(messageInsertions[z].offset + messageInsertions[z].removeLength);
    }

    messageText = messageText.replace(rawNewLineRegExp, "<br>");

    return messageText;
}

function handleTMeLink(link, usedPrefix) {
    var plusIndex = link.indexOf("/+");
    if (link.indexOf("joinchat") !== -1) {
        confirmJoinChat(link);
    } else if (plusIndex !== -1 && !/^\d+$/.test(link.substring(plusIndex + 2))) {
        // t.me/+<hash> is an invite link, which TDLib takes as it is
        confirmJoinChat(link);
    } else if (plusIndex !== -1) {
        // t.me/+<phone number>: try to parse the Telegram page...
        tdLibWrapper.getPageSource(link);
    } else {
        Debug.log("Search public chat: ", link.substring(usedPrefix.length));
        tdLibWrapper.searchPublicChat(link.substring(usedPrefix.length), true);
        // Check responses for updateBasicGroup or updateSupergroup
        // Fire createBasicGroupChat or createSupergroupChat
        // Do the necessary stuff to open the chat
        // Fail with nice error message if chat can't be found
    }
}

function handleLink(link) {
    if (link === SPOILER_LINK) {
        return; // Only the view that shows the message can reveal it
    }

    var tMePrefix = tdLibWrapper.getOptionString("t_me_url");
    var tMePrefixHttp = tMePrefix.replace('https', 'http');

    if (link.indexOf(HIDDEN_LINK_PREFIX) === 0) {
        return confirmOpenLink(decodeURIComponent(link.substring(HIDDEN_LINK_PREFIX.length)));
    }

    // Checking if we have a direct message link...
    Debug.log("URL open requested: " + link);
    // t.me/joinchat/<hash> has a slash too, but it is an invite link
    var isJoinChatLink = link.indexOf(tMePrefix + "joinchat/") === 0 || link.indexOf(tMePrefixHttp + "joinchat/") === 0;
    if ( (!isJoinChatLink && link.indexOf(tMePrefix) === 0 && link.substring(tMePrefix.length).indexOf("/") > 0) ||
         (!isJoinChatLink && link.indexOf(tMePrefixHttp) === 0 && link.substring(tMePrefixHttp.length).indexOf("/") > 0) ||
          link.indexOf("tg://privatepost") === 0 ||
          ( link.indexOf("tg://resolve") === 0 && link.indexOf("post") > 0 ) ) {
        Debug.log("Using message link info for: " + link);
        tdLibWrapper.getMessageLinkInfo(link, "openDirectly");
        return;
    }

    Debug.log("Trying to parse link ourselves: " + link);
    if (link.indexOf("user://") === 0) {
        var userName = link.substring(8);
        var userInformation = tdLibWrapper.getUserInformationByName(userName);
        if (typeof userInformation.id === "undefined") {
            appNotification.show(qsTr("Unable to find user %1").arg(userName));
        } else {
            tdLibWrapper.createPrivateChat(userInformation.id, "openDirectly");
        }
    } else if (link.indexOf("userId://") === 0) {
        tdLibWrapper.createPrivateChat(link.substring(9), "openDirectly");
    } else if (link.indexOf("tg://") === 0) {
        Debug.log("Special TG link: ", link);
        if (link.indexOf("tg://join?invite=") === 0) {
            confirmJoinChat(tMePrefix + "joinchat/" + link.substring(17));
        } else if (link.indexOf("tg://resolve?domain=") === 0) {
            tdLibWrapper.searchPublicChat(link.substring(20), true);
        }
    } else if (link.indexOf("botCommand://") === 0) { // this gets returned to send on ChatPage
        return link.substring(13);
    } else {
        if (link.indexOf(tMePrefix) === 0) {
            handleTMeLink(link, tMePrefix);
        } else if (link.indexOf(tMePrefixHttp) === 0) {
            handleTMeLink(link, tMePrefixHttp);
        } else {
            Debug.log("Trying to open URL externally: " + link)
            if (/^\s*file:/i.test(link)) {
                // Message links must not open files on the device
                Debug.log("Refusing to open local file link: " + link);
                return;
            }
            if (link.indexOf("://") === -1) {
                Qt.openUrlExternally("https://" + link)
            } else {
                Qt.openUrlExternally(link);
            }
        }
    }
}

function getVideoHeight(videoWidth, videoData) {
    if (typeof videoData !== "undefined") {
        if (videoData.height === 0) {
            return videoWidth;
        } else {
            var aspectRatio = videoData.height / videoData.width;
            return Math.round(videoWidth * aspectRatio);
        }
    } else {
        return 1;
    }
}

function replaceUrlsWithLinks(string) {
    return string.replace(/((\w+):\/\/[\w?=&.\/-;#~%-]+(?![\w\s?&.\/;#~%"=-]*>))/g, "<a href=\"$1\">$1</a>");
}

function sortMessagesArrayByDate(messages) {
    messages.sort(function(a, b) {
      return a.date - b.date;
    });
}

function getMessagesArrayIds(messages) {
    sortMessagesArrayByDate(messages);
    return messages.map(function(message){return message.id.toString()});
}

function getMessagesArrayText(messages) {
    sortMessagesArrayByDate(messages);
    var lastSenderName = "";
    var lines = [];
    for(var i = 0; i < messages.length; i += 1) {
        var senderName = messages[i].sender_id.chat_id
            ? tdLibWrapper.getChat(messages[i].sender_id.chat_id).title || ""
            : getUserName(tdLibWrapper.getUserInformation(messages[i].sender_id.user_id));
        if(senderName !== lastSenderName) {
            lines.push(senderName);
        }
        lastSenderName = senderName;
        lines.push(getMessageText(messages[i], true, tdLibWrapper.getUserInformation().id, true));
        lines.push("");
    }
    return lines.join("\n");
}

function handleErrorMessage(code, message) {
    if (code === 404 || (code === 400 && message === "USERNAME_INVALID")) {
        // Silently ignore
        // - 404 Not Found messages (occur sometimes, without clear context...)
        // - searchPublicChat messages for "invalid" inline queries
        return;
    }
    if (message === "USER_ALREADY_PARTICIPANT") {
        appNotification.show(qsTr("You are already a member of this chat."));
    } else {
        appNotification.show(message);
    }
}

function getMessagesNeededForwardPermissions(messages) {
    var neededPermissions = ["can_send_basic_messages"]

    var mediaMessageTypes = ["messageAudio", "messageDocument", "messagePhoto", "messageVideo", "messageVideoNote", "messageVoiceNote"]
    var otherMessageTypes = ["messageAnimation", "messageGame", "messageSticker"]
    for(var i = 0; i < messages.length && neededPermissions.length < 3; i += 1) {
        var type = messages[i]["content"]["@type"]
        var permission = ""
        if(type === "messageText") {
            continue
        } else if(type === "messagePoll") {
            permission = "can_send_polls"
        } else if(mediaMessageTypes.indexOf(type) > -1) {
            permission = "can_send_media_messages"
        } else if(otherMessageTypes.indexOf(type) > -1) {
            permission = "can_send_other_messages"
        }

        if(permission !== "" && neededPermissions.indexOf(permission) === -1) {
            neededPermissions.push(permission)
        }
    }
    return neededPermissions
}

function isWidescreen(appWindow) {
    return (appWindow.deviceOrientation & Silica.Orientation.LandscapeMask) || Silica.Screen.sizeCategory === Silica.Screen.Large || Silica.Screen.sizeCategory === Silica.Screen.ExtraLarge
}

// TDLib >= 1.8.6x sends poll questions/options as formattedText; older versions sent plain strings
function pollText(value) {
    return (value && typeof value === "object") ? (value.text || "") : (value || "");
}

function isPollOptionCorrect(poll, index) {
    if (poll.type.correct_option_ids) {
        return poll.type.correct_option_ids.indexOf(index) !== -1;
    }
    return poll.type.correct_option_id === index;
}

// Chat id to hand the full screen media viewer so it can swipe on through the chat's other
// photos and videos, or 0 where that makes no sense: scheduled messages aren't in the chat
// history yet, and messages still being sent only have a temporary id
function mediaBrowseChatId(message) {
    if (!message || !message.chat_id || message.scheduling_state || message.sending_state) {
        return 0;
    }
    return message.chat_id;
}
