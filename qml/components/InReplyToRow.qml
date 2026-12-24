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
import "../components"
import "../js/functions.js" as Functions
import "../js/twemoji.js" as Emoji
import "."

Row {
    id: inReplyToRow
    spacing: Theme.paddingSmall
    width: parent.width
    height: inReplyToMessageColumn.height

    property double myUserId;
    property var quote; // textQuote, if only a part of the message was quoted
    property var inReplyToMessage;
    property bool editable: false;
    property bool inReplyToMessageDeleted: false;

    signal clearRequested()

    onQuoteChanged: updateMessage()
    onInReplyToMessageChanged: updateMessage()

    function updateMessage() {
        if (inReplyToMessage) {
            inReplyToUserText.text = (inReplyToMessage.sender_id["@type"] === "messageSenderChat" ? page.chatInformation.title : (inReplyToRow.inReplyToMessage.sender_id.user_id !== inReplyToRow.myUserId) ? Emoji.emojify(Functions.getUserName(tdLibWrapper.getUserInformation(inReplyToRow.inReplyToMessage.sender_id.user_id)), inReplyToUserText.font.pixelSize) : qsTr("You"));
            var quotedText = (quote && quote.text) ? Functions.maskSpoilers(quote.text).text : "";
            inReplyToMessageText.text = Emoji.emojify(quotedText
                                                      ? "<i>\u201c" + Functions.enhanceHtmlEntities(quotedText).replace(/\n/g, " ") + "\u201d</i>"
                                                      : Functions.getMessageText(inReplyToRow.inReplyToMessage, true, inReplyToRow.myUserId, false), inReplyToMessageText.font.pixelSize);
        }
    }

    onInReplyToMessageDeletedChanged: {
        if (inReplyToMessageDeleted) {
            inReplyToUserText.text = qsTr("Unknown")
            inReplyToMessageText.text = "<i>" + qsTr("This message was deleted") + "</i>";
        }
    }

    StateGroup {
        states: State {
            when: AndroidTheme.active
            PropertyChanges { target: inReplyToUserText; color: AndroidTheme.accent }
            PropertyChanges { target: inReplyToMessageText; color: AndroidTheme.ink }
        }
    }

    Rectangle {
        id: inReplyToMessageRectangle
        height: inReplyToMessageColumn.height
        width: Theme.paddingSmall
        color: AndroidTheme.active ? AndroidTheme.accent : Theme.secondaryHighlightColor
        border.width: 0
    }

    Row {
        width: parent.width - Theme.paddingSmall - inReplyToMessageRectangle.width
        spacing: Theme.paddingSmall

        Column {
            id: inReplyToMessageColumn
            spacing: Theme.paddingSmall
            width: parent.width - ( inReplyToRow.editable ? ( Theme.paddingSmall + removeInReplyToIconButton.width ) : 0 )

            Label {
                id: inReplyToUserText

                width: parent.width
                font.pixelSize: Theme.fontSizeExtraSmall
                font.weight: Font.ExtraBold
                font.family: AndroidTheme.active ? AndroidTheme.fontFamily : Theme.fontFamily
                maximumLineCount: 1
                truncationMode: TruncationMode.Fade
                textFormat: Text.StyledText
                horizontalAlignment: Text.AlignLeft
            }

            Label {
                id: inReplyToMessageText
                font.family: AndroidTheme.active ? AndroidTheme.fontFamily : Theme.fontFamily
                font.pixelSize: Theme.fontSizeExtraSmall
                width: parent.width
                textFormat: Text.StyledText
                truncationMode: TruncationMode.Fade
                maximumLineCount: 1
                linkColor: Theme.highlightColor
                onLinkActivated: {
                    Functions.handleLink(link);
                }
            }
        }

        IconButton {
            id: removeInReplyToIconButton
            icon.source: "image://theme/icon-m-clear"
            visible: inReplyToRow.editable
            onClicked: {
                inReplyToRow.clearRequested();
            }
        }
    }

}
