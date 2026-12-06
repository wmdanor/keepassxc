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

#include "ClassicBridge.h"

#include "config-keepassx.h"
#include "core/Config.h"
#include "core/Database.h"
#include "core/Group.h"
#include "core/Merger.h"
#include "format/CsvExporter.h"
#include "gui/AboutDialog.h"
#include "gui/ApplicationSettingsWidget.h"
#include "gui/FileDialog.h"
#include "gui/Icons.h"
#include "gui/MessageBox.h"
#include "gui/dbsettings/DatabaseSettingsDialog.h"
#include "gui/export/ExportDialog.h"
#include "gui/reports/ReportsDialog.h"
#include "gui/wizard/ImportWizard.h"
#include "gui/wizard/NewDatabaseWizard.h"
#include "keeshare/SettingsWidgetKeeShare.h"
#ifdef KPXC_FEATURE_SSHAGENT
#include "sshagent/AgentSettingsPage.h"
#endif

#include <QDialog>
#include <QFile>
#include <QTimer>
#include <QVBoxLayout>

namespace
{
    class BridgeKeeShareSettingsPage final : public ISettingsPage
    {
    public:
        QString name() override
        {
            return QObject::tr("KeeShare");
        }

        QIcon icon() override
        {
            return icons()->icon(QStringLiteral("preferences-system-network-sharing"));
        }

        QWidget* createWidget() override
        {
            return new SettingsWidgetKeeShare();
        }

        void loadSettings(QWidget* widget) override
        {
            if (auto* settingsWidget = qobject_cast<SettingsWidgetKeeShare*>(widget)) {
                settingsWidget->loadSettings();
            }
        }

        void saveSettings(QWidget* widget) override
        {
            if (auto* settingsWidget = qobject_cast<SettingsWidgetKeeShare*>(widget)) {
                settingsWidget->saveSettings();
            }
        }
    };

    bool confirmPlaintextExport(QWidget* parent)
    {
        const auto ans = MessageBox::question(
            parent,
            QObject::tr("Export Confirmation"),
            QObject::tr("You are about to export your database to an unencrypted file. This will leave your "
                        "passwords and sensitive information vulnerable! Are you sure you want to continue?"),
            MessageBox::Yes | MessageBox::No,
            MessageBox::No);
        return ans == MessageBox::Yes;
    }
} // namespace

namespace ClassicBridge
{
    QDialog* createApplicationSettingsDialog(QWidget* parent,
                                             std::function<void()> onSettingsApplied,
                                             std::function<void(const QString&)> onRestartRequested)
    {
        auto* dialog = new QDialog(parent);
        dialog->setObjectName(QStringLiteral("classicAppSettingsDialog"));
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle(QObject::tr("Application Settings"));
        dialog->resize(920, 660);
        QObject::connect(dialog, &QDialog::finished, dialog, &QObject::deleteLater);

        auto* layout = new QVBoxLayout(dialog);
        layout->setContentsMargins(0, 0, 0, 0);

        auto* widget = new ApplicationSettingsWidget(dialog);
#ifdef KPXC_FEATURE_SSHAGENT
        widget->addSettingsPage(new AgentSettingsPage());
#endif
        widget->addSettingsPage(new BridgeKeeShareSettingsPage());
        widget->loadSettings();
        layout->addWidget(widget);

        QObject::connect(widget, &ApplicationSettingsWidget::accepted, dialog, [dialog, onSettingsApplied] {
            if (config()->hasAccessError()) {
                return;
            }
            if (onSettingsApplied) {
                onSettingsApplied();
            }
            dialog->accept();
        });
        QObject::connect(widget, &ApplicationSettingsWidget::settingsReset, dialog, [onSettingsApplied] {
            if (onSettingsApplied) {
                onSettingsApplied();
            }
        });
        QObject::connect(widget,
                         &ApplicationSettingsWidget::restartRequested,
                         parent,
                         [parent, onRestartRequested](const QString& message) {
                             QTimer::singleShot(0, parent, [onRestartRequested, message] {
                                 if (onRestartRequested) {
                                     onRestartRequested(message);
                                 }
                             });
                         });
        QObject::connect(widget, &ApplicationSettingsWidget::rejected, dialog, &QDialog::reject);
        return dialog;
    }

    QDialog* createDatabaseSettingsDialog(QWidget* parent,
                                          const QSharedPointer<Database>& db,
                                          int initialPage,
                                          int securityTab,
                                          std::function<void(bool)> onFinished)
    {
        if (!db) {
            return nullptr;
        }
        auto* dialog = new QDialog(parent);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle(QObject::tr("Database Settings"));
        dialog->resize(940, 680);
        QObject::connect(dialog, &QDialog::finished, dialog, &QObject::deleteLater);

        auto* layout = new QVBoxLayout(dialog);
        layout->setContentsMargins(0, 0, 0, 0);

        auto* settings = new DatabaseSettingsDialog(dialog);
        settings->load(db);
        if (initialPage == 1) {
            settings->showDatabaseKeySettings(securityTab);
        }
        layout->addWidget(settings);

        QObject::connect(settings, &DatabaseSettingsDialog::editFinished, dialog, [dialog, onFinished](bool accepted) {
            if (onFinished) {
                onFinished(accepted);
            }
            if (accepted) {
                dialog->accept();
            } else {
                dialog->reject();
            }
        });
        return dialog;
    }

