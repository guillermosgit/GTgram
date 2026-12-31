/*
    Copyright (C) 2026 Guillermo Torres and other contributors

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
import "."

// Hides a photo, video or animation sent as a spoiler. Whatever handles the
// taps on the media has to call reveal() while this is covering it.
Rectangle {
    id: spoilerCover

    property var message
    property var messageItem // The MessageListViewItem, if there is one
    property int revision: 0
    readonly property bool covering: (revision, messageItem ? messageItem.textRevision : 0, Functions.isMediaSpoilerHidden(message))

    anchors.fill: parent
    color: "#303030"
    visible: covering

    function reveal() {
        Functions.revealSpoilers(message);
        revision++;
        if (messageItem) {
            messageItem.refreshMessageText(); // The caption can have spoilers too
        }
    }

    Label {
        anchors.centerIn: parent
        width: parent.width - 2 * Theme.paddingSmall
        horizontalAlignment: Text.AlignHCenter
        truncationMode: TruncationMode.Fade
        font.pixelSize: TextSize.small
        color: "white"
        text: qsTr("Spoiler: tap to show")
    }
}
