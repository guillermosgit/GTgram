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
import Sailfish.Silica 1.0
import WerkWolf.GTgram 1.0
import "../components"

import "../components/messageContent/mediaAlbumPage"
import "../js/twemoji.js" as Emoji
import "../js/functions.js" as Functions

Page {
    // id
    id: page
    // property declarations

    property alias index: pagedView.currentIndex
    property alias overlayActive: overlay.active
    property alias delegate: pagedView.delegate
    property var messages: [];
    // Set to the chat's id to let the user swipe on to the chat's other photos and videos,
    // loaded page by page around the opened one. 0 keeps the viewer to the given messages.
    property real browseChatId: 0
    readonly property bool browsingChat: browseChatId !== 0
    property bool olderExhausted
    property bool newerExhausted
    property string pendingRequestTag: ""
    property string pendingDirection: ""
    property int requestCounter: 0
    property bool browsingStarted
    property bool replacingMessages
    // Merged list waiting for the view to stop moving before it replaces the model
    property var pendingMessages: null
    // Bindings that depend on this get evaluated again when spoilers are revealed
    property int textRevision: 0
    // message.content.caption.text
    palette.colorScheme: Theme.LightOnDark
    clip: status !== PageStatus.Active || pageStack.dragInProgress
    navigationStyle: PageNavigation.Vertical
    backgroundColor: 'black'
    allowedOrientations: Orientation.All
    // signal declarations
    // JavaScript functions
    function messageIndex(list, messageId) {
        for (var i = 0; i < list.length; i++) {
            if (list[i].id === messageId) {
                return i;
            }
        }
        return -1;
    }

    function isViewable(message) {
        var type = message && message.content ? message.content['@type'] : '';
        return type === 'messagePhoto' || type === 'messageVideo';
    }

    // Called by SpoilerCover, the caption can have spoilers too
    function refreshMessageText() {
        textRevision++;
    }

    function requestMedia(fromMessageId, offset, limit, direction) {
        requestCounter++;
        // The tag travels inside a ':'-separated extra, so it must not contain ':'
        pendingRequestTag = "viewer" + requestCounter;
        pendingDirection = direction;
        tdLibWrapper.searchChatMedia(browseChatId, fromMessageId, offset, limit, pendingRequestTag);
    }

    function checkLoadMore() {
        if (!browsingStarted || replacingMessages || pendingRequestTag !== "" || pendingMessages || messages.length === 0) {
            return;
        }
        var i = pagedView.currentIndex;
        if (!olderExhausted && i <= 3) {
            // from_message_id itself and older ones
            requestMedia(messages[0].id, 0, 50, "older");
        } else if (!newerExhausted && i >= messages.length - 4) {
            // from_message_id itself and up to 49 newer ones
            requestMedia(messages[messages.length - 1].id, -49, 50, "newer");
        }
    }

    function handleMediaReceived(found, direction) {
        var base = pendingMessages || messages;
        var known = {};
        var list = [];
        var addedOlder = 0;
        var addedNewer = 0;
        var i;
        // An opened album is not necessarily sorted yet, so don't rely on its ends
        var firstId = base.length > 0 ? base[0].id : 0;
        var lastId = firstId;
        for (i = 0; i < base.length; i++) {
            known[base[i].id] = true;
            list.push(base[i]);
            firstId = Math.min(firstId, base[i].id);
            lastId = Math.max(lastId, base[i].id);
        }
        for (i = 0; i < found.length; i++) {
            var message = found[i];
            if (!isViewable(message) || known[message.id]) {
                continue;
            }
            known[message.id] = true;
            list.push(message);
            if (message.id < firstId) {
                addedOlder++;
            } else if (message.id > lastId) {
                addedNewer++;
            }
        }
        if ((direction === "older" || direction === "initial") && addedOlder === 0) {
            olderExhausted = true;
        }
        if ((direction === "newer" || direction === "initial") && addedNewer === 0) {
            newerExhausted = true;
        }
        if (list.length > base.length) {
            // Message ids grow with time, so this puts older pictures to the left
            list.sort(function(a, b) { return a.id - b.id; });
            pendingMessages = list;
            applyPendingMessages();
        } else {
            checkLoadMore();
        }
    }

    function applyPendingMessages() {
        if (!pendingMessages) {
            return;
        }
        if (pagedView.moving) {
            // Don't pull the model away under a swipe
            applyTimer.restart();
            return;
        }
        var current = messages[pagedView.currentIndex];
        var list = pendingMessages;
        pendingMessages = null;
        // The model reset moves the index around; don't load more on those passing values
        replacingMessages = true;
        messages = list;
        var newIndex = current ? messageIndex(list, current.id) : 0;
        pagedView.moveTo(Math.max(0, newIndex), PagedView.Immediate);
        replacingMessages = false;
        checkLoadMore();
    }

    onIndexChanged: checkLoadMore()

    Component.onCompleted: {
        if (browsingChat && messages.length > 0) {
            var start = messages[index] || messages[0];
            browsingStarted = true;
            // The opened message plus about 25 newer and 24 older pictures
            requestMedia(start.id, -25, 50, "initial");
        }
    }

    Timer {
        id: applyTimer
        interval: 200
        onTriggered: page.applyPendingMessages()
    }

    Connections {
        target: tdLibWrapper
        onChatMediaReceived: {
            if (requestTag !== page.pendingRequestTag || chatId !== page.browseChatId) {
                return;
            }
            var direction = page.pendingDirection;
            page.pendingRequestTag = "";
            page.pendingDirection = "";
            page.handleMediaReceived(mediaMessages, direction);
        }
    }

    // object (parent) properties
    // large property bindings
    // child objects
    // states
    // transitions



    // content
    PagedView {
        id: pagedView
        anchors.fill: parent
        model: messages
        // Wrapping from the newest picture to the oldest one makes no sense in a chat
        wrapMode: browsingChat ? PagedView.NoWrap : PagedView.Wrap
        delegate: Component {
            Loader {
                id: loader
                asynchronous: true
                visible: status == Loader.Ready
                width: PagedView.contentWidth
                height: PagedView.contentHeight

                states: [
                    State {
                        when: model.modelData.content['@type'] === 'messagePhoto'
                        PropertyChanges {
                            target: loader
                            source: "../components/messageContent/mediaAlbumPage/PhotoComponent.qml"
                        }
                    },
                    State {
                        when: model.modelData.content['@type'] === 'messageVideo'
                        PropertyChanges {
                            target: loader
                            source: "../components/messageContent/mediaAlbumPage/VideoComponent.qml"
                        }
                    }
                ]

                SpoilerCover {
                    id: spoilerCover
                    z: 1 // The picture or video is loaded later and would be on top otherwise
                    message: model.modelData
                    messageItem: page

                    MouseArea {
                        // Also keeps taps away from the video's controls
                        anchors.fill: parent
                        onClicked: spoilerCover.reveal()
                    }
                }
            }
        }
    }

    // overlay
    FullscreenOverlay {
        id: overlay
        pageCount: messages.length
        currentIndex: page.index
        message: messages[currentIndex]
        messageItem: page
    }
}
