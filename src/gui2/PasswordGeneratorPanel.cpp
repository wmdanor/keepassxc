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

#include "PasswordGeneratorPanel.h"

#include "ModernTheme.h"
#include "gui/Clipboard.h"
#include "gui/Icons.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <algorithm>

PasswordGeneratorPanel::PasswordGeneratorPanel(Mode mode, QWidget* parent)
    : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    if (mode == Mode::Inline) {
        setProperty("role", QStringLiteral("generatorDrawer"));
        setAttribute(Qt::WA_StyledBackground, true);
        layout->setContentsMargins(12, 10, 12, 12);
    }

    auto* modeRow = new QHBoxLayout;
    m_passwordMode = new QRadioButton(tr("Password"), this);
    m_passphraseMode = new QRadioButton(tr("Passphrase"), this);
    m_passwordMode->setChecked(true);
    m_passphraseMode->setEnabled(VaultSession::isPassphraseAvailable());
    auto* modeGroup = new QButtonGroup(this);
    modeGroup->addButton(m_passwordMode);
    modeGroup->addButton(m_passphraseMode);
    modeRow->addWidget(m_passwordMode);
    modeRow->addWidget(m_passphraseMode);
    modeRow->addStretch();
    layout->addLayout(modeRow);

    m_preview = new QLineEdit(this);
    m_preview->setObjectName(QStringLiteral("generatorPreview"));
    m_preview->setReadOnly(true);
    m_preview->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_preview->setAccessibleName(tr("Generated password"));
    layout->addWidget(m_preview);

    auto* strengthRow = new QHBoxLayout;
    m_strengthBar = new QProgressBar(this);
    m_strengthBar->setObjectName(QStringLiteral("strengthProgressBar"));
    m_strengthBar->setRange(0, 100);
    m_strengthBar->setTextVisible(false);
    m_strengthBar->setFixedHeight(6);
    m_strengthLabel = new QLabel(this);
    m_strengthLabel->setTextFormat(Qt::PlainText);
    strengthRow->addWidget(m_strengthBar, 1);
    strengthRow->addWidget(m_strengthLabel);
    layout->addLayout(strengthRow);

    m_errorLabel = new QLabel(this);
    m_errorLabel->setTextFormat(Qt::PlainText);
    m_errorLabel->setWordWrap(true);
    m_errorLabel->setVisible(false);
    layout->addWidget(m_errorLabel);

    m_optionPages = new QStackedWidget(this);
    layout->addWidget(m_optionPages);

    const auto defaults = VaultSession::defaultPasswordOptions();

    auto* passwordPage = new QWidget(m_optionPages);
    auto* passwordLayout = new QVBoxLayout(passwordPage);
    passwordLayout->setContentsMargins(0, 0, 0, 0);

    auto* lengthRow = new QHBoxLayout;
    lengthRow->addWidget(new QLabel(tr("Length"), passwordPage));
    m_lengthSlider = new QSlider(Qt::Horizontal, passwordPage);
    m_lengthSlider->setRange(8, 128);
    m_lengthSlider->setValue(defaults.length);
    m_lengthSpin = new QSpinBox(passwordPage);
    m_lengthSpin->setObjectName(QStringLiteral("generatorLengthSpin"));
    m_lengthSpin->setRange(8, 128);
    m_lengthSpin->setValue(defaults.length);
    lengthRow->addWidget(m_lengthSlider, 1);
    lengthRow->addWidget(m_lengthSpin);
    passwordLayout->addLayout(lengthRow);

    auto* classRow = new QHBoxLayout;
    m_lower = new QCheckBox(QStringLiteral("a-z"), passwordPage);
    m_lower->setChecked(defaults.lower);
    m_upper = new QCheckBox(QStringLiteral("A-Z"), passwordPage);
    m_upper->setChecked(defaults.upper);
    m_numbers = new QCheckBox(QStringLiteral("0-9"), passwordPage);
    m_numbers->setChecked(defaults.numbers);
    m_symbols = new QCheckBox(tr("Symbols"), passwordPage);
    m_symbols->setChecked(defaults.symbols);
    m_excludeLookAlike = new QCheckBox(tr("Exclude look-alikes"), passwordPage);
    m_excludeLookAlike->setChecked(defaults.excludeLookAlike);
    classRow->addWidget(m_lower);
    classRow->addWidget(m_upper);
    classRow->addWidget(m_numbers);
    classRow->addWidget(m_symbols);
    classRow->addStretch();
    passwordLayout->addLayout(classRow);
    passwordLayout->addWidget(m_excludeLookAlike);
    m_optionPages->addWidget(passwordPage);

    auto* passphrasePage = new QWidget(m_optionPages);
    auto* passphraseForm = new QFormLayout(passphrasePage);
    passphraseForm->setContentsMargins(0, 0, 0, 0);
    m_wordCount = new QSpinBox(passphrasePage);
    m_wordCount->setObjectName(QStringLiteral("generatorWordCount"));
    m_wordCount->setRange(4, 12);
    m_wordCount->setValue(6);
    m_separator = new QComboBox(passphrasePage);
    m_separator->addItem(tr("Hyphen (-)"), QStringLiteral("-"));
    m_separator->addItem(tr("Space"), QStringLiteral(" "));
    m_separator->addItem(tr("Period (.)"), QStringLiteral("."));
    m_separator->addItem(tr("Underscore (_)"), QStringLiteral("_"));
    m_separator->addItem(tr("Comma (,)"), QStringLiteral(","));
    m_wordCase = new QComboBox(passphrasePage);
    m_wordCase->addItem(tr("lowercase"), 0);
    m_wordCase->addItem(tr("Title Case"), 1);
    m_wordCase->addItem(tr("UPPERCASE"), 2);
    passphraseForm->addRow(tr("Words"), m_wordCount);
    passphraseForm->addRow(tr("Separator"), m_separator);
    passphraseForm->addRow(tr("Case"), m_wordCase);
    m_optionPages->addWidget(passphrasePage);

    auto* actions = new QHBoxLayout;
    auto* regenerateButton = new QPushButton(tr("Regenerate"), this);
    regenerateButton->setObjectName(QStringLiteral("generatorRegenerate"));
    regenerateButton->setProperty("role", QStringLiteral("subtleAction"));
    regenerateButton->setAutoDefault(false);
    regenerateButton->setIcon(icons()->icon(QStringLiteral("refresh")));
    m_copyButton = new QPushButton(tr("Copy"), this);
    m_copyButton->setObjectName(QStringLiteral("generatorCopy"));
    m_copyButton->setProperty(
        "role", mode == Mode::Standalone ? QStringLiteral("primaryAction") : QStringLiteral("subtleAction"));
    m_copyButton->setIcon(icons()->icon(QStringLiteral("password-copy")));
    actions->addWidget(regenerateButton);
    actions->addWidget(m_copyButton);
    actions->addStretch();
    if (mode == Mode::Inline) {
        m_useButton = new QPushButton(tr("Use password"), this);
        m_useButton->setObjectName(QStringLiteral("generatorUsePassword"));
        m_useButton->setProperty("role", QStringLiteral("primaryAction"));
        m_useButton->setIcon(icons()->icon(QStringLiteral("dialog-ok")));
        actions->addWidget(m_useButton);
        connect(m_useButton, &QPushButton::clicked, this, [this] {
            if (!m_preview->text().isEmpty()) {
                emit passwordAccepted(m_preview->text());
            }
        });
    } else {
        auto* closeButton = new QPushButton(tr("Close"), this);
        closeButton->setObjectName(QStringLiteral("generatorClose"));
        closeButton->setProperty("role", QStringLiteral("subtleAction"));
        closeButton->setIcon(icons()->icon(QStringLiteral("dialog-close")));
        actions->addWidget(closeButton);
        connect(closeButton, &QPushButton::clicked, this, &PasswordGeneratorPanel::closeRequested);
    }
    layout->addLayout(actions);

    connect(m_passwordMode, &QRadioButton::toggled, this, [this](bool checked) {
        m_optionPages->setCurrentIndex(checked ? 0 : 1);
        regenerate();
    });
    connect(m_lengthSlider, &QSlider::valueChanged, this, [this](int value) {
        {
            const QSignalBlocker block(m_lengthSpin);
            m_lengthSpin->setValue(value);
        }
        regenerate();
    });
    connect(m_lengthSpin, &QSpinBox::valueChanged, this, [this](int value) {
        {
            const QSignalBlocker block(m_lengthSlider);
            m_lengthSlider->setValue(value);
        }
        regenerate();
    });

    const auto onOptionChanged = [this] { regenerate(); };
    connect(m_lower, &QCheckBox::toggled, this, onOptionChanged);
    connect(m_upper, &QCheckBox::toggled, this, onOptionChanged);
    connect(m_numbers, &QCheckBox::toggled, this, onOptionChanged);
    connect(m_symbols, &QCheckBox::toggled, this, onOptionChanged);
    connect(m_excludeLookAlike, &QCheckBox::toggled, this, onOptionChanged);
    connect(m_wordCount, &QSpinBox::valueChanged, this, onOptionChanged);
    connect(m_separator, &QComboBox::currentIndexChanged, this, onOptionChanged);
    connect(m_wordCase, &QComboBox::currentIndexChanged, this, onOptionChanged);
    connect(regenerateButton, &QPushButton::clicked, this, onOptionChanged);
    connect(m_copyButton, &QPushButton::clicked, this, [this] {
        if (!m_preview->text().isEmpty()) {
            clipboard()->setText(m_preview->text());
        }
    });

    regenerate();
}

