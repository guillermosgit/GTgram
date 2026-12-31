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

// Text sizes of the app: those of the system, or a bit smaller when that is
// switched on in Settings > Appearance. Use these instead of Theme.fontSize*
// wherever the app sets a text size itself. Controls that Silica draws on its
// own (page headers, menus, switches, text fields) keep the system's size, and
// so does the cover, which belongs to the home screen.
//
// Singleton declared in qml/components/qmldir, see IrisTheme for how to import it.

pragma Singleton
import QtQuick 2.6
import Sailfish.Silica 1.0

QtObject {
    readonly property real scale: appSettings.smallerText ? 0.88 : 1

    readonly property int tiny:       Math.round(Theme.fontSizeTiny * scale)
    readonly property int extraSmall: Math.round(Theme.fontSizeExtraSmall * scale)
    readonly property int small:      Math.round(Theme.fontSizeSmall * scale)
    readonly property int medium:     Math.round(Theme.fontSizeMedium * scale)
    readonly property int large:      Math.round(Theme.fontSizeLarge * scale)
    readonly property int extraLarge: Math.round(Theme.fontSizeExtraLarge * scale)
    readonly property int huge:       Math.round(Theme.fontSizeHuge * scale)
}
