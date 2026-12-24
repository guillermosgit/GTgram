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

#include "customemojimanager.h"
#include "tdlibwrapper.h"

#include <QImageReader>
#include <QPainter>
#include <QUrl>

#define DEBUG_MODULE CustomEmojiManager
#include "debuglog.h"

namespace {
    const int MAX_REQUESTED_IDS = 200; // Limit of getCustomEmojiStickers
    const QString _TYPE("@type");
    const QString ID("id");
    const QString LOCAL("local");
    const QString PATH("path");
    const QString FORMAT("format");
    const QString THUMBNAIL("thumbnail");
    const QString STICKER("sticker");
    const QString NO_COLOR("-");

    // The file to show for a sticker; empty if it has no still picture
    QVariantMap getPictureFile(const QVariantMap &sticker)
    {
        const QString format(sticker.value(FORMAT).toMap().value(_TYPE).toString());
        if (format == "stickerFormatWebp") {
            return sticker.value(STICKER).toMap();
        }
        const QVariantMap thumbnail(sticker.value(THUMBNAIL).toMap());
        const QString thumbnailFormat(thumbnail.value(FORMAT).toMap().value(_TYPE).toString());
        if (thumbnailFormat == "thumbnailFormatWebp" || thumbnailFormat == "thumbnailFormatPng" || thumbnailFormat == "thumbnailFormatJpeg") {
            return thumbnail.value("file").toMap();
        }
        if (format == "stickerFormatTgs") {
            return sticker.value(STICKER).toMap();
        }
        return QVariantMap();
    }

    QString getCompletedPath(const QVariantMap &file)
    {
        const QVariantMap local(file.value(LOCAL).toMap());
        return local.value("is_downloading_completed").toBool() ? local.value(PATH).toString() : QString();
    }
}

CustomEmojiManager::CustomEmojiManager(TDLibWrapper *tdLibWrapper, QObject *parent) : QObject(parent),
    tdLibWrapper(tdLibWrapper)
{
    // Collect the emoji of all messages that are created together
    requestTimer.setSingleShot(true);
    requestTimer.setInterval(50);
    connect(&requestTimer, SIGNAL(timeout()), this, SLOT(requestPending()));
    // Same for the finished downloads, as each signal renders message texts again
    loadedTimer.setSingleShot(true);
    loadedTimer.setInterval(200);
    connect(&loadedTimer, SIGNAL(timeout()), this, SIGNAL(emojiLoaded()));

    connect(tdLibWrapper, SIGNAL(customEmojiStickersReceived(QVariantList, bool)), this, SLOT(handleStickersReceived(QVariantList, bool)));
    connect(tdLibWrapper, SIGNAL(fileUpdated(int, QVariantMap)), this, SLOT(handleFileUpdated(int, QVariantMap)));
}

QString CustomEmojiManager::getSource(const QString &customEmojiId, const QColor &textColor)
{
    if (customEmojiId.isEmpty() || customEmojiId == "0") {
        return QString();
    }
    QHash<QString, CustomEmoji>::const_iterator it = customEmojis.constFind(customEmojiId);
    if (it == customEmojis.constEnd()) {
        customEmojis.insert(customEmojiId, CustomEmoji());
        pendingIds.append(customEmojiId);
        if (!requestTimer.isActive()) {
            requestTimer.start();
        }
        return QString();
    }
    if (it->path.isEmpty()) {
        return QString();
    }
    return CustomEmojiImageProvider::source(it->path, it->needsRepainting ? textColor : QColor());
}

void CustomEmojiManager::requestPending()
{
    // One request at a time, so that a failed one can be told from the others
    if (pendingIds.isEmpty() || !requestedIds.isEmpty()) {
        return;
    }
    requestedIds = pendingIds.mid(0, MAX_REQUESTED_IDS);
    pendingIds = pendingIds.mid(MAX_REQUESTED_IDS);
    LOG("Requesting custom emoji" << requestedIds.count());
    tdLibWrapper->getCustomEmojiStickers(requestedIds);
}

void CustomEmojiManager::handleStickersReceived(const QVariantList &stickers, bool successful)
{
    if (!successful) {
        // Forget them, so that they are requested again when they are shown next
        LOG("Custom emoji request failed");
        QListIterator<QString> failedIds(requestedIds);
        while (failedIds.hasNext()) {
            customEmojis.remove(failedIds.next());
        }
    }
    requestedIds.clear();

    QListIterator<QVariant> it(stickers);
    while (it.hasNext()) {
        const QVariantMap sticker(it.next().toMap());
        const QVariantMap fullType(sticker.value("full_type").toMap());
        const QString customEmojiId(fullType.value("custom_emoji_id").toString());
        if (customEmojiId.isEmpty()) {
            continue;
        }
        customEmojis[customEmojiId].needsRepainting = fullType.value("needs_repainting").toBool();
        const QVariantMap file(getPictureFile(sticker));
        const QString path(getCompletedPath(file));
        if (!path.isEmpty()) {
            setPath(customEmojiId, path);
        } else if (!file.isEmpty()) {
            const int fileId = file.value(ID).toInt();
            downloads.insert(fileId, customEmojiId);
            tdLibWrapper->downloadFile(fileId);
        }
    }

    if (!pendingIds.isEmpty()) {
        requestTimer.start();
    }
}

void CustomEmojiManager::handleFileUpdated(int fileId, const QVariantMap &fileInformation)
{
    if (downloads.contains(fileId)) {
        const QString path(getCompletedPath(fileInformation));
        if (!path.isEmpty()) {
            setPath(downloads.take(fileId), path);
        }
    }
}

void CustomEmojiManager::setPath(const QString &customEmojiId, const QString &path)
{
    customEmojis[customEmojiId].path = path;
    if (!loadedTimer.isActive()) {
        loadedTimer.start();
    }
}

const QString CustomEmojiImageProvider::NAME("customemoji");

CustomEmojiImageProvider::CustomEmojiImageProvider() : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QString CustomEmojiImageProvider::source(const QString &path, const QColor &color)
{
    return "image://" + NAME + "/" + (color.isValid() ? color.name().mid(1) : NO_COLOR)
        + QString::fromLatin1(QUrl::toPercentEncoding(path, "/"));
}

QImage CustomEmojiImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const int separator = id.indexOf('/');
    const QString color(id.left(separator));
    const QString path(QUrl::fromPercentEncoding(id.mid(separator).toUtf8()));
    QImageReader reader(path);
    if (path.endsWith(".tgs")) {
        reader.setFormat("tgs"); // TgsIOPlugin only goes by the name of the format
    } else {
        reader.setDecideFormatFromContent(true); // TDLib's suffixes aren't always right
    }
    QImage image(reader.read());
    if (image.isNull()) {
        LOG("Unable to read custom emoji" << reader.errorString());
        // A null image would log an error for each message
        image = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
    }
    if (requestedSize.width() > 0 && requestedSize.height() > 0) {
        image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    if (color != NO_COLOR) {
        image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&image);
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.fillRect(image.rect(), QColor("#" + color));
    }
    if (size) {
        *size = image.size();
    }
    return image;
}
