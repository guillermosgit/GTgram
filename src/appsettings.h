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

#ifndef APPSETTINGS_H
#define APPSETTINGS_H

#include <QObject>
#include <QSettings>
#include <QStandardPaths>

class AppSettings : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool sendByEnter READ getSendByEnter WRITE setSendByEnter NOTIFY sendByEnterChanged)
    Q_PROPERTY(bool focusTextAreaAfterSend READ getFocusTextAreaAfterSend WRITE setFocusTextAreaAfterSend NOTIFY focusTextAreaAfterSendChanged)
    Q_PROPERTY(bool useOpenWith READ getUseOpenWith WRITE setUseOpenWith NOTIFY useOpenWithChanged)
    Q_PROPERTY(bool showStickersAsEmojis READ showStickersAsEmojis WRITE setShowStickersAsEmojis NOTIFY showStickersAsEmojisChanged)
    Q_PROPERTY(bool showStickersAsImages READ showStickersAsImages WRITE setShowStickersAsImages NOTIFY showStickersAsImagesChanged)
    Q_PROPERTY(bool animateStickers READ animateStickers WRITE setAnimateStickers NOTIFY animateStickersChanged)
    Q_PROPERTY(bool notificationTurnsDisplayOn READ notificationTurnsDisplayOn WRITE setNotificationTurnsDisplayOn NOTIFY notificationTurnsDisplayOnChanged)
    Q_PROPERTY(bool notificationSoundsEnabled READ notificationSoundsEnabled WRITE setNotificationSoundsEnabled NOTIFY notificationSoundsEnabledChanged)
    Q_PROPERTY(bool notificationSuppressContent READ notificationSuppressContent WRITE setNotificationSuppressContent NOTIFY notificationSuppressContentChanged)
    Q_PROPERTY(NotificationFeedback notificationFeedback READ notificationFeedback WRITE setNotificationFeedback NOTIFY notificationFeedbackChanged)
    Q_PROPERTY(bool notificationAlwaysShowPreview READ notificationAlwaysShowPreview WRITE setNotificationAlwaysShowPreview NOTIFY notificationAlwaysShowPreviewChanged)
    Q_PROPERTY(bool notificationOncePerHour READ notificationOncePerHour WRITE setNotificationOncePerHour NOTIFY notificationOncePerHourChanged)
    Q_PROPERTY(bool goToQuotedMessage READ goToQuotedMessage WRITE setGoToQuotedMessage NOTIFY goToQuotedMessageChanged)
    Q_PROPERTY(bool showDeleteChat READ showDeleteChat WRITE setShowDeleteChat NOTIFY showDeleteChatChanged)
    Q_PROPERTY(bool storageOptimizer READ storageOptimizer WRITE setStorageOptimizer NOTIFY storageOptimizerChanged)
    Q_PROPERTY(bool allowInlineBotLocationAccess READ allowInlineBotLocationAccess WRITE setAllowInlineBotLocationAccess NOTIFY allowInlineBotLocationAccessChanged)
    Q_PROPERTY(int remainingInteractionHints READ remainingInteractionHints WRITE setRemainingInteractionHints NOTIFY remainingInteractionHintsChanged)
    Q_PROPERTY(int remainingDoubleTapHints READ remainingDoubleTapHints WRITE setRemainingDoubleTapHints NOTIFY remainingDoubleTapHintsChanged)
    Q_PROPERTY(bool onlineOnlyMode READ onlineOnlyMode WRITE setOnlineOnlyMode NOTIFY onlineOnlyModeChanged)
    Q_PROPERTY(bool delayMessageRead READ delayMessageRead WRITE setDelayMessageRead NOTIFY delayMessageReadChanged)
    Q_PROPERTY(bool focusTextAreaOnChatOpen READ getFocusTextAreaOnChatOpen WRITE setFocusTextAreaOnChatOpen NOTIFY focusTextAreaOnChatOpenChanged)
    Q_PROPERTY(bool highlightUnreadConversations READ highlightUnreadConversations WRITE setHighlightUnreadConversations NOTIFY highlightUnreadConversationsChanged)
    Q_PROPERTY(bool showReactionButton READ showReactionButton WRITE setShowReactionButton NOTIFY showReactionButtonChanged)
    Q_PROPERTY(bool autoplayAnimatedGifs READ autoplayAnimatedGifs WRITE setAutoplayAnimatedGifs NOTIFY autoplayAnimatedGifsChanged)
    Q_PROPERTY(SponsoredMess sponsoredMess READ getSponsoredMess WRITE setSponsoredMess NOTIFY sponsoredMessChanged)
    Q_PROPERTY(bool stripChannelAds READ stripChannelAds WRITE setStripChannelAds NOTIFY stripChannelAdsChanged)
    Q_PROPERTY(QString adFilterKeywords READ adFilterKeywords WRITE setAdFilterKeywords NOTIFY adFilterKeywordsChanged)
    Q_PROPERTY(QString translationLanguage READ translationLanguage WRITE setTranslationLanguage NOTIFY translationLanguageChanged)
    Q_PROPERTY(bool androidLook READ androidLook WRITE setAndroidLook NOTIFY androidLookChanged)
    Q_PROPERTY(bool smallerText READ smallerText WRITE setSmallerText NOTIFY smallerTextChanged)
    Q_PROPERTY(bool keepRunningInBackground READ keepRunningInBackground WRITE setKeepRunningInBackground NOTIFY keepRunningInBackgroundChanged)
    Q_PROPERTY(AppTheme appTheme READ getAppTheme WRITE setAppTheme NOTIFY appThemeChanged)
    Q_PROPERTY(QString recentEmojis READ getRecentEmojis WRITE setRecentEmojis NOTIFY recentEmojisChanged)

