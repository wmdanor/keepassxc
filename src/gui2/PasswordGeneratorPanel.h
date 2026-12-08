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

#ifndef KEEPASSXC_PASSWORDGENERATORPANEL_H
#define KEEPASSXC_PASSWORDGENERATORPANEL_H

#include "core/VaultSession.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QShowEvent;
class QSlider;
class QSpinBox;
class QStackedWidget;

class PasswordGeneratorPanel : public QWidget
{
    Q_OBJECT

public:
    enum class Mode
    {
        Inline,
        Standalone
    };

    explicit PasswordGeneratorPanel(Mode mode, QWidget* parent = nullptr);

    bool isInitialized() const;
    void ensureInitialized();
    void regenerate();
    void clearSecrets();
    QString currentPassword() const;
    bool addCustomWordListFromFile(const QString& filePath, QString* error = nullptr, bool overwrite = true);

    static QString strengthText(const VaultSession::PasswordStrength& strength);
    static int strengthPercent(const VaultSession::PasswordStrength& strength);

signals:
    void passwordAccepted(const QString& password);
    void closeRequested();

protected:
    void showEvent(QShowEvent* event) override;

private:
    void reloadWordLists(const QString& preferredValue = {});
    VaultSession::PassphraseOptions currentPassphraseOptions() const;
    void saveGeneratorSettings() const;
    void updateWordListButtons();
    void updateStrength(const QString& password);

    Mode m_mode = Mode::Inline;
    QString m_initialWordList;
    bool m_initialized = false;
    QString m_lastStrengthQuality;

    QRadioButton* m_passwordMode;
    QRadioButton* m_passphraseMode;
    QStackedWidget* m_optionPages;

    QSlider* m_lengthSlider;
    QSpinBox* m_lengthSpin;
    QCheckBox* m_lower;
    QCheckBox* m_upper;
    QCheckBox* m_numbers;
    QCheckBox* m_symbols;
    QCheckBox* m_excludeLookAlike;

    QSpinBox* m_wordCount;
    QComboBox* m_separator;
    QComboBox* m_wordCase;
    QComboBox* m_wordListCombo = nullptr;
    QPushButton* m_addWordListButton = nullptr;
    QPushButton* m_removeWordListButton = nullptr;

    QLineEdit* m_preview;
    QProgressBar* m_strengthBar;
    QLabel* m_strengthLabel;
    QLabel* m_errorLabel;
    QPushButton* m_copyButton;
    QPushButton* m_useButton = nullptr;
};

#endif // KEEPASSXC_PASSWORDGENERATORPANEL_H
