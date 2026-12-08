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

#include "ModernFrontend.h"

#include "ModernWindow.h"
#include "cli/Utils.h"
#include "gui/GuiFrontend.h"

#include <QCoreApplication>
#include <QIODevice>
#include <QTextStream>

void registerModernFrontend()
{
    GuiFrontendRegistry::registerFrontend(
        {QStringLiteral("modern"),
         QCoreApplication::translate("GuiFrontend", "Modern"),
         [](const GuiFrontendLaunchOptions& options) -> std::unique_ptr<QWidget> {
             auto modernWindow = std::make_unique<ModernWindow>(options.allowScreenCapture);
             if (!options.files.isEmpty()) {
                 QString password;
                 if (options.readPasswordFromStdin) {
                     QTextStream out(stdout, QIODevice::WriteOnly);
                     out << QObject::tr("Database password: ") << Qt::flush;
                     password = Utils::getPassword();
                 }
                 modernWindow->openDatabase(options.files.first(), password, options.keyFile);
             } else {
                 modernWindow->restoreLastDatabase();
             }

             if (options.startMinimized) {
                 modernWindow->minimizeOrHide();
             } else {
                 modernWindow->bringToFront();
             }
             return modernWindow;
         }});
}
