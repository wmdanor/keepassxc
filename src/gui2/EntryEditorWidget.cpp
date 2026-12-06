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

#include "EntryEditorWidget.h"

#include "CustomFieldsEditor.h"
#include "PasswordGeneratorPanel.h"
#include "core/EntryAttributes.h"
#include "gui/Icons.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace
{
    class FlowLayout : public QLayout
    {
    public:
        explicit FlowLayout(int hSpacing = 6, int vSpacing = 6, QWidget* parent = nullptr)
            : QLayout(parent)
            , m_hSpace(hSpacing)
            , m_vSpace(vSpacing)
        {
        }

        ~FlowLayout() override
        {
            QLayoutItem* item = nullptr;
            while ((item = takeAt(0)) != nullptr) {
                delete item;
            }
        }

        void addItem(QLayoutItem* item) override
        {
            m_items.append(item);
        }

        int count() const override
        {
            return m_items.size();
        }

        QLayoutItem* itemAt(int index) const override
        {
            return m_items.value(index);
        }

        QLayoutItem* takeAt(int index) override
        {
            if (index >= 0 && index < m_items.size()) {
                return m_items.takeAt(index);
            }
            return nullptr;
        }

        Qt::Orientations expandingDirections() const override
        {
            return {};
        }

        bool hasHeightForWidth() const override
        {
            return true;
        }

        int heightForWidth(int width) const override
        {
            return doLayout(QRect(0, 0, width, 0), true);
        }

        void setGeometry(const QRect& rect) override
        {
            QLayout::setGeometry(rect);
            doLayout(rect, false);
        }

        QSize sizeHint() const override
        {
            return minimumSize();
        }

        QSize minimumSize() const override
        {
            QSize size;
            for (const auto* item : m_items) {
                size = size.expandedTo(item->minimumSize());
            }
            const auto margins = contentsMargins();
            size += QSize(margins.left() + margins.right(), margins.top() + margins.bottom());
            return size;
        }

    private:
        int doLayout(const QRect& rect, bool testOnly) const
        {
            int left = 0;
            int top = 0;
            int right = 0;
            int bottom = 0;
            getContentsMargins(&left, &top, &right, &bottom);
            const auto effectiveRect = rect.adjusted(left, top, -right, -bottom);
            int x = effectiveRect.x();
            int y = effectiveRect.y();
            int lineHeight = 0;

            for (auto* item : m_items) {
                const auto itemSize = item->sizeHint();
                int nextX = x + itemSize.width() + m_hSpace;
                if (nextX - m_hSpace > effectiveRect.right() && lineHeight > 0) {
                    x = effectiveRect.x();
                    y += lineHeight + m_vSpace;
                    nextX = x + itemSize.width() + m_hSpace;
                    lineHeight = 0;
                }
                if (!testOnly) {
                    item->setGeometry(QRect(QPoint(x, y), itemSize));
                }
                x = nextX;
                lineHeight = std::max(lineHeight, itemSize.height());
            }
            return y + lineHeight - rect.y() + bottom;
        }

        QList<QLayoutItem*> m_items;
        int m_hSpace;
        int m_vSpace;
    };

    QLabel* makeLabel(const QString& text, QWidget* parent, const QString& role = {})
    {
        auto* widget = new QLabel(text, parent);
        widget->setTextFormat(Qt::PlainText);
        widget->setWordWrap(true);
        if (!role.isEmpty()) {
            widget->setProperty("role", role);
        }
        return widget;
    }

    QStringList parseTagsText(const QString& raw)
    {
        static const QRegularExpression splitter(QStringLiteral("[,;\\t]"));
        QStringList result;
        for (const auto& part : raw.split(splitter, Qt::SkipEmptyParts)) {
            const auto trimmed = part.trimmed();
            if (!trimmed.isEmpty() && !result.contains(trimmed)) {
                result.append(trimmed);
            }
        }
        return result;
    }

    QList<VaultSession::Field> defaultNewFields(const QString& defaultUserName)
    {
        return {
            {EntryAttributes::TitleKey, EntryAttributes::TitleKey, {}, false, false, false, false},
            {EntryAttributes::UserNameKey,
             EntryEditorWidget::tr("Username"),
             defaultUserName,
             false,
             !defaultUserName.isEmpty(),
             false,
             false},
            {EntryAttributes::PasswordKey, EntryAttributes::PasswordKey, {}, true, false, false, false},
            {EntryAttributes::URLKey, EntryAttributes::URLKey, {}, false, false, false, false},
            {EntryAttributes::NotesKey, EntryAttributes::NotesKey, {}, false, false, false, false},
        };
    }

    QString totpSummary(const VaultSession::TotpInfo& totp)
    {
        if (!totp.valid) {
            return EntryEditorWidget::tr("Configured (invalid)");
        }
        if (totp.steam) {
            return EntryEditorWidget::tr("Configured (Steam, %1s)").arg(totp.step);
        }
        return EntryEditorWidget::tr("Configured (%1 digits, %2s)").arg(totp.digits).arg(totp.step);
    }
} // namespace

