/*
    Copyright (C) 2020-21 Sebastian J. Wolf and other contributors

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
import QtMultimedia 5.6
import WerkWolf.GTgram 1.0
import "../"
import "../../js/twemoji.js" as Emoji

MessageContentBase {
    id: thisItem

    property var stickerData: messageListItem ? messageListItem.myMessage.content.sticker : overlayFlickable.overlayMessage.content.sticker;
    readonly property bool asEmoji: appSettings.showStickersAsEmojis
    readonly property bool animated: stickerData.format["@type"] === "stickerFormatTgs" && appSettings.animateStickers
    // Video stickers are WebM files, which Image can't show: they play as a
    // muted loop, or show their (WebP) thumbnail when not animating
    readonly property bool isVideoSticker: stickerData.format["@type"] === "stickerFormatWebm"
    readonly property bool playVideo: isVideoSticker && appSettings.animateStickers && !asEmoji
    readonly property bool stickerVisible: staticStickerLoader.item ? staticStickerLoader.item.visible :
        animatedStickerLoader.item ? animatedStickerLoader.item.visible :
        videoStickerLoader.item ? videoStickerLoader.item.visible :
        videoThumbnailLoader.item ? !videoThumbnailLoader.item.hasVisibleThumbnail : false
    readonly property bool isOwnSticker : messageListItem ? messageListItem.isOwnMessage : overlayFlickable.isOwnMessage
    readonly property real aspectRatio: stickerData.width / stickerData.height

    implicitWidth: stickerData.width
    implicitHeight: stickerData.height

    TDLibFile {
        id: file
        tdlib: tdLibWrapper
        fileInformation: stickerData.sticker
        autoLoad: true
    }

    Item {

        width: Math.min( stickerData.width, parent.width )
        height: width * aspectRatio
        // (centered in image mode, text-like in sticker mode)
        x: appSettings.showStickersAsImages ? (parent.width - width) / 2 :
            isOwnSticker ? (parent.width - width) : 0
        anchors.verticalCenter: parent.verticalCenter

        Loader {
            id: animatedStickerLoader
            anchors.fill: parent
            active: animated && !asEmoji
            sourceComponent: Component {
                AnimatedImage {
                    id: animatedSticker
                    anchors.fill: parent
                    source: file.path
                    asynchronous: true
                    paused: !Qt.application.active
                    cache: false
                    layer.enabled: thisItem.highlighted
                    layer.effect: PressEffect { source: animatedSticker }
                }
            }
        }

        Loader {
            id: staticStickerLoader
            anchors.fill: parent
            active: (!animated && !isVideoSticker) || asEmoji
            sourceComponent: Component {
                Image {
                    id: staticSticker
                    anchors.fill: parent
                    source: asEmoji ? Emoji.getEmojiPath(stickerData.emoji) : file.path
                    sourceSize {
                        width: width
                        height: height
                    }
                    fillMode: Image.PreserveAspectFit
                    autoTransform: true
                    asynchronous: true
                    visible: opacity > 0
                    opacity: status === Image.Ready ? 1 : 0
                    Behavior on opacity { FadeAnimation {} }
                    layer.enabled: thisItem.highlighted
                    layer.effect: PressEffect { source: staticSticker }
                }
            }
        }

        Loader {
            id: videoThumbnailLoader
            anchors.fill: parent
            // Also shown while the video starts
            active: isVideoSticker && !asEmoji && !!stickerData.thumbnail
                    && !(videoStickerLoader.item && videoStickerLoader.item.visible)
            sourceComponent: Component {
                TDLibThumbnail {
                    thumbnail: stickerData.thumbnail
                    useBackgroundImage: false
                    fillMode: Image.PreserveAspectFit
                    highlighted: thisItem.highlighted
                }
            }
        }

        Loader {
            id: videoStickerLoader
            anchors.fill: parent
            active: playVideo && file.isDownloadingCompleted
            sourceComponent: Component {
                Item {
                    visible: videoSticker.playbackState === MediaPlayer.PlayingState
                             && (videoSticker.status === MediaPlayer.Buffered || videoSticker.status === MediaPlayer.Buffering)
                    VideoOutput {
                        id: videoStickerOutput
                        anchors.fill: parent
                        source: videoSticker
                        fillMode: VideoOutput.PreserveAspectFit
                        layer.enabled: thisItem.highlighted
                        layer.effect: PressEffect { source: videoStickerOutput }
                    }
                    MediaPlayer {
                        id: videoSticker
                        source: file.path
                        muted: true
                        loops: MediaPlayer.Infinite
                        autoPlay: Qt.application.active
                    }
                    Connections {
                        target: Qt.application
                        onActiveChanged: {
                            if (Qt.application.active) {
                                videoSticker.play();
                            } else {
                                videoSticker.pause();
                            }
                        }
                    }
                }
            }
        }

        Loader {
            anchors.fill: parent
            sourceComponent: Component {
                BackgroundImage {}
            }

            active: opacity > 0
            opacity: !stickerVisible && !placeHolderDelayTimer.running ? 0.15 : 0
            Behavior on opacity { FadeAnimation {} }
        }
    }

    onClicked: {
        stickerSetOverlayLoader.stickerSetId = stickerData.set_id
        stickerSetOverlayLoader.active = true
    }

    Timer {
        id: placeHolderDelayTimer
        interval: 1000
        running: true
    }
}