void PasswordGeneratorPanel::regenerate()
{
    QString generated;
    QString error;
    if (m_passwordMode->isChecked()) {
        VaultSession::PasswordOptions options;
        options.length = m_lengthSpin->value();
        options.lower = m_lower->isChecked();
        options.upper = m_upper->isChecked();
        options.numbers = m_numbers->isChecked();
        options.symbols = m_symbols->isChecked();
        options.excludeLookAlike = m_excludeLookAlike->isChecked();
        generated = VaultSession::generatePassword(options, &error);
    } else {
        VaultSession::PassphraseOptions options;
        options.wordCount = m_wordCount->value();
        options.separator = m_separator->currentData().toString();
        options.wordCase = m_wordCase->currentData().toInt();
        generated = VaultSession::generatePassphrase(options, &error);
    }

    m_preview->setText(generated);
    m_errorLabel->setText(error);
    m_errorLabel->setVisible(!error.isEmpty());
    const bool valid = !generated.isEmpty();
    m_copyButton->setEnabled(valid);
    if (m_useButton) {
        m_useButton->setEnabled(valid);
    }
    updateStrength(generated);
}

void PasswordGeneratorPanel::clearSecrets()
{
    m_preview->clear();
    m_errorLabel->clear();
    m_errorLabel->setVisible(false);
    m_copyButton->setEnabled(false);
    if (m_useButton) {
        m_useButton->setEnabled(false);
    }
    updateStrength({});
}

