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
import "../js/debug.js" as Debug
import "../js/translation.js" as Translation

// Translations of the messages of one chat. They are kept here rather than in the
// message items, because those are destroyed as soon as they are scrolled away.
Item {
    id: messageTranslator

    property var chatId
    property string targetLanguage
    // Translate received messages as they are shown, instead of only on request
    property bool translateAll: false

    // Without an id, the translations of all messages may have changed
    signal translationChanged(string changedMessageId)

    // By message id: { source, language, text, unchanged, failed, requestId, manual, shown }
    // "shown" is only set if the user has chosen between translation and original.
    property var entries: ({})
    // Messages waiting to be translated automatically, latest last
    property var queue: []
    // Message ids by id of the running request
    property var requests: ({})
    property int automaticRequestCount: 0
    property bool automaticFailureShown: false

    readonly property int maxAutomaticRequests: 3
    readonly property int maxQueueLength: 50

    visible: false

    function canTranslate(message) {
        return enabled && !!message && message["@type"] === "message"
                && !message.sending_state && !message.scheduling_state
                && !!Translation.getTranslatableText(message);
    }

    // The entry of a message, unless it belongs to an earlier text or another language
    function getEntry(message) {
        var entry = message ? entries[String(message.id)] : undefined;
        var source = entry ? Translation.getTranslatableText(message) : null;
        return source && entry.source === source.text && entry.language === targetLanguage ? entry : null;
    }

    function isShown(message, entry) {
        return entry.shown !== undefined ? entry.shown : (translateAll && !message.is_outgoing);
    }

    function isTranslating(message) {
        var entry = getEntry(message);
        return !!entry && !!entry.manual && !!entry.requestId;
    }

    function getShownTranslation(message) {
        var entry = getEntry(message);
        return entry && entry.text && !entry.unchanged && isShown(message, entry) ? entry.text : null;
    }

    // Called for every message that is shown or changes
    function translateIfNeeded(message) {
        if (!canTranslate(message) || getEntry(message)) {
            return;
        }
        var outdatedEntry = entries[String(message.id)];
        if (outdatedEntry && outdatedEntry.shown) {
            // The user wanted this one translated, but it was edited or the language has changed
            request(message, true);
        } else if (translateAll && !message.is_outgoing && !(outdatedEntry && outdatedEntry.shown === false)) {
            enqueue(message);
        }
    }

    function toggleTranslation(message) {
        if (!canTranslate(message)) {
            return;
        }
        var entry = getEntry(message);
        if (entry && entry.text && !entry.unchanged) {
            entry.shown = !isShown(message, entry);
            translationChanged(String(message.id));
        } else if (entry && entry.unchanged) {
            showUnchanged();
        } else if (!isTranslating(message)) {
            request(message, true);
            translationChanged(String(message.id));
        }
    }

    function showUnchanged() {
        appNotification.show(qsTr("This message is already in %1").arg(Translation.getLanguageName(targetLanguage)));
    }

    function enqueue(message) {
        for (var i = 0; i < queue.length; i++) {
            if (String(queue[i].id) === String(message.id)) {
                queue.splice(i, 1);
                break;
            }
        }
        queue.push(message);
        if (queue.length > maxQueueLength) {
            // Long scrolled past. It is queued again if it gets back into view.
            queue.shift();
        }
        // Not right away: a list that is just loading creates many items at once
        queueTimer.start();
    }

    function processQueue() {
        while (translateAll && !pauseTimer.running && queue.length > 0 && automaticRequestCount < maxAutomaticRequests) {
            var message = queue.pop();
            if (!getEntry(message)) {
                request(message, false);
            }
        }
    }

    function request(message, manual) {
        var id = String(message.id);
        var requestId = tdLibWrapper.translateMessageText(chatId, message.id, targetLanguage);
        entries[id] = {
            source: Translation.getTranslatableText(message).text,
            language: targetLanguage,
            requestId: requestId,
            manual: manual,
            shown: manual ? true : undefined
        };
        requests[requestId] = { messageId: id, message: message, manual: manual };
        if (!manual) {
            automaticRequestCount++;
        }
    }

    // Returns the finished request, or null if it was not one of ours
    function finishRequest(requestId) {
        var finishedRequest = requests[requestId];
        if (!finishedRequest) {
            return null;
        }
        delete requests[requestId];
        if (!finishedRequest.manual) {
            automaticRequestCount--;
        }
        // The message may have been requested again since, e.g. because it was edited
        var entry = entries[finishedRequest.messageId];
        finishedRequest.entry = entry && entry.requestId === requestId ? entry : null;
        if (finishedRequest.entry) {
            finishedRequest.entry.requestId = 0;
        }
        return finishedRequest;
    }

    function reset() {
        // The user's choices for single messages end when the whole chat is switched
        for (var id in entries) {
            if (entries[id].failed) {
                delete entries[id];
            } else {
                entries[id].shown = undefined;
            }
        }
        queue = [];
        automaticFailureShown = false;
        translationChanged("");
    }

    onTranslateAllChanged: reset()
    onTargetLanguageChanged: {
        queue = [];
        translationChanged("");
    }

    Connections {
        target: tdLibWrapper
        onMessageTranslated: {
            var finishedRequest = messageTranslator.finishRequest(requestId);
            if (!finishedRequest) {
                return;
            }
            var entry = finishedRequest.entry;
            if (entry) {
                entry.text = formattedText;
                entry.unchanged = formattedText.text.trim() === entry.source.trim();
                if (entry.unchanged && finishedRequest.manual) {
                    messageTranslator.showUnchanged();
                }
                messageTranslator.translationChanged(finishedRequest.messageId);
            }
            messageTranslator.processQueue();
        }
        onMessageTranslationFailed: {
            var finishedRequest = messageTranslator.finishRequest(requestId);
            if (!finishedRequest) {
                return;
            }
            Debug.log("[MessageTranslator] Translation failed: ", code, message);
            var retryAfter = code === 429 ? /retry after (\d+)/i.exec(message) : null;
            if (finishedRequest.manual) {
                // Forget about it, so that it can be tried again
                if (finishedRequest.entry) {
                    delete messageTranslator.entries[finishedRequest.messageId];
                }
                appNotification.show(retryAfter ? qsTr("Too many translations, please try again later")
                                                : qsTr("The message could not be translated"));
                messageTranslator.translationChanged(finishedRequest.messageId);
            } else if (retryAfter) {
                if (finishedRequest.entry) {
                    delete messageTranslator.entries[finishedRequest.messageId];
                    if (messageTranslator.translateAll) {
                        messageTranslator.queue.push(finishedRequest.message);
                    }
                }
                pauseTimer.interval = Math.min(Number(retryAfter[1]) + 1, 3600) * 1000;
                pauseTimer.restart();
            } else {
                if (finishedRequest.entry) {
                    finishedRequest.entry.failed = true;
                }
                if (messageTranslator.translateAll && !messageTranslator.automaticFailureShown) {
                    messageTranslator.automaticFailureShown = true;
                    appNotification.show(qsTr("Some messages could not be translated"));
                }
            }
            messageTranslator.processQueue();
        }
    }

    Timer {
        id: queueTimer
        interval: 100
        onTriggered: messageTranslator.processQueue()
    }

    Timer {
        // Telegram asked us to wait
        id: pauseTimer
        onTriggered: messageTranslator.processQueue()
    }
}
