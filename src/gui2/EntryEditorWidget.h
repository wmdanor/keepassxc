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

#ifndef KEEPASSXC_ENTRYEDITORWIDGET_H
#define KEEPASSXC_ENTRYEDITORWIDGET_H

#include "core/VaultSession.h"

#include <QList>
#include <QWidget>

class CustomFieldsEditor;
class PasswordGeneratorPanel;
class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QSpinBox;

class EntryEditorWidget : public QWidget
{
    Q_OBJECT

public:
    EntryEditorWidget(const VaultSession::EntryDetails& details,
                      const QStringList& vaultTags,
                      bool autoSave,
                      QWidget* parent = nullptr);
    EntryEditorWidget(const QString& targetGroupName,
                      const QString& defaultUserName,
                      const QStringList& vaultTags,
                      bool autoSave,
                      QWidget* parent = nullptr);

    bool isNewEntry() const;
    bool isDirty() const;
    VaultSession::EntryEdit buildEdit() const;

    void focusTitle();
    void focusCustomFields();
    void setError(const QString& message);
    void clearSecrets();

signals:
    void saveRequested();
    void cancelRequested();

private:
    struct StandardRow
    {
        QString key;
        QLineEdit* line = nullptr;
        QPlainTextEdit* text = nullptr;
        QCheckBox* replace = nullptr;
        bool protectedValue = false;
        bool hasValue = false;
    };

    void initUi(const QString& heading,
                const QString& subtitle,
                const QList<VaultSession::Field>& fields,
                const VaultSession::PasswordStrength& initialStrength,
                const VaultSession::TotpInfo& totp,
                const QStringList& entryTags,
                const QStringList& vaultTags,
                bool autoSave);
    void addStandardRow(QFormLayout* form, const VaultSession::Field& field);
    void updatePasswordStrengthDisplay();
    void updateTotpState();
    void syncTagButtons();
    void markDirty();

    bool m_isNew = false;
    bool m_dirty = false;
    bool m_passwordChanged = false;
    bool m_tagsChanged = false;
    VaultSession::PasswordStrength m_initialStrength;
    QStringList m_initialTags;

    QScrollArea* m_scroll = nullptr;
    QLabel* m_errorLabel = nullptr;
    QList<StandardRow> m_standardRows;
    QLineEdit* m_title = nullptr;
    QLineEdit* m_password = nullptr;
    QCheckBox* m_replacePassword = nullptr;
    QPushButton* m_showPassword = nullptr;
    QPushButton* m_generateToggle = nullptr;
    QProgressBar* m_strengthBar = nullptr;
    QLabel* m_strengthLabel = nullptr;
    PasswordGeneratorPanel* m_generator = nullptr;

    QCheckBox* m_addTotp = nullptr;
    QCheckBox* m_replaceTotp = nullptr;
    QCheckBox* m_removeTotp = nullptr;
    QWidget* m_totpDrawer = nullptr;
    QLineEdit* m_totpSecret = nullptr;
    QPushButton* m_showTotpSecret = nullptr;
    QComboBox* m_totpType = nullptr;
    QWidget* m_totpCustomGroup = nullptr;
    QSpinBox* m_totpDigits = nullptr;
    QSpinBox* m_totpStep = nullptr;
    QComboBox* m_totpAlgorithm = nullptr;
    QLabel* m_totpUriHint = nullptr;

    QLineEdit* m_tagsEdit = nullptr;
    QList<QPushButton*> m_tagButtons;
    CustomFieldsEditor* m_customFields = nullptr;
};

#endif // KEEPASSXC_ENTRYEDITORWIDGET_H
