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

// Tokens of the optional "Android look" (Settings > Appearance): the colors,
// shapes and typeface of Telegram for Android. Like IrisTheme it has a light
// and a dark palette and picks one from Theme.colorScheme, because everything
// that isn't restyled keeps using the colors of the system ambience.
//
// Singleton declared in qml/components/qmldir, see IrisTheme for how to import it.

pragma Singleton
import QtQuick 2.6
import Sailfish.Silica 1.0
import WerkWolf.GTgram 1.0

QtObject {
    id: androidTheme

    readonly property bool active: appSettings.androidLook

    // LightOnDark = light text on dark background = dark ambience.
    readonly property bool dark: Theme.colorScheme === Theme.LightOnDark

    // --- Colors -------------------------------------------------------------
    readonly property color header:          dark ? "#242d39" : "#527da3"   // title bar and tabs
    readonly property color headerInk:       "#ffffff"
    readonly property color headerInkDimmed: dark ? "#8c9baa" : "#d5e8f7"   // status line, other tabs
    readonly property color tabIndicator:    dark ? "#6cb7ee" : "#ffffff"
    readonly property color surface:         dark ? "#1d2733" : "#ffffff"   // chat list, side menu, input bar
    readonly property color divider:         dark ? "#121a23" : "#e3e6e8"
    readonly property color ink:             dark ? "#ffffff" : "#222222"
    readonly property color inkSecondary:    dark ? "#8596a6" : "#7d8285"
    readonly property color accent:          dark ? "#64b5ef" : "#2f7fb8"
    readonly property color draft:           dark ? "#ec7259" : "#d23b2c"
    readonly property color badge:           dark ? "#3e92d1" : "#3fae4d"
    readonly property color badgeMuted:      dark ? "#495f75" : "#a5adb2"
    readonly property color badgeInk:        "#ffffff"
    readonly property color floatingButton:  dark ? "#5fa3de" : "#65a9e0"
    readonly property color bubbleOwn:       dark ? "#3e6a97" : "#effdde"
    readonly property color bubbleOther:     dark ? "#212d3b" : "#ffffff"
    readonly property color bubbleOwnMeta:   dark ? "#b4d2ee" : "#4f9a43"   // time and views
    readonly property color bubbleOtherMeta: dark ? "#8596a6" : "#7c878f"
    readonly property color wallpaperTop:    dark ? "#0f1923" : "#d3dfa9"
    readonly property color wallpaperBottom: dark ? "#1a2836" : "#8cbf98"
    readonly property color serviceBubble:   dark ? "#8c1e2c3a" : "#66375c40"

    // --- Typography ---------------------------------------------------------
    property var _regular: FontLoader { source: Qt.resolvedUrl("../fonts/Roboto-Regular.ttf") }
    property var _bold: FontLoader { source: Qt.resolvedUrl("../fonts/Roboto-Bold.ttf") }
    property var _italic: FontLoader { source: Qt.resolvedUrl("../fonts/Roboto-Italic.ttf") }
    property var _boldItalic: FontLoader { source: Qt.resolvedUrl("../fonts/Roboto-BoldItalic.ttf") }

    readonly property string fontFamily: _regular.status === FontLoader.Ready ? _regular.name : Theme.fontFamily

    // --- Shape --------------------------------------------------------------
    readonly property real radiusBubble: Math.round(Theme.paddingLarge * 0.7)

    // --- Colors of people and chats -----------------------------------------
    readonly property var _avatarColors: [
        ["#ff845e", "#d45246"], ["#febb5b", "#f68136"], ["#b694f9", "#6c61df"], ["#9ad164", "#46ba43"],
        ["#53edd6", "#28c9b7"], ["#5cafFA", "#408acf"], ["#ff8aac", "#d95574"]
    ]
    readonly property var _nameColors: dark
        ? ["#ff8e86", "#ffa357", "#b18ff6", "#6fd67a", "#4fd3c9", "#6bb8f7", "#ff7fa9"]
        : ["#cc5049", "#b9631a", "#955cdb", "#2f8c28", "#1f8a96", "#2f7cb5", "#c7508b"]

    function _colorIndex(name) {
        // The name may contain images for emoji
        var plainName = String(name).replace(/<[^>]+>/g, "").trim();
        var sum = 0;
        for (var i = 0; i < plainName.length; i++) {
            sum = (sum * 31 + plainName.charCodeAt(i)) % 65521;
        }
        return sum % 7;
    }

    function avatarColors(name) {
        return _avatarColors[_colorIndex(name)];
    }

    function nameColor(name) {
        return _nameColors[_colorIndex(name)];
    }

    // --- Times and message status -------------------------------------------
    function formatTime(timestamp) {
        return Format.formatDate(new Date(timestamp * 1000), Formatter.TimeValue);
    }

    function _shortDate(date, now) {
        return date.getFullYear() === now.getFullYear()
                ? date.getDate() + " " + Qt.locale().monthName(date.getMonth(), Locale.ShortFormat)
                : Qt.formatDate(date, "dd.MM.yy");
    }

    // For the chat list: the time today, the weekday this week, otherwise the date
    function formatListDate(timestamp) {
        var date = new Date(timestamp * 1000);
        var now = new Date();
        if (date.toDateString() === now.toDateString()) {
            return formatTime(timestamp);
        }
        if (now.getTime() - date.getTime() < 6 * 24 * 60 * 60 * 1000) {
            return Qt.locale().dayName(date.getDay(), Locale.ShortFormat);
        }
        return _shortDate(date, now);
    }

    // For messages: there are no date separators, so older ones show their date too
    function formatMessageDate(timestamp) {
        var date = new Date(timestamp * 1000);
        var now = new Date();
        return (date.toDateString() === now.toDateString() ? "" : _shortDate(date, now) + ", ") + formatTime(timestamp);
    }

    // Replaces the emoji used as message status by the check marks of the
    // Android app. Takes any text containing one of them, returns "" for others.
    function statusImage(status, size) {
        var name = status.indexOf("\u2705") > -1 ? "read"
                 : status.indexOf("\u2611") > -1 ? "sent"
                 : status.indexOf("\ud83d\udd59") > -1 ? "pending"
                 : status.indexOf("\u274c") > -1 ? "failed" : "";
        if (name === "") {
            return "";
        }
        return "<img src=\"" + Qt.resolvedUrl("../../images/android-" + name + (dark ? "-dark" : "-light") + ".svg")
                + "\" align=\"middle\" width=\"" + Math.round(size * 1.3) + "\" height=\"" + size + "\"/>";
    }
}
