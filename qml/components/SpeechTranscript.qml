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
import "../js/functions.js" as Functions
import "../js/translation.js" as Translation
import "."

// Below a voice or video message: converts it to text and shows that text. Telegram
// keeps the text, so it is there right away the next time the message is shown.
Item {
    id: speechTranscript

    property var message
    property bool tapEnabled: true
    property color textColor: Theme.primaryColor
    property color metaColor: Theme.secondaryColor
    property color actionColor: Theme.highlightColor
    property string fontFamily: Theme.fontFamily
    property int textAlign: Text.AlignLeft

    readonly property var note: Translation.getSpeechNote(message)
    readonly property var result: note ? note.speech_recognition_result : null
    readonly property string resultType: result ? result["@type"] : ""
    readonly property bool isPremium: !!tdLibWrapper.userInformation.is_premium
    readonly property var trial: tdLibWrapper.speechRecognitionTrial
    readonly property bool allowedByTrial: trial.weekly_count > 0 && !!note && note.duration <= trial.max_media_duration
    readonly property bool available: !!note && !message.sending_state && !message.scheduling_state
                                      && (isPremium || allowedByTrial || resultType === "speechRecognitionResultText")
    // Between the tap and the first answer of TDLib
    property bool requested: false
    readonly property bool isPending: requested || resultType === "speechRecognitionResultPending"

    width: parent ? parent.width : 0
    height: Math.max(transcriptLabel.height, busyIndicator.running ? busyIndicator.height : 0)

    function convert() {
        if (!isPremium && trial.left_count <= 0) {
            appNotification.show(trial.next_reset_date > 0
                                 ? qsTr("No free conversions left this week. There will be new ones: %1").arg(Functions.getDateTimeTranslated(trial.next_reset_date))
                                 : qsTr("No free conversions left this week"));
            return;
        }
        requested = true;
        tdLibWrapper.recognizeSpeech(message.chat_id, message.id);
    }

    // Any news about the message's content ends the waiting for the first answer
    onResultChanged: {
        if (result) {
            requested = false;
        }
    }

    Connections {
        target: tdLibWrapper
        onSpeechRecognitionFailed: {
            if (String(chatId) === String(speechTranscript.message.chat_id)
                    && String(messageId) === String(speechTranscript.message.id)) {
                speechTranscript.requested = false;
                appNotification.show(message === "MSG_VOICE_TOO_LONG" ? qsTr("This message is too long to be converted to text")
                                                                      : qsTr("The message could not be converted to text"));
            }
        }
    }

    BusyIndicator {
        id: busyIndicator
        size: BusyIndicatorSize.ExtraSmall
        running: speechTranscript.isPending
        visible: running
        anchors {
            left: parent.left
            top: parent.top
        }
    }

    Label {
        id: transcriptLabel

        readonly property bool isAction: !speechTranscript.isPending && speechTranscript.resultType !== "speechRecognitionResultText"

        anchors {
            left: busyIndicator.running ? busyIndicator.right : parent.left
            leftMargin: busyIndicator.running ? Theme.paddingSmall : 0
            right: parent.right
        }
        // The action needs to be large enough to be tapped
        height: isAction ? Math.max(implicitHeight, Theme.itemSizeExtraSmall) : implicitHeight
        verticalAlignment: isAction ? Text.AlignVCenter : Text.AlignTop
        horizontalAlignment: speechTranscript.textAlign
        wrapMode: Text.Wrap
        // What was said must not be taken for markup
        textFormat: Text.PlainText
        font.family: speechTranscript.fontFamily
        font.pixelSize: isAction ? TextSize.extraSmall : TextSize.small
        font.italic: speechTranscript.resultType === "speechRecognitionResultText" && speechTranscript.result.text === ""
        color: isAction ? speechTranscript.actionColor
                        : (speechTranscript.isPending ? speechTranscript.metaColor : speechTranscript.textColor)
        text: {
            if (speechTranscript.isPending) {
                return (speechTranscript.result && speechTranscript.result.partial_text) || qsTr("Converting to text...");
            }
            switch (speechTranscript.resultType) {
            case "speechRecognitionResultText":
                return speechTranscript.result.text || qsTr("No speech was recognized");
            case "speechRecognitionResultError":
                return speechTranscript.result.error && speechTranscript.result.error.message === "MSG_VOICE_TOO_LONG"
                        ? qsTr("This message is too long to be converted to text")
                        : qsTr("Conversion to text failed - tap to try again");
            }
            return speechTranscript.isPremium ? qsTr("Convert to text")
                                              : qsTr("Convert to text (%1 left this week)").arg(Math.max(0, speechTranscript.trial.left_count || 0));
        }

        MouseArea {
            anchors.fill: parent
            enabled: speechTranscript.tapEnabled && transcriptLabel.isAction
            onClicked: speechTranscript.convert()
        }
    }
}