public:
    enum SponsoredMess {
        SponsoredMessHandle,
        SponsoredMessAutoView,
        SponsoredMessIgnore
    };
    Q_ENUM(SponsoredMess)

    enum NotificationFeedback {
        NotificationFeedbackNone,
        NotificationFeedbackNew,
        NotificationFeedbackAll
    };
    Q_ENUM(NotificationFeedback)

    enum AppTheme {
        ThemeDefault,
        ThemeIris
    };
    Q_ENUM(AppTheme)

public:
    AppSettings(QObject *parent = Q_NULLPTR);

    bool getSendByEnter() const;
    void setSendByEnter(bool sendByEnter);

    bool getFocusTextAreaAfterSend() const;
    void setFocusTextAreaAfterSend(bool focusTextAreaAfterSend);

    bool getUseOpenWith() const;
    void setUseOpenWith(bool useOpenWith);

    bool showStickersAsEmojis() const;
    void setShowStickersAsEmojis(bool showAsEmojis);

    bool showStickersAsImages() const;
    void setShowStickersAsImages(bool showAsImages);

    bool animateStickers() const;
    void setAnimateStickers(bool animate);

    bool notificationTurnsDisplayOn() const;
    void setNotificationTurnsDisplayOn(bool turnOn);

    bool notificationSoundsEnabled() const;
    void setNotificationSoundsEnabled(bool enable);

    bool notificationSuppressContent() const;
    void setNotificationSuppressContent(bool enable);

    NotificationFeedback notificationFeedback() const;
    void setNotificationFeedback(NotificationFeedback feedback);

    bool notificationAlwaysShowPreview() const;
    void setNotificationAlwaysShowPreview(bool enable);

    // Alert only once per hour for the messages of the same person, and
    // remind of messages that stay unread
    bool notificationOncePerHour() const;
    void setNotificationOncePerHour(bool enable);

    bool goToQuotedMessage() const;
    void setShowDeleteChat(bool show);
    bool showDeleteChat() const;
    void setGoToQuotedMessage(bool enable);

    bool storageOptimizer() const;
    void setStorageOptimizer(bool enable);

    bool allowInlineBotLocationAccess() const;
    void setAllowInlineBotLocationAccess(bool enable);

    int remainingInteractionHints() const;
    void setRemainingInteractionHints(int remainingHints);

    int remainingDoubleTapHints() const;
    void setRemainingDoubleTapHints(int remainingHints);

    bool onlineOnlyMode() const;
    void setOnlineOnlyMode(bool enable);

    bool delayMessageRead() const;
    void setDelayMessageRead(bool enable);

    bool getFocusTextAreaOnChatOpen() const;
    void setFocusTextAreaOnChatOpen(bool focusTextAreaOnChatOpen);

    bool highlightUnreadConversations() const;
    void setHighlightUnreadConversations(bool enable);

    bool showReactionButton() const;
    void setShowReactionButton(bool enable);

    SponsoredMess getSponsoredMess() const;
    void setSponsoredMess(SponsoredMess sponsoredMess);

    bool stripChannelAds() const;
    void setStripChannelAds(bool enable);

    QString adFilterKeywords() const;
    void setAdFilterKeywords(const QString &keywords);

    bool androidLook() const;
    void setAndroidLook(bool enable);

    bool smallerText() const;
    void setSmallerText(bool enable);

    bool keepRunningInBackground() const;
    void setKeepRunningInBackground(bool enable);

    AppTheme getAppTheme() const;
    void setAppTheme(AppTheme appTheme);

    QString getRecentEmojis() const;
    void setRecentEmojis(const QString &recentEmojis);

    bool autoplayAnimatedGifs() const;
    void setAutoplayAnimatedGifs(bool enable);

    // Language code to translate messages to, empty for the language of the phone
    QString translationLanguage() const;
    void setTranslationLanguage(const QString &languageCode);

    // Chats whose messages are translated as they are shown
    Q_INVOKABLE bool isChatTranslated(const QString &chatId) const;
    Q_INVOKABLE void setChatTranslated(const QString &chatId, bool translated);

signals:
    void sendByEnterChanged();
    void focusTextAreaAfterSendChanged();
    void useOpenWithChanged();
    void showStickersAsEmojisChanged();
    void showStickersAsImagesChanged();
    void animateStickersChanged();
    void notificationTurnsDisplayOnChanged();
    void notificationSoundsEnabledChanged();
    void notificationSuppressContentChanged();
    void notificationFeedbackChanged();
    void notificationAlwaysShowPreviewChanged();
    void notificationOncePerHourChanged();
    void goToQuotedMessageChanged();
    void showDeleteChatChanged();
    void storageOptimizerChanged();
    void allowInlineBotLocationAccessChanged();
    void remainingInteractionHintsChanged();
    void remainingDoubleTapHintsChanged();
    void onlineOnlyModeChanged();
    void delayMessageReadChanged();
    void focusTextAreaOnChatOpenChanged();
    void highlightUnreadConversationsChanged();
    void showReactionButtonChanged();
    void sponsoredMessChanged();
    void appThemeChanged();
    void recentEmojisChanged();
    void stripChannelAdsChanged();
    void adFilterKeywordsChanged();
    void androidLookChanged();
    void smallerTextChanged();
    void keepRunningInBackgroundChanged();
    void autoplayAnimatedGifsChanged();
    void translationLanguageChanged();

private:
    QSettings settings;
};

#endif // APPSETTINGS_H
