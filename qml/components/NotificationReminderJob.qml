/*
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
import Nemo.KeepAlive 1.2

// Wakes the phone up now and then while there are unread messages to remind of:
// the timer of NotificationManager doesn't run while the phone sleeps.
BackgroundJob {
    enabled: notificationManager.reminderPending
    frequency: BackgroundJob.TwoAndHalfMinutes
    onTriggered: {
        notificationManager.showDueReminders();
        finished();
    }
}
