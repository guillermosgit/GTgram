/*
    Copyright (C) 2020-2021 Slava Monich at al.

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

#include "photoconverter.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QStandardPaths>
#include <QUuid>

#define DEBUG_MODULE PhotoConverter
#include "debuglog.h"

namespace {
    // Limits documented for inputPhoto in TDLib's td_api.tl
    const int MAX_DIMENSIONS_SUM = 10000;
    const int MAX_RATIO = 20;
    const qint64 MAX_FILE_SIZE = 10 * 1024 * 1024;
    // The largest size Telegram keeps of a photo
    const int CONVERTED_SIZE = 2560;
    const int JPEG_QUALITY = 87;
    const int KEEP_COPIES_DAYS = 7;

    bool isTooNarrow(const QSize &size)
    {
        return size.width() > MAX_RATIO * size.height() || size.height() > MAX_RATIO * size.width();
    }
}

PhotoConverter::PhotoConverter(const QStringList &filePaths, QObject *parent)
    : QThread(parent)
    , filePaths(filePaths)
{
}

QSize PhotoConverter::photoSize(const QString &filePath)
{
    QImageReader reader(filePath);
    reader.setDecideFormatFromContent(true);
    const QSize size(reader.size());
    return (reader.transformation() & QImageIOHandler::TransformationRotate90) ? size.transposed() : size;
}

bool PhotoConverter::needsConversion(const QString &filePath)
{
    QImageReader reader(filePath);
    reader.setDecideFormatFromContent(true);
    const QSize size(reader.size());
    const QByteArray format(reader.format());
    return QFileInfo(filePath).size() > MAX_FILE_SIZE
        || size.width() + size.height() > MAX_DIMENSIONS_SUM
        || isTooNarrow(size)
        || !(format == "jpeg" || format == "png" || format == "gif" || format == "bmp");
}

QString PhotoConverter::convert(const QString &filePath, const QString &targetDirectory)
{
    QImageReader reader(filePath);
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true);
    const QSize size(reader.size());
    if (size.isValid() && isTooNarrow(size)) {
        LOG("Too long and narrow for a photo" << size);
        return QString();
    }
    if (size.width() > CONVERTED_SIZE || size.height() > CONVERTED_SIZE) {
        // Lets the JPEG decoder skip most of the work and memory
        reader.setScaledSize(size.scaled(CONVERTED_SIZE, CONVERTED_SIZE, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));
    }
    QImage image(reader.read());
    if (image.isNull()) {
        WARN("Could not read the picture:" << reader.errorString());
        return QString();
    }
    if (image.width() > CONVERTED_SIZE || image.height() > CONVERTED_SIZE) {
        // The size wasn't known before reading
        image = image.scaled(CONVERTED_SIZE, CONVERTED_SIZE, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    if (image.hasAlphaChannel()) {
        // JPEG has no transparency, which would turn black
        QImage opaque(image.size(), QImage::Format_RGB32);
        opaque.fill(Qt::white);
        QPainter painter(&opaque);
        painter.drawImage(0, 0, image);
        painter.end();
        image = opaque;
    }
    const QString targetPath(targetDirectory + QLatin1Char('/') + QUuid::createUuid().toString().mid(1, 36) + QStringLiteral(".jpg"));
    if (!QDir().mkpath(targetDirectory) || !image.save(targetPath, "JPG", JPEG_QUALITY)) {
        WARN("Could not save the smaller copy of a picture");
        return QString();
    }
    LOG("Converted" << size << "to" << image.size());
    return targetPath;
}

QHash<QString, QString> PhotoConverter::convertedFiles() const
{
    return results;
}

void PhotoConverter::run()
{
    const QString directory(cacheDirectory());
    removeOldCopies(directory);
    for (const QString &filePath : filePaths) {
        results.insert(filePath, convert(filePath, directory));
    }
}

QString PhotoConverter::cacheDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/photos");
}

void PhotoConverter::removeOldCopies(const QString &directory)
{
    // Not right after sending: TDLib still uploads and shows them
    const QDateTime oldest(QDateTime::currentDateTime().addDays(-KEEP_COPIES_DAYS));
    const QFileInfoList copies(QDir(directory).entryInfoList(QStringList() << QStringLiteral("*.jpg"), QDir::Files));
    for (const QFileInfo &copy : copies) {
        if (copy.lastModified() < oldest) {
            QFile::remove(copy.absoluteFilePath());
        }
    }
}
