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

#ifndef KEEPASSXC_ICONPICKERDIALOG_H
#define KEEPASSXC_ICONPICKERDIALOG_H

#include "config-keepassx.h"

#include <QDialog>
#include <QUuid>

class IconDownloader;
class QImage;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QStackedWidget;
class VaultSession;

class IconPickerDialog : public QDialog
{
    Q_OBJECT

public:
    IconPickerDialog(VaultSession* session,
                     int initialIconNumber,
                     const QUuid& initialIconUuid,
                     const QString& initialUrl = {},
                     QWidget* parent = nullptr);
    ~IconPickerDialog() override;

    bool isCustomIcon() const;
    int selectedIconNumber() const;
    QUuid selectedIconUuid() const;
    bool customIconsModified() const;

    bool importCustomIconFromFile(const QString& filePath, QString* error = nullptr);
    bool importCustomIconImage(const QImage& image, const QString& name = {}, QString* error = nullptr);

private:
    void populateStandardIcons();
    void populateCustomIcons(const QUuid& selectUuid = {});
    void showStandardTab();
    void showCustomTab();
    void updatePreview();
    void uploadFromFile();
    void downloadFavicon();

    VaultSession* m_session = nullptr;
    int m_iconNumber = 0;
    QUuid m_iconUuid;
    bool m_customIconsModified = false;

    QLabel* m_previewLabel = nullptr;
    QLabel* m_selectionLabel = nullptr;
    QLabel* m_statusLabel = nullptr;
    QPushButton* m_standardTabButton = nullptr;
    QPushButton* m_customTabButton = nullptr;
    QStackedWidget* m_tabsStack = nullptr;
    QListWidget* m_standardList = nullptr;
    QListWidget* m_customList = nullptr;
    QPushButton* m_uploadButton = nullptr;
#ifdef KPXC_FEATURE_NETWORK
    QLineEdit* m_faviconUrlEdit = nullptr;
    QPushButton* m_downloadFaviconButton = nullptr;
    IconDownloader* m_downloader = nullptr;
#endif
};

#endif // KEEPASSXC_ICONPICKERDIALOG_H
