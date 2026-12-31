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

// Background of the Android look, the counterpart of IrisBackground. Nothing is
// instantiated while the Android look is off.

import QtQuick 2.6
import Sailfish.Silica 1.0
import "."

Loader {
    id: androidBackground

    // The colored background behind messages instead of the plain one
    property bool wallpaper: false

    z: -1
    anchors.fill: parent
    active: AndroidTheme.active

    sourceComponent: Rectangle {
        gradient: Gradient {
            GradientStop { position: 0.0; color: androidBackground.wallpaper ? AndroidTheme.wallpaperTop : AndroidTheme.surface }
            GradientStop { position: 1.0; color: androidBackground.wallpaper ? AndroidTheme.wallpaperBottom : AndroidTheme.surface }
        }
    }
}
