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

#ifndef KEEPASSXC_GUI2_TEMPLATEEDITORDIALOG_H
#define KEEPASSXC_GUI2_TEMPLATEEDITORDIALOG_H

#include "core/VaultSession.h"

#include <QDialog>
#include <QList>
#include <QString>
#include <QUuid>

class QComboBox;
class QEvent;
class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QScrollArea;
class QToolButton;
class QVBoxLayout;

class TemplateEditorDialog : public QDialog
{
    Q_OBJECT

public:
    explicit TemplateEditorDialog(VaultSession* session,
                                  const VaultSession::TemplateDefinitionEdit& initialEdit,
                                  const QString& heading,
                                  const QString& subtitle = {},
                                  const QString& saveButtonText = {},
                                  QWidget* parent = nullptr);

    VaultSession::TemplateDefinitionEdit templateEdit() const;
    bool customIconsModified() const;

protected:
    void changeEvent(QEvent* event) override;

private:
    struct FieldRowWidgets
    {
        QFrame* frame = nullptr;
        QToolButton* upButton = nullptr;
        QToolButton* downButton = nullptr;
        QToolButton* removeButton = nullptr;
        QLineEdit* labelEdit = nullptr;
        QComboBox* typeCombo = nullptr;
        QLineEdit* defaultEdit = nullptr;
        QLabel* metaLabel = nullptr;
        QString originalKey;
        bool custom = true;
        bool isDivider = false;
    };

    void chooseIcon();
    void updateIconPreview();
    void rebuildStandardMenu();
    void addFieldRow(const VaultSession::TemplateField& field, bool focusLabel);
    void moveRow(QFrame* frame, int delta);
    void removeRow(QFrame* frame);
    void refreshRowControls();
    void updateTypeDependentUi(int index);
    bool validateInput(VaultSession::TemplateDefinitionEdit& outEdit, QString* error) const;
    void saveClicked();
    void applyThemeStyles();

    VaultSession* m_session = nullptr;
    int m_iconNumber = 0;
    QUuid m_iconUuid;
    bool m_customIconsModified = false;

    QPushButton* m_iconButton = nullptr;
    QLineEdit* m_nameEdit = nullptr;
    QPlainTextEdit* m_notesEdit = nullptr;
    QLabel* m_errorLabel = nullptr;
    QLabel* m_fieldCountLabel = nullptr;
    QPushButton* m_addStandardButton = nullptr;
    QMenu* m_standardMenu = nullptr;
    QScrollArea* m_fieldsScroll = nullptr;
    QWidget* m_fieldsHost = nullptr;
    QVBoxLayout* m_fieldsLayout = nullptr;
    QLabel* m_emptyFieldsHint = nullptr;
    QPushButton* m_cancelButton = nullptr;
    QPushButton* m_saveButton = nullptr;

    QList<FieldRowWidgets> m_rows;
    VaultSession::TemplateDefinitionEdit m_result;
};

class TemplateManagerDialog : public QDialog
{
    Q_OBJECT

public:
    explicit TemplateManagerDialog(VaultSession* session, QWidget* parent = nullptr);

    bool customIconsModified() const;
    QString selectedTemplateId() const;

signals:
    void templatesChanged();
    void useTemplateRequested(const QString& templateId);

protected:
    void changeEvent(QEvent* event) override;

private:
    void refreshTemplates(const QString& selectTemplateId = {});
    void updateButtons();
    void createNewTemplate();
    void editSelectedTemplate();
    void duplicateSelectedTemplate();
    void deleteSelectedTemplate();
    void useSelectedTemplate();
    void applyThemeStyles();
    std::optional<VaultSession::TemplateInfo> currentTemplate() const;

    VaultSession* m_session = nullptr;
    bool m_customIconsModified = false;
    QList<VaultSession::TemplateInfo> m_templates;

    QListWidget* m_list = nullptr;
    QLabel* m_hintLabel = nullptr;
    QPushButton* m_newButton = nullptr;
    QPushButton* m_useButton = nullptr;
    QPushButton* m_editButton = nullptr;
    QPushButton* m_duplicateButton = nullptr;
    QPushButton* m_deleteButton = nullptr;
    QPushButton* m_closeButton = nullptr;
};

#endif // KEEPASSXC_GUI2_TEMPLATEEDITORDIALOG_H
