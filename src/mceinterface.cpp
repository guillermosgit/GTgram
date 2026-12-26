/*
    Copyright (C) 2020 Slava Monich et al.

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

#include "mceinterface.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QTimer>

#define DEBUG_MODULE MceInterface
#include "debuglog.h"

MceInterface::MceInterface(QObject *parent) :
    QDBusInterface("com.nokia.mce", "/com/nokia/mce/request", "com.nokia.mce.request",
    QDBusConnection::systemBus(), parent)
{
}

void MceInterface::ledPatternActivate(const QString &pattern)
{
    LOG("Activating pattern" << pattern);
    call(QStringLiteral("req_led_pattern_activate"), pattern);
}

void MceInterface::ledPatternDeactivate(const QString &pattern)
{
    LOG("Deactivating pattern" << pattern);
    call(QStringLiteral("req_led_pattern_deactivate"), pattern);
}

void MceInterface::displayCancelBlankingPause()
{
    LOG("Enabling display blanking");
    call(QStringLiteral("req_display_cancel_blanking_pause"));
}

void MceInterface::displayBlankingPause()
{
    LOG("Disabling display blanking");
    call(QStringLiteral("req_display_blanking_pause"));
}

void MceInterface::displayOn()
{
    LOG("Turning display on");
    call(QStringLiteral("req_display_state_on"));
}

void MceInterface::displayOff()
{
    LOG("Turning display off");
    call(QStringLiteral("req_display_state_off"));
}

void MceInterface::cpuKeepaliveStart()
{
    call(QStringLiteral("req_cpu_keepalive_start"));
}

void MceInterface::cpuKeepaliveStop()
{
    call(QStringLiteral("req_cpu_keepalive_stop"));
}

void MceInterface::tklockUnlock()
{
    LOG("Unlocking touchscreen lock");
    call(QStringLiteral("req_tklock_mode_change"), QStringLiteral("unlocked"));
}

void MceInterface::tklockUnlockWhenDisplayOn(int maxWaitMs)
{
    // Try right away - if the display is already on this is all that's needed.
    QDBusReply<QString> now = call(QStringLiteral("get_display_status"));
    if (now.isValid() && (now.value() == QLatin1String("on") || now.value() == QLatin1String("dimmed"))) {
        tklockUnlock();
        return;
    }

    QTimer *timer = new QTimer(this);
    timer->setInterval(200);
    connect(timer, &QTimer::timeout, this, [this, timer, maxWaitMs, elapsed = 0]() mutable {
        elapsed += timer->interval();
        QDBusReply<QString> reply = call(QStringLiteral("get_display_status"));
        const QString status = reply.isValid() ? reply.value() : QString();
        if (status == QLatin1String("on") || status == QLatin1String("dimmed")) {
            LOG("Display on after" << elapsed << "ms, lifting tklock");
            tklockUnlock();
            timer->stop();
            timer->deleteLater();
        } else if (elapsed >= maxWaitMs) {
            LOG("Display still" << status << "after" << elapsed << "ms, giving up on tklock");
            timer->stop();
            timer->deleteLater();
        }
    });
    timer->start();
}

void MceInterface::callStateChange(const QString &state, const QString &type)
{
    QDBusMessage reply = call(QStringLiteral("req_call_state_change"), state, type);
    bool accepted = false;
    if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
        accepted = reply.arguments().first().toBool();
    }
    LOG("Call state change requested:" << state << type << "accepted:" << accepted
        << (reply.type() == QDBusMessage::ErrorMessage ? reply.errorMessage() : QString()));
}
