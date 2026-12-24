/*
    Copyright (C) 2026 Guillermo Torres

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

// Asks before joining a chat from an invite link, so that a tapped link (or
// one that a web page or another app opens) can't make the account join a
// group or channel on its own.
Dialog {
    id: joinChatDialog
    allowedOrientations: Orientation.All

    property string inviteLink

    Column {
        width: parent.width
        spacing: Theme.paddingLarge

        DialogHeader {
            title: qsTr("Join chat?")
            acceptText: qsTr("Join")
        }

        Label {
            font.pixelSize: TextSize.medium
            x: Theme.horizontalPageMargin
            width: parent.width - 2 * Theme.horizontalPageMargin
            wrapMode: Text.Wrap
            color: Theme.highlightColor
            text: qsTr("This invite link adds you to the group or channel, and its members can see that you joined.")
        }

        Label {
            x: Theme.horizontalPageMargin
            width: parent.width - 2 * Theme.horizontalPageMargin
            wrapMode: Text.WrapAnywhere
            textFormat: Text.PlainText
            font.pixelSize: TextSize.small
            color: Theme.secondaryHighlightColor
            text: joinChatDialog.inviteLink
        }
    }

    onAccepted: {
        tdLibWrapper.joinChatByInviteLink(joinChatDialog.inviteLink);
    }
}