QString PasswordGeneratorPanel::currentPassword() const
{
    return m_preview->text();
}

void PasswordGeneratorPanel::updateStrength(const QString& password)
{
    const auto strength = VaultSession::evaluatePassword(password);
    m_strengthBar->setValue(strengthPercent(strength));
    m_strengthBar->setStyleSheet(
        ModernTheme::strengthProgressBarStylesheet(ModernTheme::colors(palette()), strength.quality));
    m_strengthLabel->setText(strengthText(strength));
}

QString PasswordGeneratorPanel::strengthText(const VaultSession::PasswordStrength& strength)
{
    if (strength.quality == VaultSession::PasswordStrength::Quality::Empty) {
        return tr("Empty");
    }

    QString label;
    switch (strength.quality) {
    case VaultSession::PasswordStrength::Quality::Bad:
        label = tr("Bad");
        break;
    case VaultSession::PasswordStrength::Quality::Poor:
        label = tr("Poor");
        break;
    case VaultSession::PasswordStrength::Quality::Weak:
        label = tr("Weak");
        break;
    case VaultSession::PasswordStrength::Quality::Good:
        label = tr("Good");
        break;
    case VaultSession::PasswordStrength::Quality::Excellent:
        label = tr("Excellent");
        break;
    case VaultSession::PasswordStrength::Quality::Empty:
        label = tr("Empty");
        break;
    }
    return tr("%1 · %2 bits").arg(label).arg(qRound(strength.entropy));
}

int PasswordGeneratorPanel::strengthPercent(const VaultSession::PasswordStrength& strength)
{
    if (strength.quality == VaultSession::PasswordStrength::Quality::Empty) {
        return 0;
    }
    return std::clamp(qRound(strength.entropy), 5, 100);
}
