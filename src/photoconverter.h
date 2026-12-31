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

#ifndef PHOTOCONVERTER_H
#define PHOTOCONVERTER_H

#include <QHash>
#include <QSize>
#include <QStringList>
#include <QThread>

// Telegram refuses photos whose width and height add up to more than 10000
// pixels (any 50 megapixel camera picture), that are larger than 10 MB, or that
// are in a format it doesn't know. This thread makes smaller JPEG copies of
// those before they are sent, like the official apps do.
class PhotoConverter : public QThread
{
    Q_OBJECT
public:
    explicit PhotoConverter(const QStringList &filePaths, QObject *parent = nullptr);

    // The size as displayed, so with the EXIF rotation applied
    static QSize photoSize(const QString &filePath);
    static bool needsConversion(const QString &filePath);
    // Path of the converted copy, empty if the file can't become a photo
    static QString convert(const QString &filePath, const QString &targetDirectory);

    // Original path -> converted copy; to be read once the thread has finished
    QHash<QString, QString> convertedFiles() const;

protected:
    void run() override;

private:
    static QString cacheDirectory();
    static void removeOldCopies(const QString &directory);

    const QStringList filePaths;
    QHash<QString, QString> results;
};

#endif // PHOTOCONVERTER_H
