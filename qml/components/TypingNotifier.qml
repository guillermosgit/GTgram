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

// Tells the other people in a chat that the user is typing in textField.
QtObject {
    id: typingNotifier

    property var chatId
    property Item textField
    // Whether what is typed now is going to be a new message in this chat
    property bool active: false

    // Telegram shows "typing..." for about six seconds, so repeat it before that
    readonly property int repeatInterval: 5000
    property double lastSent: 0

    // The keyboard only adds a word to the text once it is complete, so look at words
    // being composed as well. _editor is internal to Silica, hence the checks.
    readonly property bool composing: !!textField && !!textField._editor && !!textField._editor.inputMethodComposing

    function typing() {
        // Without the focus, the text was changed by the app, e.g. when loading a draft
        if (!active || !textField.activeFocus) {
            return;
        }
        var now = Date.now();
        if (Math.abs(now - lastSent) >= repeatInterval) {
            lastSent = now;
            tdLibWrapper.sendChatAction(String(chatId), "chatActionTyping");
        }
    }

    function stop() {
        if (lastSent > 0) {
            if (Date.now() - lastSent < repeatInterval + 1000) {
                tdLibWrapper.sendChatAction(String(chatId), "chatActionCancel");
            }
            lastSent = 0;
        }
    }

    onActiveChanged: {
        if (!active) {
            stop();
        }
    }

    onComposingChanged: {
        if (composing) {
            typing();
        }
    }

    property var _textFieldConnections: Connections {
        target: textField
        onTextChanged: {
            if (textField.text.length > 0) {
                typingNotifier.typing();
            } else {
                // Sent or deleted
                typingNotifier.stop();
            }
        }
    }
}