EntryEditorWidget::EntryEditorWidget(const VaultSession::EntryDetails& details,
                                     const QStringList& vaultTags,
                                     bool autoSave,
                                     QWidget* parent)
    : QWidget(parent)
    , m_isNew(false)
    , m_initialStrength(details.passwordStrength)
    , m_initialTags(details.tags)
{
    const auto subtitle = details.templateName.isEmpty() ? QString() : tr("Template · %1").arg(details.templateName);
    initUi(tr("Edit entry"),
           subtitle,
           details.fields,
           details.passwordStrength,
           details.totp,
           details.tags,
           vaultTags,
           autoSave);
}

EntryEditorWidget::EntryEditorWidget(const QString& targetGroupName,
                                     const QString& defaultUserName,
                                     const QStringList& vaultTags,
                                     bool autoSave,
                                     QWidget* parent)
    : QWidget(parent)
    , m_isNew(true)
{
    const auto subtitle = targetGroupName.isEmpty() ? QString() : tr("Group · %1").arg(targetGroupName);
    initUi(tr("New entry"), subtitle, defaultNewFields(defaultUserName), {}, {}, {}, vaultTags, autoSave);
}

void EntryEditorWidget::initUi(const QString& heading,
                               const QString& subtitle,
                               const QList<VaultSession::Field>& fields,
                               const VaultSession::PasswordStrength& initialStrength,
                               const VaultSession::TotpInfo& totp,
                               const QStringList& entryTags,
                               const QStringList& vaultTags,
                               bool autoSave)
{
    m_initialStrength = initialStrength;

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(8);

    auto* headerPanel = new QWidget(this);
    auto* headerLayout = new QHBoxLayout(headerPanel);
    headerLayout->setContentsMargins(20, 12, 16, 4);

    auto* titleBlock = new QVBoxLayout;
    titleBlock->setSpacing(2);
    titleBlock->addWidget(makeLabel(heading, headerPanel, QStringLiteral("entryTitle")));
    if (!subtitle.isEmpty()) {
        titleBlock->addWidget(makeLabel(subtitle, headerPanel, QStringLiteral("infoText")));
    }
    headerLayout->addLayout(titleBlock, 1);

    auto* cancelButton = new QPushButton(tr("Cancel"), headerPanel);
    cancelButton->setObjectName(QStringLiteral("editorCancel"));
    cancelButton->setIcon(icons()->icon(QStringLiteral("dialog-close")));
    cancelButton->setProperty("role", QStringLiteral("subtleAction"));
    auto* saveButton = new QPushButton(autoSave ? tr("Save") : tr("Apply"), headerPanel);
    saveButton->setObjectName(QStringLiteral("editorSave"));
    saveButton->setIcon(icons()->icon(QStringLiteral("document-save")));
    saveButton->setProperty("role", QStringLiteral("primaryAction"));
    saveButton->setDefault(true);
    headerLayout->addWidget(cancelButton);
    headerLayout->addWidget(saveButton);
    root->addWidget(headerPanel);

    m_errorLabel = makeLabel({}, this);
    m_errorLabel->setObjectName(QStringLiteral("editorError"));
    m_errorLabel->setContentsMargins(20, 0, 16, 0);
    m_errorLabel->setVisible(false);
    root->addWidget(m_errorLabel);

    m_scroll = new QScrollArea(this);
    m_scroll->setObjectName(QStringLiteral("detailScroll"));
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    if (m_scroll->viewport()) {
        m_scroll->viewport()->setObjectName(QStringLiteral("detailViewport"));
    }
    auto* panel = new QWidget(m_scroll);
    panel->setObjectName(QStringLiteral("entryDetails"));
    auto* body = new QVBoxLayout(panel);
    body->setContentsMargins(20, 8, 16, 16);
    body->setSpacing(12);

    auto* fieldsCard = new QFrame(panel);
    fieldsCard->setObjectName(QStringLiteral("fieldCard"));
    auto* fieldsCardLayout = new QVBoxLayout(fieldsCard);
    fieldsCardLayout->setContentsMargins(14, 12, 14, 14);
    fieldsCardLayout->setSpacing(10);
    fieldsCardLayout->addWidget(makeLabel(tr("ENTRY FIELDS"), fieldsCard, QStringLiteral("sectionHeader")));

    auto* formHost = new QWidget(fieldsCard);
    auto* form = new QFormLayout(formHost);
    form->setContentsMargins(0, 0, 0, 0);
    form->setFormAlignment(Qt::AlignTop);
    form->setRowWrapPolicy(QFormLayout::WrapAllRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    for (const auto& field : fields) {
        if (!field.custom && field.key != EntryAttributes::NotesKey) {
            addStandardRow(form, field);
        }
    }

    // One-time password (TOTP) section
    auto* totpContainer = new QWidget(formHost);
    auto* totpLayout = new QVBoxLayout(totpContainer);
    totpLayout->setContentsMargins(0, 0, 0, 0);
    totpLayout->setSpacing(6);

    auto* totpControls = new QHBoxLayout;
    if (!m_isNew && totp.configured) {
        totpControls->addWidget(makeLabel(totpSummary(totp), totpContainer, QStringLiteral("infoText")), 1);
        m_replaceTotp = new QCheckBox(tr("Replace"), totpContainer);
        m_replaceTotp->setObjectName(QStringLiteral("editorReplaceTotp"));
        m_removeTotp = new QCheckBox(tr("Remove"), totpContainer);
        m_removeTotp->setObjectName(QStringLiteral("editorRemoveTotp"));
        totpControls->addWidget(m_replaceTotp);
        totpControls->addWidget(m_removeTotp);
    } else {
        m_addTotp = new QCheckBox(tr("Add one-time password"), totpContainer);
        m_addTotp->setObjectName(QStringLiteral("editorAddTotp"));
        totpControls->addWidget(m_addTotp);
        totpControls->addStretch();
    }
    totpLayout->addLayout(totpControls);

    m_totpDrawer = new QWidget(totpContainer);
    auto* totpForm = new QFormLayout(m_totpDrawer);
    totpForm->setContentsMargins(0, 4, 0, 0);
    totpForm->setRowWrapPolicy(QFormLayout::WrapAllRows);
    totpForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    auto* secretRow = new QHBoxLayout;
    m_totpSecret = new QLineEdit(m_totpDrawer);
    m_totpSecret->setObjectName(QStringLiteral("editorTotpSecret"));
    m_totpSecret->setEchoMode(QLineEdit::Password);
    m_totpSecret->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_totpSecret->setPlaceholderText(tr("Base32 secret or otpauth:// URI"));
    m_totpSecret->setAccessibleName(tr("TOTP secret"));
    m_showTotpSecret = new QPushButton(tr("Show"), m_totpDrawer);
    m_showTotpSecret->setObjectName(QStringLiteral("editorShowTotpSecret"));
    m_showTotpSecret->setIcon(icons()->icon(QStringLiteral("password-show-on")));
    m_showTotpSecret->setProperty("role", QStringLiteral("subtleAction"));
    m_showTotpSecret->setCheckable(true);
    secretRow->addWidget(m_totpSecret, 1);
    secretRow->addWidget(m_showTotpSecret);
    totpForm->addRow(makeLabel(tr("Secret / URI"), m_totpDrawer, QStringLiteral("fieldLabel")), secretRow);

    m_totpType = new QComboBox(m_totpDrawer);
    m_totpType->setObjectName(QStringLiteral("editorTotpType"));
    m_totpType->addItem(tr("Default (6 digits, 30s)"), 0);
    m_totpType->addItem(tr("Steam (5 chars)"), 1);
    m_totpType->addItem(tr("Custom"), 2);
    totpForm->addRow(makeLabel(tr("Format"), m_totpDrawer, QStringLiteral("fieldLabel")), m_totpType);

    m_totpCustomGroup = new QWidget(m_totpDrawer);
    auto* customRow = new QHBoxLayout(m_totpCustomGroup);
    customRow->setContentsMargins(0, 0, 0, 0);
    m_totpDigits = new QSpinBox(m_totpCustomGroup);
    m_totpDigits->setObjectName(QStringLiteral("editorTotpDigits"));
    m_totpDigits->setRange(1, 10);
    m_totpDigits->setValue(totp.configured ? static_cast<int>(totp.digits) : 6);
    m_totpStep = new QSpinBox(m_totpCustomGroup);
    m_totpStep->setObjectName(QStringLiteral("editorTotpStep"));
    m_totpStep->setRange(1, 86400);
    m_totpStep->setValue(totp.configured ? static_cast<int>(totp.step) : 30);
    m_totpStep->setSuffix(tr(" s"));
    m_totpAlgorithm = new QComboBox(m_totpCustomGroup);
    m_totpAlgorithm->setObjectName(QStringLiteral("editorTotpAlgorithm"));
    m_totpAlgorithm->addItem(QStringLiteral("SHA-1"), 0);
    m_totpAlgorithm->addItem(QStringLiteral("SHA-256"), 1);
    m_totpAlgorithm->addItem(QStringLiteral("SHA-512"), 2);
    customRow->addWidget(new QLabel(tr("Digits"), m_totpCustomGroup));
    customRow->addWidget(m_totpDigits);
    customRow->addWidget(new QLabel(tr("Period"), m_totpCustomGroup));
    customRow->addWidget(m_totpStep);
    customRow->addWidget(m_totpAlgorithm);
    customRow->addStretch();
    totpForm->addRow(makeLabel(tr("Custom"), m_totpDrawer, QStringLiteral("fieldLabel")), m_totpCustomGroup);

    m_totpUriHint =
        makeLabel(tr("Parameters will be imported from the otpauth:// URI."), m_totpDrawer, QStringLiteral("infoText"));
    m_totpUriHint->setVisible(false);
    totpForm->addRow(m_totpUriHint);

    totpLayout->addWidget(m_totpDrawer);
    m_totpDrawer->setVisible(false);
    form->addRow(makeLabel(tr("One-time password"), formHost, QStringLiteral("fieldLabel")), totpContainer);

    // Tags section
    auto* tagsContainer = new QWidget(formHost);
    auto* tagsLayout = new QVBoxLayout(tagsContainer);
    tagsLayout->setContentsMargins(0, 0, 0, 0);
    tagsLayout->setSpacing(6);
    m_tagsEdit = new QLineEdit(entryTags.join(QStringLiteral(", ")), tagsContainer);
    m_tagsEdit->setObjectName(QStringLiteral("editorTags"));
    m_tagsEdit->setPlaceholderText(tr("Comma-separated tags"));
    m_tagsEdit->setAccessibleName(tr("Tags"));
    tagsLayout->addWidget(m_tagsEdit);
    if (!vaultTags.isEmpty()) {
        auto* tagsWrap = new QWidget(tagsContainer);
        auto* tagSuggestions = new FlowLayout(6, 6, tagsWrap);
        tagSuggestions->setContentsMargins(0, 0, 0, 0);
        const auto limit = std::min<int>(vaultTags.size(), 12);
        for (int i = 0; i < limit; ++i) {
            const auto& tag = vaultTags.at(i);
            auto* button = new QPushButton(tag, tagsWrap);
            button->setCheckable(true);
            button->setChecked(entryTags.contains(tag));
            button->setProperty("role", QStringLiteral("filterChip"));
            tagSuggestions->addWidget(button);
            m_tagButtons.append(button);
            connect(button, &QPushButton::clicked, this, [this, tag](bool checked) {
                auto current = parseTagsText(m_tagsEdit->text());
                if (checked) {
                    if (!current.contains(tag)) {
                        current.append(tag);
                    }
                } else {
                    current.removeAll(tag);
                }
                m_tagsEdit->setText(current.join(QStringLiteral(", ")));
                m_tagsChanged = true;
                markDirty();
                syncTagButtons();
            });
        }
        tagsLayout->addWidget(tagsWrap);
    }
    form->addRow(makeLabel(tr("Tags"), formHost, QStringLiteral("fieldLabel")), tagsContainer);

    for (const auto& field : fields) {
        if (field.key == EntryAttributes::NotesKey) {
            addStandardRow(form, field);
        }
    }

    fieldsCardLayout->addWidget(formHost);
    body->addWidget(fieldsCard);

    auto* customCard = new QFrame(panel);
    customCard->setObjectName(QStringLiteral("fieldCard"));
    auto* customCardLayout = new QVBoxLayout(customCard);
    customCardLayout->setContentsMargins(14, 12, 14, 14);
    customCardLayout->setSpacing(8);
    customCardLayout->addWidget(makeLabel(tr("CUSTOM FIELDS"), customCard, QStringLiteral("sectionHeader")));

    m_customFields = new CustomFieldsEditor(fields, customCard);
    m_customFields->setObjectName(QStringLiteral("editorCustomFields"));
    customCardLayout->addWidget(m_customFields);
    body->addWidget(customCard);
    body->addStretch();

    m_scroll->setWidget(panel);
    root->addWidget(m_scroll, 1);

    connect(cancelButton, &QPushButton::clicked, this, &EntryEditorWidget::cancelRequested);
    connect(saveButton, &QPushButton::clicked, this, &EntryEditorWidget::saveRequested);

    auto* escapeShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escapeShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(escapeShortcut, &QShortcut::activated, this, &EntryEditorWidget::cancelRequested);

    auto* saveShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return), this);
    saveShortcut->setContext(Qt::WidgetWithChildrenShortcut);
    connect(saveShortcut, &QShortcut::activated, this, &EntryEditorWidget::saveRequested);

    connect(m_showTotpSecret, &QPushButton::toggled, this, [this](bool show) {
        m_totpSecret->setEchoMode(show ? QLineEdit::Normal : QLineEdit::Password);
        m_showTotpSecret->setText(show ? tr("Hide") : tr("Show"));
        m_showTotpSecret->setIcon(
            icons()->icon(show ? QStringLiteral("password-show-off") : QStringLiteral("password-show-on")));
    });
    if (m_addTotp) {
        connect(m_addTotp, &QCheckBox::toggled, this, [this] {
            markDirty();
            updateTotpState();
        });
    }
    if (m_replaceTotp) {
        connect(m_replaceTotp, &QCheckBox::toggled, this, [this](bool checked) {
            if (checked && m_removeTotp) {
                const QSignalBlocker block(m_removeTotp);
                m_removeTotp->setChecked(false);
            }
            markDirty();
            updateTotpState();
        });
    }
    if (m_removeTotp) {
        connect(m_removeTotp, &QCheckBox::toggled, this, [this](bool checked) {
            if (checked && m_replaceTotp) {
                const QSignalBlocker block(m_replaceTotp);
                m_replaceTotp->setChecked(false);
            }
            if (checked) {
                m_totpSecret->clear();
            }
            markDirty();
            updateTotpState();
        });
    }
    connect(m_totpSecret, &QLineEdit::textEdited, this, [this] {
        markDirty();
        updateTotpState();
    });
    connect(m_totpType, &QComboBox::currentIndexChanged, this, [this] {
        markDirty();
        updateTotpState();
    });
    connect(m_totpDigits, &QSpinBox::valueChanged, this, &EntryEditorWidget::markDirty);
    connect(m_totpStep, &QSpinBox::valueChanged, this, &EntryEditorWidget::markDirty);
    connect(m_totpAlgorithm, &QComboBox::currentIndexChanged, this, &EntryEditorWidget::markDirty);

    connect(m_tagsEdit, &QLineEdit::textEdited, this, [this] {
        m_tagsChanged = true;
        markDirty();
        syncTagButtons();
    });
    connect(m_customFields, &CustomFieldsEditor::modified, this, &EntryEditorWidget::markDirty);

    updatePasswordStrengthDisplay();
    updateTotpState();
}

