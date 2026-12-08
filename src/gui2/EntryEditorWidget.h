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

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QMap>
#include <QTimer>
#include <QWidget>

class CustomFieldsEditor;
class PasswordGeneratorPanel;
class QCheckBox;
class QComboBox;
class QDateTimeEdit;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPixmap;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QSpinBox;
class QVBoxLayout;

class EntryEditorWidget : public QWidget
{
    Q_OBJECT

public:
    EntryEditorWidget(const VaultSession::EntryDetails& details,
                      const QList<VaultSession::GroupItem>& groups,
                      const QStringList& vaultTags,
                      const QList<VaultSession::TemplateInfo>& templates,
                      bool autoSave,
                      QWidget* parent = nullptr);
    EntryEditorWidget(const QUuid& targetGroupId,
                      const QString& targetGroupName,
                      const QList<VaultSession::GroupItem>& groups,
                      const QString& defaultUserName,
                      const QStringList& vaultTags,
                      const QList<VaultSession::TemplateInfo>& templates,
                      const QString& initialTemplateId,
                      bool autoSave,
                      QWidget* parent = nullptr);

    bool isNewEntry() const;
    bool isDirty() const;
    QUuid selectedGroupId() const;
    int selectedIconNumber() const;
    QUuid selectedIconUuid() const;
    QString currentUrl() const;
    void setSelectedIcon(int iconNumber, const QUuid& iconUuid, const QPixmap& preview, bool markModified = true);
    void addAttachmentData(const QString& name, const QByteArray& data);
    VaultSession::EntryEdit buildEdit() const;

    void focusTitle();
    void focusCustomFields();
    void setError(const QString& message);
    void clearSecrets();

signals:
    void saveRequested();
    void cancelRequested();
    void iconPickRequested();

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

    struct TemplateRow
    {
        QString key;
        VaultSession::FieldType type = VaultSession::FieldType::Inline;
        QLineEdit* line = nullptr;
        QPlainTextEdit* text = nullptr;
        QCheckBox* replace = nullptr;
        QPushButton* show = nullptr;
        bool originallyProtected = false;
        bool hasValue = false;
        bool existsOnEntry = false;
    };

    void initUi(const QString& heading,
                const QString& subtitle,
                const QList<VaultSession::Field>& fields,
                const QList<VaultSession::AttachmentInfo>& attachments,
                const VaultSession::PasswordStrength& initialStrength,
                const VaultSession::TotpInfo& totp,
                const QStringList& entryTags,
                const QStringList& vaultTags,
                const QList<VaultSession::GroupItem>& groups,
                const QUuid& initialGroupId,
                bool canChangeGroup,
                const QList<VaultSession::TemplateInfo>& templates,
                const QString& initialTemplateId,
                int initialIconNumber,
                const QUuid& initialIconUuid,
                bool initialExpires,
                const QDateTime& initialExpiryTime,
                bool initialAutoTypeEnabled,
                const QString& initialAutoTypeSequence,
                const QString& effectiveAutoTypeSequence,
                bool autoSave);
    void addStandardRow(QFormLayout* form, const VaultSession::Field& field);
    void rebuildTemplateFields();
    void rebuildAttachmentsUi();
    void updateLoginFieldsVisibility();
    void updatePasswordStrengthDisplay();
    void updateTotpState();
    void syncTagButtons();
    void markDirty();

    bool m_isNew = false;
    bool m_dirty = false;
    bool m_passwordChanged = false;
    bool m_tagsChanged = false;
    bool m_templateChanged = false;
    bool m_iconChanged = false;
    bool m_expiryChanged = false;
    bool m_autoTypeChanged = false;
    bool m_hasLoginValues = false;
    int m_iconNumber = 0;
    QUuid m_iconUuid;
    QUuid m_initialGroupId;
    QString m_defaultUserName;
    QString m_selectedTemplateId;
    QList<VaultSession::TemplateInfo> m_templates;
    QList<VaultSession::AttachmentInfo> m_existingAttachments;
    QMap<QString, QByteArray> m_stagedAttachmentsAdd;
    QStringList m_stagedAttachmentsRemove;
    QHash<QString, VaultSession::Field> m_initialCustomFields;
    QHash<QString, VaultSession::Field> m_initialTemplateFields;
    QHash<QString, QString> m_draftTemplateValues;
    VaultSession::PasswordStrength m_initialStrength;
    QStringList m_initialTags;

    QScrollArea* m_scroll = nullptr;
    QLabel* m_errorLabel = nullptr;
    QPushButton* m_iconButton = nullptr;
    QComboBox* m_groupCombo = nullptr;
    QComboBox* m_templateCombo = nullptr;
    QWidget* m_templateFieldsHost = nullptr;
    QFormLayout* m_templateFieldsLayout = nullptr;
    QList<TemplateRow> m_templateRows;
    QCheckBox* m_showLoginFields = nullptr;
    QWidget* m_loginContainer = nullptr;
    QList<StandardRow> m_standardRows;
    QLineEdit* m_title = nullptr;
    QLineEdit* m_userName = nullptr;
    QLineEdit* m_password = nullptr;
    QLineEdit* m_url = nullptr;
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
    QPushButton* m_pasteTotpUri = nullptr;
    QComboBox* m_totpType = nullptr;
    QWidget* m_totpCustomGroup = nullptr;
    QSpinBox* m_totpDigits = nullptr;
    QSpinBox* m_totpStep = nullptr;
    QComboBox* m_totpAlgorithm = nullptr;
    QLabel* m_totpUriHint = nullptr;

    QCheckBox* m_expiresCheck = nullptr;
    QDateTimeEdit* m_expiryDateTime = nullptr;
    QCheckBox* m_autoTypeEnabled = nullptr;
    QLineEdit* m_autoTypeSequence = nullptr;
    QLineEdit* m_tagsEdit = nullptr;
    QList<QPushButton*> m_tagButtons;
    CustomFieldsEditor* m_customFields = nullptr;
    QWidget* m_attachmentsListHost = nullptr;
    QVBoxLayout* m_attachmentsListLayout = nullptr;
    QPushButton* m_addAttachmentButton = nullptr;
    QTimer m_strengthTimer;
    QString m_lastStrengthQuality;
};

#endif // KEEPASSXC_ENTRYEDITORWIDGET_H
