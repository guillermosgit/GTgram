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

#include "backgroundmanager.h"
#include "dbusinterface.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QPlatformSurfaceEvent>
#include <QTimer>

#define DEBUG_MODULE BackgroundManager
#include "debuglog.h"

BackgroundManager::BackgroundManager(AppSettings *appSettings, TDLibWrapper *tdLibWrapper, QObject *parent)
    : QObject(parent)
    , appSettings(appSettings)
    , tdLibWrapper(tdLibWrapper)
    , view(nullptr)
{
    connect(appSettings, &AppSettings::keepRunningInBackgroundChanged, this, &BackgroundManager::updateQuitOnClose);
    connect(tdLibWrapper, &TDLibWrapper::authorizationStateChanged, this, &BackgroundManager::updateQuitOnClose);
    updateQuitOnClose();
}

bool BackgroundManager::activateRunningInstance()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.interface() || !bus.interface()->isServiceRegistered(INTERFACE_NAME)) {
        return false;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(INTERFACE_NAME, PATH_NAME,
        QStringLiteral("org.freedesktop.Application"), QStringLiteral("Activate"));
    call << QVariantMap();
    const QDBusMessage reply = bus.call(call, QDBus::Block, 5000);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        WARN("The running instance does not answer:" << reply.errorMessage());
        return false;
    }
    WARN("GTgram is already running: showing its window");
    return true;
}

void BackgroundManager::setView(QWindow *view)
{
    this->view = view;
    connect(view, &QWindow::visibleChanged, this, &BackgroundManager::handleVisibleChanged);
    view->installEventFilter(this);
}

void BackgroundManager::quit()
{
    LOG("Quitting");
    if (view) {
        view->hide();
    }
    // Leaving a chat saves its draft
    emit windowClosed();
    QTimer::singleShot(200, tdLibWrapper, &TDLibWrapper::closeAndExit);
}

void BackgroundManager::updateQuitOnClose()
{
    // Nobody is notified of anything before the login, so just quit then
    const bool keepRunning = appSettings->keepRunningInBackground()
        && tdLibWrapper->getAuthorizationState() == TDLibWrapper::AuthorizationReady;
    LOG("Keep running without a window:" << keepRunning);
    QGuiApplication::setQuitOnLastWindowClosed(!keepRunning);
}

void BackgroundManager::handleVisibleChanged(bool visible)
{
    // Not visible isn't closed: the compositor also hides the window when the
    // display goes off, during a call at the ear for example.
    tdLibWrapper->setWindowClosed(!visible);
}

bool BackgroundManager::eventFilter(QObject *watched, QEvent *event)
{
    // Closing destroys the platform window, hiding keeps it
    if (watched == view && event->type() == QEvent::PlatformSurface
            && static_cast<QPlatformSurfaceEvent *>(event)->surfaceEventType()
                == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed
            && !QGuiApplication::quitOnLastWindowClosed()) {
        // Not while Qt is still busy closing the window
        QTimer::singleShot(0, this, &BackgroundManager::handleWindowClosed);
    }
    return QObject::eventFilter(watched, event);
}

void BackgroundManager::handleWindowClosed()
{
    if (!view->handle()) {
        LOG("Window closed, running on in the background");
        emit windowClosed();
    }
}
