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
import "../"
import "../../js/functions.js" as Functions

MessageLocation {
    id: liveLocationItem

    readonly property var liveLocation: rawMessage.content.location
    readonly property bool isPermanent: liveLocation.live_period === 0x7FFFFFFF
    readonly property double endDate: rawMessage.date + liveLocation.live_period
    // Every new position is an edit of the message
    readonly property double updateDate: rawMessage.edit_date > 0 ? rawMessage.edit_date : rawMessage.date
    property double now: Date.now() / 1000
    // expires_in is 0 if sharing was stopped early, but TDLib doesn't count it down for us
    readonly property bool isLive: rawMessage.content.expires_in > 0 && (isPermanent || now < endDate)

    locationData: liveLocation.location

    function formatEndDate() {
        var end = new Date(endDate * 1000);
        return Format.formatDate(end, endDate - now < 86400 ? Formatter.TimeValue : Formatter.DateMedium);
    }

    onRawMessageChanged: now = Date.now() / 1000

    Component.onCompleted: {
        if (isLive) {
            // Has the sender's app send its current position, also if the message was read before
            tdLibWrapper.openMessageContent(rawMessage.chat_id, rawMessage.id);
        }
    }

    Timer {
        interval: 15000
        repeat: true
        running: liveLocationItem.isLive && Qt.application.active
        triggeredOnStart: true
        onTriggered: liveLocationItem.now = Date.now() / 1000
    }

    Rectangle {
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
        }
        height: statusColumn.height + 2 * Theme.paddingSmall
        color: Theme.rgba(Theme.colorScheme ? "white" : "black", 0.7)

        Column {
            id: statusColumn
            anchors {
                left: parent.left
                right: parent.right
                margins: Theme.paddingMedium
                verticalCenter: parent.verticalCenter
            }

            Label {
                width: parent.width
                font.pixelSize: TextSize.extraSmall
                color: Theme.primaryColor
                truncationMode: TruncationMode.Fade
                text: !liveLocationItem.isLive ? qsTr("Live location ended")
                    : liveLocationItem.isPermanent ? qsTr("Live location")
                    : qsTr("Live location until %1").arg(liveLocationItem.formatEndDate())
            }
            Label {
                width: parent.width
                font.pixelSize: TextSize.tiny
                color: Theme.secondaryColor
                truncationMode: TruncationMode.Fade
                // Depends on "now" to stay current
                text: (liveLocationItem.now, qsTr("Last updated: %1").arg(liveLocationItem.isLive
                    ? Functions.getDateTimeElapsed(liveLocationItem.updateDate)
                    : Functions.getDateTimeTimepoint(liveLocationItem.updateDate)))
            }
        }
    }
}
