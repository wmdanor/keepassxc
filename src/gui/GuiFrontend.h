/*
 *  Copyright (C) 2026 KeePassXC Team <team@keepassxc.org>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 or (at your option)
 *  version 3 of the License.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef KEEPASSXC_GUIFRONTEND_H
#define KEEPASSXC_GUIFRONTEND_H

#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>
#include <memory>

class QWidget;

struct GuiFrontendLaunchOptions
{
    QStringList files;
    QString keyFile;
    bool readPasswordFromStdin = false;
    bool allowScreenCapture = false;
    bool startMinimized = false;
};

struct GuiFrontendDescriptor
{
    QString id;
    QString displayName;
    std::function<std::unique_ptr<QWidget>(const GuiFrontendLaunchOptions&)> create;
};

class GuiFrontendRegistry
{
public:
    static QString classicId();

    static void registerFrontend(GuiFrontendDescriptor descriptor);
    static void unregisterFrontend(const QString& id);

    static QVector<GuiFrontendDescriptor> frontends();
    static const GuiFrontendDescriptor* find(const QString& id);
    static bool hasMultipleFrontends();

    static QString resolveId(const QString& envOverride, const QString& configuredId);
    static QString resolveId();
    static bool isOverriddenByEnv();
    static void persistId(const QString& id);
};

#endif // KEEPASSXC_GUIFRONTEND_H
