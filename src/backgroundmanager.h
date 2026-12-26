/*
    Copyright (C) 2026 GTgram contributors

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

#ifndef BACKGROUNDMANAGER_H
#define BACKGROUNDMANAGER_H

#include <QObject>
#include <QWindow>

#include "appsettings.h"
#include "tdlibwrapper.h"

// "Keep running in the background" (Settings > Behavior): closing the window on
// the home screen does not end the process, so TDLib stays connected and
// NotificationManager goes on showing notifications. The icon (see
// ApplicationDBusAdaptor), a notification, a share or a call shows the window
// again.
class BackgroundManager : public QObject
{
    Q_OBJECT

public:
    BackgroundManager(AppSettings *appSettings, TDLibWrapper *tdLibWrapper, QObject *parent = nullptr);

    // Returns false if there is no running instance (or it doesn't answer)
    static bool activateRunningInstance();

    void setView(QWindow *view);

    // Ends the process although "keep running" is on
    Q_INVOKABLE void quit();

signals:
    void windowClosed();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void updateQuitOnClose();
    void handleVisibleChanged(bool visible);
    void handleWindowClosed();

private:
    AppSettings *appSettings;
    TDLibWrapper *tdLibWrapper;
    QWindow *view;
};

#endif // BACKGROUNDMANAGER_H
