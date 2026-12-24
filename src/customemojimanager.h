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

#ifndef CUSTOMEMOJIMANAGER_H
#define CUSTOMEMOJIMANAGER_H

#include <QColor>
#include <QHash>
#include <QObject>
#include <QQuickImageProvider>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

class TDLibWrapper;

// Looks up custom emoji by their identifiers and downloads their pictures.
// The text of a message is styled text, which can only show still pictures,
// so animated custom emoji are shown by their first frame.
class CustomEmojiManager : public QObject
{
    Q_OBJECT
public:
    explicit CustomEmojiManager(TDLibWrapper *tdLibWrapper, QObject *parent = nullptr);

    // Image URL of the custom emoji, or an empty string while there is none.
    // In that case it gets requested, and emojiLoaded() tells when to ask again.
    Q_INVOKABLE QString getSource(const QString &customEmojiId, const QColor &textColor);

signals:
    void emojiLoaded();

private slots:
    void requestPending();
    void handleStickersReceived(const QVariantList &stickers, bool successful);
    void handleFileUpdated(int fileId, const QVariantMap &fileInformation);

private:
    struct CustomEmoji {
        CustomEmoji() : needsRepainting(false) {}
        QString path;
        bool needsRepainting;
    };

    void setPath(const QString &customEmojiId, const QString &path);

    TDLibWrapper *tdLibWrapper;
    QHash<QString, CustomEmoji> customEmojis; // Everything known or asked for
    QHash<int, QString> downloads;            // File ID -> custom emoji ID
    QStringList pendingIds;                   // Not requested yet
    QStringList requestedIds;                 // Requested, no answer yet
    QTimer requestTimer;
    QTimer loadedTimer;
};

// image://customemoji/<color or ->/<file path>
// Paints the picture in the given color, for the emoji meant to look like text.
class CustomEmojiImageProvider : public QQuickImageProvider
{
public:
    CustomEmojiImageProvider();

    static const QString NAME;
    static QString source(const QString &path, const QColor &color);

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) Q_DECL_OVERRIDE;
};

#endif // CUSTOMEMOJIMANAGER_H