void EntryEditorWidget::addStandardRow(QFormLayout* form, const VaultSession::Field& field)
{
    auto* parent = form->parentWidget();
    StandardRow row;
    row.key = field.key;
    row.protectedValue = field.protectedValue;
    row.hasValue = field.hasValue;

    if (field.key == EntryAttributes::PasswordKey) {
        auto* container = new QWidget(parent);
        auto* vbox = new QVBoxLayout(container);
        vbox->setContentsMargins(0, 0, 0, 0);
        vbox->setSpacing(6);

        auto* controls = new QHBoxLayout;
        m_password = new QLineEdit(container);
        m_password->setObjectName(QStringLiteral("editorPassword"));
        m_password->setMinimumWidth(120);
        m_password->setEchoMode(QLineEdit::Password);
        m_password->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        m_password->setAccessibleName(field.label);
        controls->addWidget(m_password, 1);

        m_showPassword = new QPushButton(tr("Show"), container);
        m_showPassword->setObjectName(QStringLiteral("editorShowPassword"));
        m_showPassword->setIcon(icons()->icon(QStringLiteral("password-show-on")));
        m_showPassword->setProperty("role", QStringLiteral("subtleAction"));
        m_showPassword->setCheckable(true);
        controls->addWidget(m_showPassword);

        if (!m_isNew && field.hasValue) {
            m_password->setEnabled(false);
            m_password->setPlaceholderText(tr("Existing password unchanged"));
            m_showPassword->setEnabled(false);
            m_replacePassword = new QCheckBox(tr("Replace"), container);
            m_replacePassword->setObjectName(QStringLiteral("editorReplacePassword"));
            m_replacePassword->setAccessibleName(tr("Replace %1").arg(field.label));
            controls->addWidget(m_replacePassword);
        }

        m_generateToggle = new QPushButton(tr("Generate"), container);
        m_generateToggle->setObjectName(QStringLiteral("editorGenerateToggle"));
        m_generateToggle->setIcon(icons()->icon(QStringLiteral("password-generator")));
        m_generateToggle->setProperty("role", QStringLiteral("subtleAction"));
        m_generateToggle->setCheckable(true);
        controls->addWidget(m_generateToggle);
        vbox->addLayout(controls);

        auto* strengthRow = new QHBoxLayout;
        m_strengthBar = new QProgressBar(container);
        m_strengthBar->setRange(0, 100);
        m_strengthBar->setTextVisible(false);
        m_strengthBar->setMaximumHeight(6);
        m_strengthLabel = makeLabel({}, container, QStringLiteral("infoText"));
        m_strengthLabel->setWordWrap(false);
        strengthRow->addWidget(m_strengthBar, 1);
        strengthRow->addWidget(m_strengthLabel);
        vbox->addLayout(strengthRow);

        m_generator = new PasswordGeneratorPanel(PasswordGeneratorPanel::Mode::Inline, container);
        m_generator->setObjectName(QStringLiteral("editorPasswordGenerator"));
        m_generator->setVisible(false);
        vbox->addWidget(m_generator);

        form->addRow(makeLabel(field.label, parent, QStringLiteral("fieldLabel")), container);

        row.line = m_password;
        row.replace = m_replacePassword;
        m_standardRows.append(row);

        connect(m_showPassword, &QPushButton::toggled, this, [this](bool show) {
            m_password->setEchoMode(show ? QLineEdit::Normal : QLineEdit::Password);
            m_showPassword->setText(show ? tr("Hide") : tr("Show"));
            m_showPassword->setIcon(
                icons()->icon(show ? QStringLiteral("password-show-off") : QStringLiteral("password-show-on")));
        });
        connect(m_generateToggle, &QPushButton::toggled, m_generator, &QWidget::setVisible);
        if (m_replacePassword) {
            connect(m_replacePassword, &QCheckBox::toggled, this, [this](bool replace) {
                m_password->setEnabled(replace);
                m_showPassword->setEnabled(replace);
                if (!replace) {
                    const QSignalBlocker block(m_password);
                    m_password->clear();
                    m_showPassword->setChecked(false);
                    m_passwordChanged = false;
                } else {
                    m_passwordChanged = true;
                }
                markDirty();
                updatePasswordStrengthDisplay();
            });
        }
        connect(m_password, &QLineEdit::textEdited, this, [this] {
            m_passwordChanged = true;
            markDirty();
            updatePasswordStrengthDisplay();
        });
        connect(m_generator, &PasswordGeneratorPanel::passwordAccepted, this, [this](const QString& generated) {
            if (m_replacePassword && !m_replacePassword->isChecked()) {
                m_replacePassword->setChecked(true);
            }
            {
                const QSignalBlocker block(m_password);
                m_password->setText(generated);
            }
            m_passwordChanged = true;
            markDirty();
            updatePasswordStrengthDisplay();
            m_generateToggle->setChecked(false);
        });
        return;
    }

    if (field.protectedValue && !m_isNew && field.hasValue) {
        if (field.key == EntryAttributes::NotesKey) {
            auto* container = new QWidget(parent);
            auto* vbox = new QVBoxLayout(container);
            vbox->setContentsMargins(0, 0, 0, 0);
            row.replace = new QCheckBox(tr("Replace protected notes"), container);
            row.text = new QPlainTextEdit(container);
            row.text->setObjectName(QStringLiteral("editorNotes"));
            row.text->setMinimumHeight(row.text->fontMetrics().lineSpacing() * 5 + 14);
            row.text->setEnabled(false);
            row.text->setAccessibleName(field.label);
            vbox->addWidget(row.replace);
            vbox->addWidget(row.text);
            form->addRow(makeLabel(field.label, parent, QStringLiteral("fieldLabel")), container);
            connect(row.replace, &QCheckBox::toggled, row.text, [this, text = row.text](bool replace) {
                text->setEnabled(replace);
                if (!replace) {
                    const QSignalBlocker block(text);
                    text->clear();
                }
                markDirty();
            });
            connect(row.text, &QPlainTextEdit::textChanged, this, &EntryEditorWidget::markDirty);
        } else {
            row.line = new QLineEdit(parent);
            row.line->setEchoMode(QLineEdit::Password);
            row.line->setEnabled(false);
            row.line->setAccessibleName(field.label);
            row.replace = new QCheckBox(tr("Replace"), parent);
            row.replace->setAccessibleName(tr("Replace %1").arg(field.label));
            auto* controls = new QHBoxLayout;
            controls->addWidget(row.line, 1);
            controls->addWidget(row.replace);
            form->addRow(makeLabel(field.label, parent, QStringLiteral("fieldLabel")), controls);
            connect(row.replace, &QCheckBox::toggled, row.line, [this, line = row.line](bool replace) {
                line->setEnabled(replace);
                if (!replace) {
                    const QSignalBlocker block(line);
                    line->clear();
                }
                markDirty();
            });
            connect(row.line, &QLineEdit::textEdited, this, &EntryEditorWidget::markDirty);
        }
    } else if (field.key == EntryAttributes::NotesKey || field.value.contains(QLatin1Char('\n'))) {
        row.text = new QPlainTextEdit(field.value, parent);
        if (field.key == EntryAttributes::NotesKey) {
            row.text->setObjectName(QStringLiteral("editorNotes"));
        }
        row.text->setMinimumHeight(row.text->fontMetrics().lineSpacing() * 5 + 14);
        row.text->setAccessibleName(field.label);
        form->addRow(makeLabel(field.label, parent, QStringLiteral("fieldLabel")), row.text);
        connect(row.text, &QPlainTextEdit::textChanged, this, &EntryEditorWidget::markDirty);
    } else {
        row.line = new QLineEdit(field.value, parent);
        row.line->setAccessibleName(field.label);
        if (field.key == EntryAttributes::TitleKey) {
            row.line->setObjectName(QStringLiteral("editorTitle"));
            m_title = row.line;
        } else if (field.key == EntryAttributes::UserNameKey) {
            row.line->setObjectName(QStringLiteral("editorUsername"));
        } else if (field.key == EntryAttributes::URLKey) {
            row.line->setObjectName(QStringLiteral("editorUrl"));
            row.line->setPlaceholderText(QStringLiteral("https://example.com"));
        }
        form->addRow(makeLabel(field.label, parent, QStringLiteral("fieldLabel")), row.line);
        connect(row.line, &QLineEdit::textEdited, this, &EntryEditorWidget::markDirty);
    }

    m_standardRows.append(row);
}