    QDialog* createReportsDialog(QWidget* parent, const QSharedPointer<Database>& db, std::function<void()> onFinished)
    {
        if (!db) {
            return nullptr;
        }
        auto* dialog = new QDialog(parent);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setWindowTitle(QObject::tr("Database Reports"));
        dialog->resize(960, 680);
        QObject::connect(dialog, &QDialog::finished, dialog, &QObject::deleteLater);

        auto* layout = new QVBoxLayout(dialog);
        layout->setContentsMargins(0, 0, 0, 0);

        auto* reports = new ReportsDialog(dialog);
        reports->load(db);
        layout->addWidget(reports);

        QObject::connect(reports, &ReportsDialog::editFinished, dialog, &QDialog::accept);
        if (onFinished) {
            QObject::connect(dialog, &QDialog::finished, dialog, [onFinished](int) { onFinished(); });
        }
        return dialog;
    }

    QSharedPointer<Database> runNewDatabaseWizard(QWidget* parent)
    {
        NewDatabaseWizard wizard(parent);
        if (wizard.exec() != QDialog::Accepted) {
            return {};
        }

        auto db = wizard.takeDatabase();
        if (!db || !db->key() || !db->kdf()) {
            MessageBox::critical(parent,
                                 QObject::tr("Database creation error"),
                                 QObject::tr("The created database has no key or KDF, refusing to save it."));
            return {};
        }
        return db;
    }

    QSharedPointer<Database> runImportWizard(QWidget* parent)
    {
        ImportWizard wizard(parent);
        if (wizard.exec() != QDialog::Accepted) {
            return {};
        }

        auto db = wizard.database();
        if (!db) {
            return {};
        }

        if (wizard.importIntoType() == ImportWizard::TEMPORARY_DATABASE) {
            db->markAsModified();
            return db;
        }

        auto newDb = runNewDatabaseWizard(parent);
        if (!newDb) {
            return {};
        }

        Merger merger(db.data(), newDb.data());
        merger.setSkipDatabaseCustomData(true);
        merger.merge();
        newDb->rootGroup()->setName(db->rootGroup()->name());
        newDb->rootGroup()->setNotes(db->rootGroup()->notes());
        newDb->markAsModified();
        return newDb;
    }

    bool exportDatabaseCsv(QWidget* parent, const QSharedPointer<Database>& db, QString* error)
    {
        if (error) {
            error->clear();
        }
        if (!db || !confirmPlaintextExport(parent)) {
            return false;
        }

        const auto fileName = fileDialog()->getSaveFileName(parent,
                                                            QObject::tr("Export database to CSV file"),
                                                            FileDialog::getLastDir(QStringLiteral("csv")),
                                                            QStringLiteral("%1 (*.csv)").arg(QObject::tr("CSV file")));
        if (fileName.isEmpty()) {
            return false;
        }

        FileDialog::saveLastDir(QStringLiteral("csv"), fileName, true);
        CsvExporter csvExporter;
        if (!csvExporter.exportDatabase(fileName, db)) {
            if (error) {
                *error = QObject::tr("Writing the CSV file failed: %1").arg(csvExporter.errorString());
            }
            return false;
        }
        return true;
    }

    void
    exportDatabaseHtml(QWidget* parent, const QSharedPointer<Database>& db, std::function<void(const QString&)> onError)
    {
        if (!db) {
            return;
        }
        auto* exportDialog = new ExportDialog(db, parent);
        if (onError) {
            QObject::connect(exportDialog, &ExportDialog::exportFailed, exportDialog, [onError](const QString& reason) {
                onError(reason);
            });
        }
        exportDialog->open();
    }

    bool exportDatabaseXml(QWidget* parent, const QSharedPointer<Database>& db, QString* error)
    {
        if (error) {
            error->clear();
        }
        if (!db || !confirmPlaintextExport(parent)) {
            return false;
        }

        const auto fileName = fileDialog()->getSaveFileName(parent,
                                                            QObject::tr("Export database to XML file"),
                                                            FileDialog::getLastDir(QStringLiteral("xml")),
                                                            QStringLiteral("%1 (*.xml)").arg(QObject::tr("XML file")));
        if (fileName.isEmpty()) {
            return false;
        }

        FileDialog::saveLastDir(QStringLiteral("xml"), fileName, true);
        QByteArray xmlData;
        QString extractError;
        if (!db->extract(xmlData, &extractError)) {
            if (error) {
                *error = QObject::tr("Writing the XML file failed: %1").arg(extractError);
            }
            return false;
        }

        QFile file(fileName);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (error) {
                *error = QObject::tr("Writing the XML file failed: %1").arg(file.errorString());
            }
            return false;
        }
        if (file.write(xmlData) != xmlData.size()) {
            if (error) {
                *error = QObject::tr("Writing the XML file failed: %1").arg(file.errorString());
            }
            return false;
        }
        return true;
    }

    QDialog* createAboutDialog(QWidget* parent)
    {
        auto* dialog = new AboutDialog(parent);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        return dialog;
    }
} // namespace ClassicBridge