bool EntryEditorWidget::isNewEntry() const
{
    return m_isNew;
}

bool EntryEditorWidget::isDirty() const
{
    return m_dirty || m_customFields->isDirty();
}

VaultSession::EntryEdit EntryEditorWidget::buildEdit() const
{
    VaultSession::EntryEdit edit;
    for (const auto& row : m_standardRows) {
        if (row.key == EntryAttributes::PasswordKey) {
            if (m_isNew) {
                edit.standardFields.insert(row.key, m_password->text());
            } else if (m_replacePassword ? m_replacePassword->isChecked() : m_passwordChanged) {
                edit.standardFields.insert(row.key, m_password->text());
            }
            continue;
        }

        if (row.text) {
            if (row.replace ? row.replace->isChecked() : (m_isNew || row.text->document()->isModified())) {
                edit.standardFields.insert(row.key, row.text->toPlainText());
            }
        } else if (row.line) {
            if (row.replace ? row.replace->isChecked() : (m_isNew || row.line->isModified())) {
                edit.standardFields.insert(row.key, row.line->text());
            }
        }
    }

    const auto parsedTags = parseTagsText(m_tagsEdit->text());
    if (m_isNew || m_tagsChanged || parsedTags != m_initialTags) {
        edit.tags = parsedTags;
    }

    if (m_removeTotp && m_removeTotp->isChecked()) {
        edit.totp.action = VaultSession::TotpEdit::Action::Remove;
    } else if ((m_addTotp && m_addTotp->isChecked()) || (m_replaceTotp && m_replaceTotp->isChecked())) {
        edit.totp.action = VaultSession::TotpEdit::Action::Set;
        edit.totp.secretOrUri = m_totpSecret->text();
        const auto kind = m_totpType->currentData().toInt();
        edit.totp.steam = (kind == 1);
        edit.totp.custom = (kind == 2);
        edit.totp.digits = static_cast<uint>(m_totpDigits->value());
        edit.totp.step = static_cast<uint>(m_totpStep->value());
        edit.totp.algorithm = m_totpAlgorithm->currentData().toInt();
    }

    edit.customFields = m_customFields->edits();
    edit.rememberCustomFieldOrder = m_customFields->orderChanged();
    return edit;
}

void EntryEditorWidget::focusTitle()
{
    if (m_title) {
        m_title->setFocus();
    }
}

void EntryEditorWidget::focusCustomFields()
{
    m_scroll->ensureWidgetVisible(m_customFields);
    m_customFields->setFocus();
}

void EntryEditorWidget::setError(const QString& message)
{
    m_errorLabel->setText(message);
    m_errorLabel->setVisible(!message.isEmpty());
}

void EntryEditorWidget::clearSecrets()
{
    if (m_password) {
        const QSignalBlocker block(m_password);
        m_password->clear();
        m_password->setEchoMode(QLineEdit::Password);
    }
    if (m_totpSecret) {
        const QSignalBlocker block(m_totpSecret);
        m_totpSecret->clear();
        m_totpSecret->setEchoMode(QLineEdit::Password);
    }
    if (m_generator) {
        m_generator->clearSecrets();
    }
    if (m_customFields) {
        m_customFields->clearSecrets();
    }
}

void EntryEditorWidget::updatePasswordStrengthDisplay()
{
    if (!m_strengthBar || !m_strengthLabel) {
        return;
    }
    const bool useExisting = !m_isNew && m_replacePassword && !m_replacePassword->isChecked();
    const auto strength = useExisting ? m_initialStrength : VaultSession::evaluatePassword(m_password->text());
    m_strengthBar->setValue(PasswordGeneratorPanel::strengthPercent(strength));
    m_strengthLabel->setText(PasswordGeneratorPanel::strengthText(strength));
}

void EntryEditorWidget::updateTotpState()
{
    const bool active = (m_addTotp && m_addTotp->isChecked()) || (m_replaceTotp && m_replaceTotp->isChecked());
    m_totpDrawer->setVisible(active);
    if (!active) {
        return;
    }

    const bool isUri = m_totpSecret->text().trimmed().startsWith(QStringLiteral("otpauth://"), Qt::CaseInsensitive);
    m_totpUriHint->setVisible(isUri);
    m_totpType->setEnabled(!isUri);
    const bool isCustom = !isUri && m_totpType->currentData().toInt() == 2;
    m_totpCustomGroup->setVisible(isCustom);
    m_totpCustomGroup->setEnabled(isCustom);
}

void EntryEditorWidget::syncTagButtons()
{
    const auto current = parseTagsText(m_tagsEdit->text());
    for (auto* button : m_tagButtons) {
        const QSignalBlocker block(button);
        button->setChecked(current.contains(button->text()));
    }
}

void EntryEditorWidget::markDirty()
{
    m_dirty = true;
}
