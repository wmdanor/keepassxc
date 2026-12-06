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

#include "config-keepassx-tests.h"
#include "core/Config.h"
#include "core/Database.h"
#include "core/Group.h"
#include "core/Totp.h"
#include "crypto/Crypto.h"
#include "gui/Application.h"
#include "gui/ApplicationSettingsWidget.h"
#include "gui/Clipboard.h"
#include "gui/GuiFrontend.h"
#include "gui/Icons.h"
#include "gui/dbsettings/DatabaseSettingsDialog.h"
#include "gui/reports/ReportsDialog.h"
#include "gui2/EntryEditorWidget.h"
#include "gui2/ModernWindow.h"
#include "gui2/PasswordGeneratorPanel.h"
#include "keys/PasswordKey.h"
#include "mock/MockClock.h"
#include "util/TemporaryFile.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>

#include <memory>

namespace
{
    struct ClockResetGuard
    {
        ~ClockResetGuard()
        {
            MockClock::teardown();
        }
    };

    template <typename Handler> void handleNextMessageBox(Handler&& handler)
    {
        auto* timer = new QTimer();
        timer->setInterval(20);
        QObject::connect(timer, &QTimer::timeout, timer, [timer, handler = std::forward<Handler>(handler)]() mutable {
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                timer->stop();
                timer->deleteLater();
                handler(box);
            }
        });
        timer->start();
    }

    QTreeWidgetItem* findSidebarItem(QTreeWidget* tree, const QString& text)
    {
        if (!tree) {
            return nullptr;
        }
        QList<QTreeWidgetItem*> stack;
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            stack.append(tree->topLevelItem(i));
        }
        while (!stack.isEmpty()) {
            auto* item = stack.takeFirst();
            if (item->text(0) == text) {
                return item;
            }
            for (int i = 0; i < item->childCount(); ++i) {
                stack.append(item->child(i));
            }
        }
        return nullptr;
    }
} // namespace

class TestModernGui : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void cleanup();
    void cleanupTestCase();

    void testRevealHideAndMasking();
    void testLiveTotpAndLockClearsClipboard();
    void testInPaneNewEntryWithGeneratorAndReopen();
    void testInPaneEditDiscardAndSave();
    void testLockDuringUnsavedDraftIsImmediate();
    void testDuplicateRecycleRestoreAndDelete();
    void testSidebarFiltersQuickFiltersAndSort();
    void testClassicBridgeSettingsDatabaseSettingsAndReports();
    void testInterfaceAndThemeSwitcher();

private:
    QString createDisposableVault(const QString& filename, QUuid* entryUuid = nullptr);
    void lockWindow();

    QTemporaryDir m_dir;
    QSharedPointer<CompositeKey> m_key;
    std::unique_ptr<ModernWindow> m_window;
};

int main(int argc, char* argv[])
{
    Application app(argc, argv);
    app.setApplicationName(QStringLiteral("KeePassXC"));
    app.setApplicationVersion(KEEPASSXC_VERSION);
    app.setQuitOnLastWindowClosed(false);
    app.setAttribute(Qt::AA_Use96Dpi, true);
    app.applyTheme();
    TestModernGui tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}

void TestModernGui::initTestCase()
{
    QVERIFY(Crypto::init());
    const auto configFile = TemporaryFile::createTempConfigFile();
    Config::createConfigFromFile(configFile, configFile);
    QLocale::setDefault(QLocale::c());
    Application::bootstrap();
    QVERIFY(m_dir.isValid());
    m_key = QSharedPointer<CompositeKey>::create();
    m_key->addKey(QSharedPointer<PasswordKey>::create(QStringLiteral("disposable")));
}

void TestModernGui::init()
{
    config()->resetToDefaults();
    config()->set(Config::AutoSaveAfterEveryChange, false);
    config()->set(Config::AutoSaveOnExit, false);
    config()->set(Config::UseAtomicSaves, false);
    config()->set(Config::Security_ClearClipboard, true);
    config()->set(Config::Security_ClearClipboardTimeout, 10);
    config()->set(Config::Security_NoConfirmMoveEntryToRecycleBin, true);

    m_window = std::make_unique<ModernWindow>(true);
    m_window->show();
    m_window->resize(1080, 680);
    m_window->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
    QApplication::processEvents();
}

void TestModernGui::cleanup()
{
    lockWindow();
    m_window.reset();
    QApplication::processEvents();
}

void TestModernGui::cleanupTestCase()
{
    clipboard()->clearCopiedText();
}

QString TestModernGui::createDisposableVault(const QString& filename, QUuid* entryUuid)
{
    const auto path = m_dir.filePath(filename);
    Database db;
    if (!db.setKey(m_key)) {
        return {};
    }
    auto* entry = new Entry;
    entry->setUuid(QUuid::createUuid());
    entry->setTitle(QStringLiteral("Starter Entry"));
    entry->setUsername(QStringLiteral("alice"));
    entry->setPassword(QStringLiteral("SuperSecret!99"));
    entry->setUrl(QStringLiteral("https://example.com"));
    entry->attributes()->set(QStringLiteral("PIN"), QStringLiteral("4321"), true);
    entry->setTotp(Totp::createSettings(QStringLiteral("GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ")));
    entry->setGroup(db.rootGroup());
    if (entryUuid) {
        *entryUuid = entry->uuid();
    }
    QString error;
    if (!db.saveAs(path, Database::Atomic, {}, &error)) {
        qWarning("Failed to save disposable vault: %s", qPrintable(error));
        return {};
    }
    return path;
}

void TestModernGui::lockWindow()
{
    if (!m_window) {
        return;
    }
    if (auto* lockButton = m_window->findChild<QPushButton*>(QStringLiteral("lockButton"));
        lockButton && lockButton->isEnabled()) {
        lockButton->click();
        QApplication::processEvents();
    }
}

void TestModernGui::testRevealHideAndMasking()
{
    const auto path = createDisposableVault(QStringLiteral("reveal.kdbx"));
    QVERIFY(!path.isEmpty());

    m_window->openDatabase(path, QStringLiteral("disposable"));
    auto* pages = m_window->findChild<QStackedWidget*>();
    QVERIFY(pages);
    QTRY_COMPARE(pages->currentIndex(), 1);

    auto* pwValue = m_window->findChild<QLabel*>(QStringLiteral("viewPasswordValue"));
    auto* pwReveal = m_window->findChild<QPushButton*>(QStringLiteral("viewPasswordReveal"));
    auto* pinValue = m_window->findChild<QLabel*>(QStringLiteral("viewCustomField_PIN"));
    auto* pinReveal = m_window->findChild<QPushButton*>(QStringLiteral("viewCustomReveal_PIN"));
    QVERIFY(pwValue && pwReveal && pinValue && pinReveal);

    QVERIFY(!pwValue->text().contains(QStringLiteral("SuperSecret!99")));
    QVERIFY(!pinValue->text().contains(QStringLiteral("4321")));

    pwReveal->click();
    QCOMPARE(pwValue->text(), QStringLiteral("SuperSecret!99"));
    pwReveal->click();
    QVERIFY(!pwValue->text().contains(QStringLiteral("SuperSecret!99")));

    pinReveal->click();
    QCOMPARE(pinValue->text(), QStringLiteral("4321"));
    pinReveal->click();
    QVERIFY(!pinValue->text().contains(QStringLiteral("4321")));
}

void TestModernGui::testLiveTotpAndLockClearsClipboard()
{
    ClockResetGuard clockGuard;
    MockClock::setup(new MockClock(QDateTime::fromSecsSinceEpoch(45, Qt::UTC)));

    const auto path = createDisposableVault(QStringLiteral("totp-gui.kdbx"));
    QVERIFY(!path.isEmpty());
    m_window->openDatabase(path, QStringLiteral("disposable"));

    auto* totpCode = m_window->findChild<QLabel*>(QStringLiteral("viewTotpCode"));
    auto* totpCopy = m_window->findChild<QPushButton*>(QStringLiteral("viewTotpCopy"));
    auto* lockButton = m_window->findChild<QPushButton*>(QStringLiteral("lockButton"));
    QVERIFY(totpCode && totpCopy && lockButton);

    QCOMPARE(totpCode->text(), QStringLiteral("287 082"));
    totpCopy->click();
    QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("287082"));

    lockButton->click();
    QApplication::processEvents();
    QVERIFY(QApplication::clipboard()->text().isEmpty());
}

void TestModernGui::testInPaneNewEntryWithGeneratorAndReopen()
{
    const auto path = createDisposableVault(QStringLiteral("create-gui.kdbx"));
    QVERIFY(!path.isEmpty());
    m_window->openDatabase(path, QStringLiteral("disposable"));

    auto* newButton = m_window->findChild<QPushButton*>(QStringLiteral("newEntryButton"));
    QVERIFY(newButton);
    newButton->click();

    auto* editor = m_window->findChild<EntryEditorWidget*>();
    QVERIFY(editor);

    auto* titleEdit = editor->findChild<QLineEdit*>(QStringLiteral("editorTitle"));
    auto* userEdit = editor->findChild<QLineEdit*>(QStringLiteral("editorUsername"));
    auto* pwEdit = editor->findChild<QLineEdit*>(QStringLiteral("editorPassword"));
    auto* genToggle = editor->findChild<QPushButton*>(QStringLiteral("editorGenerateToggle"));
    auto* genPanel = editor->findChild<PasswordGeneratorPanel*>(QStringLiteral("editorPasswordGenerator"));
    auto* addTotp = editor->findChild<QCheckBox*>(QStringLiteral("editorAddTotp"));
    auto* totpSecret = editor->findChild<QLineEdit*>(QStringLiteral("editorTotpSecret"));
    auto* tagsEdit = editor->findChild<QLineEdit*>(QStringLiteral("editorTags"));
    auto* saveEditor = editor->findChild<QPushButton*>(QStringLiteral("editorSave"));
    QVERIFY(titleEdit && userEdit && pwEdit && genToggle && genPanel && addTotp && totpSecret && tagsEdit
            && saveEditor);

    titleEdit->setFocus();
    QTest::keyClicks(titleEdit, QStringLiteral("Generated Account"));
    userEdit->setFocus();
    QTest::keyClicks(userEdit, QStringLiteral("bob@example.com"));

    genToggle->click();
    QVERIFY(genPanel->isVisible());
    const auto generated = genPanel->currentPassword();
    QVERIFY(!generated.isEmpty());
    auto* useGenerated = genPanel->findChild<QPushButton*>(QStringLiteral("generatorUsePassword"));
    QVERIFY(useGenerated);
    useGenerated->click();
    QCOMPARE(pwEdit->text(), generated);

    addTotp->click();
    totpSecret->setFocus();
    QTest::keyClicks(totpSecret, QStringLiteral("GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ"));

    tagsEdit->setFocus();
    QTest::keyClicks(tagsEdit, QStringLiteral("work, dev"));

    saveEditor->click();
    QApplication::processEvents();
    QVERIFY(!m_window->findChild<EntryEditorWidget*>());

    auto* viewTitle = m_window->findChild<QLabel*>(QStringLiteral("viewEntryTitle"));
    QVERIFY(viewTitle);
    QCOMPARE(viewTitle->text(), QStringLiteral("Generated Account"));

    auto* saveDbButton = m_window->findChild<QPushButton*>(QStringLiteral("saveButton"));
    QVERIFY(saveDbButton && saveDbButton->isEnabled());
    saveDbButton->click();
    QApplication::processEvents();
    QVERIFY(!saveDbButton->isEnabled());

    Database reopened;
    QString error;
    QVERIFY2(reopened.open(path, m_key, &error), qPrintable(error));
    const auto* created = reopened.rootGroup()->findEntryByPath(QStringLiteral("/Generated Account"));
    QVERIFY(created);
    QCOMPARE(created->username(), QStringLiteral("bob@example.com"));
    QCOMPARE(created->password(), generated);
    QVERIFY(created->hasValidTotp());
    QCOMPARE(created->tagList(), (QStringList{QStringLiteral("dev"), QStringLiteral("work")}));
}

void TestModernGui::testInPaneEditDiscardAndSave()
{
    const auto path = createDisposableVault(QStringLiteral("edit-gui.kdbx"));
    QVERIFY(!path.isEmpty());
    m_window->openDatabase(path, QStringLiteral("disposable"));

    auto* editFieldsButton = m_window->findChild<QPushButton*>(QStringLiteral("viewEditFieldsButton"));
    QVERIFY(editFieldsButton);
    editFieldsButton->click();

    auto* editor = m_window->findChild<EntryEditorWidget*>();
    QVERIFY(editor);
    auto* titleEdit = editor->findChild<QLineEdit*>(QStringLiteral("editorTitle"));
    auto* cancelButton = editor->findChild<QPushButton*>(QStringLiteral("editorCancel"));
    QVERIFY(titleEdit && cancelButton);

    titleEdit->setFocus();
    QTest::keyClicks(titleEdit, QStringLiteral(" Temp"));
    QVERIFY(editor->isDirty());

    handleNextMessageBox([](QMessageBox* box) {
        auto* discard = box->button(QMessageBox::Discard);
        QVERIFY(discard);
        discard->click();
    });
    cancelButton->click();
    QApplication::processEvents();

    QVERIFY(!m_window->findChild<EntryEditorWidget*>());
    auto* saveDbButton = m_window->findChild<QPushButton*>(QStringLiteral("saveButton"));
    QVERIFY(saveDbButton && !saveDbButton->isEnabled());
    QCOMPARE(m_window->findChild<QLabel*>(QStringLiteral("viewEntryTitle"))->text(), QStringLiteral("Starter Entry"));

    m_window->findChild<QPushButton*>(QStringLiteral("viewEditButton"))->click();
    editor = m_window->findChild<EntryEditorWidget*>();
    QVERIFY(editor);
    titleEdit = editor->findChild<QLineEdit*>(QStringLiteral("editorTitle"));
    QVERIFY(titleEdit);
    titleEdit->selectAll();
    QTest::keyClicks(titleEdit, QStringLiteral("Saved Entry"));
    editor->findChild<QPushButton*>(QStringLiteral("editorSave"))->click();
    QApplication::processEvents();

    QVERIFY(!m_window->findChild<EntryEditorWidget*>());
    QCOMPARE(m_window->findChild<QLabel*>(QStringLiteral("viewEntryTitle"))->text(), QStringLiteral("Saved Entry"));
    QVERIFY(saveDbButton->isEnabled());
}

void TestModernGui::testLockDuringUnsavedDraftIsImmediate()
{
    const auto path = createDisposableVault(QStringLiteral("lock-draft.kdbx"));
    QVERIFY(!path.isEmpty());
    m_window->openDatabase(path, QStringLiteral("disposable"));

    m_window->findChild<QPushButton*>(QStringLiteral("viewPasswordCopy"))->click();
    QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("SuperSecret!99"));

    m_window->findChild<QPushButton*>(QStringLiteral("viewEditButton"))->click();
    auto* editor = m_window->findChild<EntryEditorWidget*>();
    QVERIFY(editor);
    auto* titleEdit = editor->findChild<QLineEdit*>(QStringLiteral("editorTitle"));
    QVERIFY(titleEdit);
    titleEdit->setFocus();
    QTest::keyClicks(titleEdit, QStringLiteral(" Draft"));
    QVERIFY(editor->isDirty());

    m_window->findChild<QPushButton*>(QStringLiteral("lockButton"))->click();
    QApplication::processEvents();

    auto* pages = m_window->findChild<QStackedWidget*>();
    QVERIFY(pages);
    QCOMPARE(pages->currentIndex(), 0);
    QVERIFY(!m_window->findChild<EntryEditorWidget*>());
    QVERIFY(QApplication::clipboard()->text().isEmpty());
}

void TestModernGui::testDuplicateRecycleRestoreAndDelete()
{
    const auto path = createDisposableVault(QStringLiteral("lifecycle-gui.kdbx"));
    QVERIFY(!path.isEmpty());
    m_window->openDatabase(path, QStringLiteral("disposable"));

    auto* entries = m_window->findChild<QListWidget*>(QStringLiteral("entryList"));
    auto* groups = m_window->findChild<QTreeWidget*>(QStringLiteral("groupTree"));
    QVERIFY(entries && groups);
    QCOMPARE(entries->count(), 1);

    // Duplicate via Ctrl+D shortcut
    entries->setFocus();
    QTest::keyClick(entries, Qt::Key_D, Qt::ControlModifier);
    QTRY_COMPARE(entries->count(), 2);
    QCOMPARE(m_window->findChild<QLabel*>(QStringLiteral("viewEntryTitle"))->text(),
             QStringLiteral("Starter Entry - Clone"));

    // Recycle via Delete shortcut (confirm disabled by Security_NoConfirmMoveEntryToRecycleBin=true)
    entries->setFocus();
    QTest::keyClick(entries, Qt::Key_Delete);
    QTRY_COMPARE(entries->count(), 1);
    QVERIFY(groups->topLevelItemCount() >= 1);

    // Select Recycle Bin filter and restore
    auto* recycleBinItem = findSidebarItem(groups, QStringLiteral("Recycle Bin"));
    QVERIFY(recycleBinItem);
    groups->setCurrentItem(recycleBinItem);
    QTRY_COMPARE(entries->count(), 1);

    auto* restoreButton = m_window->findChild<QPushButton*>(QStringLiteral("viewRestoreButton"));
    QVERIFY(restoreButton);
    restoreButton->click();
    QTRY_COMPARE(entries->count(), 0);

    // Switch back to All Items and verify 2 entries exist, then permanently delete one via Recycle Bin
    auto* allItems = findSidebarItem(groups, QStringLiteral("All Items"));
    QVERIFY(allItems);
    groups->setCurrentItem(allItems);
    QTRY_COMPARE(entries->count(), 2);

    entries->setFocus();
    QTest::keyClick(entries, Qt::Key_Delete);
    QTRY_COMPARE(entries->count(), 1);

    recycleBinItem = findSidebarItem(groups, QStringLiteral("Recycle Bin"));
    QVERIFY(recycleBinItem);
    groups->setCurrentItem(recycleBinItem);
    QTRY_COMPARE(entries->count(), 1);
    entries->setFocus();
    handleNextMessageBox([](QMessageBox* box) {
        auto* yes = box->button(QMessageBox::Yes);
        QVERIFY(yes);
        yes->click();
    });
    QTest::keyClick(entries, Qt::Key_Delete);
    QTRY_COMPARE(entries->count(), 0);
}

void TestModernGui::testSidebarFiltersQuickFiltersAndSort()
{
    const auto path = m_dir.filePath(QStringLiteral("filters-gui.kdbx"));
    Database db;
    QVERIFY(db.setKey(m_key));

    auto* work = new Group;
    work->setUuid(QUuid::createUuid());
    work->setName(QStringLiteral("Work"));
    work->setParent(db.rootGroup());

    auto* personal = new Group;
    personal->setUuid(QUuid::createUuid());
    personal->setName(QStringLiteral("Personal"));
    personal->setParent(db.rootGroup());

    auto* zeta = new Entry;
    zeta->setUuid(QUuid::createUuid());
    zeta->setTitle(QStringLiteral("Zeta Vault"));
    zeta->setUsername(QStringLiteral("dev@example.com"));
    zeta->setPassword(QStringLiteral("V9!k2#mQ7@pL4$xR8zT1"));
    zeta->setUrl(QStringLiteral("https://zeta.example.com"));
    zeta->setTags(QStringLiteral("work, dev"));
    zeta->setTotp(Totp::createSettings(QStringLiteral("GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ")));
    zeta->setGroup(work);

    auto* alpha = new Entry;
    alpha->setUuid(QUuid::createUuid());
    alpha->setTitle(QStringLiteral("Alpha Mail"));
    alpha->setUsername(QStringLiteral("alex@example.net"));
    alpha->setPassword(QStringLiteral("P4@sW8!rT2#mN6$vB9xQ"));
    alpha->setUrl(QStringLiteral("https://mail.example.net"));
    alpha->setTags(QStringLiteral("personal"));
    alpha->setGroup(personal);

    auto* beta = new Entry;
    beta->setUuid(QUuid::createUuid());
    beta->setTitle(QStringLiteral("Beta Legacy"));
    beta->setUsername(QStringLiteral("legacy"));
    beta->setPassword(QStringLiteral("password123"));
    beta->setTags(QStringLiteral("work, legacy"));
    beta->setGroup(work);

    QString error;
    QVERIFY2(db.saveAs(path, Database::Atomic, {}, &error), qPrintable(error));

    m_window->openDatabase(path, QStringLiteral("disposable"));
    auto* groups = m_window->findChild<QTreeWidget*>(QStringLiteral("groupTree"));
    auto* entries = m_window->findChild<QListWidget*>(QStringLiteral("entryList"));
    auto* filterTotp = m_window->findChild<QPushButton*>(QStringLiteral("filterTotpButton"));
    auto* filterUrl = m_window->findChild<QPushButton*>(QStringLiteral("filterUrlButton"));
    auto* clearFilters = m_window->findChild<QPushButton*>(QStringLiteral("clearFiltersButton"));
    auto* sortCombo = m_window->findChild<QComboBox*>(QStringLiteral("entrySortCombo"));
    QVERIFY(groups && entries && filterTotp && filterUrl && clearFilters && sortCombo);

    // Default All Items sorted A-Z
    QCOMPARE(entries->count(), 3);
    QCOMPARE(entries->item(0)->text(), QStringLiteral("Alpha Mail"));
    QCOMPARE(entries->item(1)->text(), QStringLiteral("Beta Legacy"));
    QCOMPARE(entries->item(2)->text(), QStringLiteral("Zeta Vault"));

    // Sidebar smart filter: One-time passwords
    auto* totpSidebar = findSidebarItem(groups, QStringLiteral("One-time passwords"));
    QVERIFY(totpSidebar);
    groups->setCurrentItem(totpSidebar);
    QTRY_COMPARE(entries->count(), 1);
    QCOMPARE(entries->item(0)->text(), QStringLiteral("Zeta Vault"));

    // Sidebar smart filter: Weak passwords
    auto* weakSidebar = findSidebarItem(groups, QStringLiteral("Weak passwords"));
    QVERIFY(weakSidebar);
    groups->setCurrentItem(weakSidebar);
    QTRY_COMPARE(entries->count(), 1);
    QCOMPARE(entries->item(0)->text(), QStringLiteral("Beta Legacy"));

    // Sidebar tag filter: dev
    auto* devTag = findSidebarItem(groups, QStringLiteral("dev"));
    QVERIFY(devTag);
    groups->setCurrentItem(devTag);
    QTRY_COMPARE(entries->count(), 1);
    QCOMPARE(entries->item(0)->text(), QStringLiteral("Zeta Vault"));

    // Back to All Items
    auto* allItems = findSidebarItem(groups, QStringLiteral("All Items"));
    QVERIFY(allItems);
    groups->setCurrentItem(allItems);
    QTRY_COMPARE(entries->count(), 3);

    // Quick filter chips
    filterUrl->click();
    QTRY_COMPARE(entries->count(), 2);
    QVERIFY(clearFilters->isVisible());

    filterTotp->click();
    QTRY_COMPARE(entries->count(), 1);
    QCOMPARE(entries->item(0)->text(), QStringLiteral("Zeta Vault"));

    clearFilters->click();
    QTRY_COMPARE(entries->count(), 3);
    QVERIFY(!filterUrl->isChecked());
    QVERIFY(!filterTotp->isChecked());
    QVERIFY(!clearFilters->isVisible());

    // Sort descending (Z-A)
    const int descIdx = sortCombo->findData(static_cast<int>(VaultSession::SortOrder::TitleDesc));
    QVERIFY(descIdx >= 0);
    sortCombo->setCurrentIndex(descIdx);
    QTRY_COMPARE(entries->item(0)->text(), QStringLiteral("Zeta Vault"));
    QCOMPARE(entries->item(2)->text(), QStringLiteral("Alpha Mail"));
}

void TestModernGui::testClassicBridgeSettingsDatabaseSettingsAndReports()
{
    // 1. Dark-mode AdaptiveIconEngine must recolor using QApplication::palette() without MainWindow
    {
        const auto savedPalette = QApplication::palette();
        QPalette darkPalette = savedPalette;
        darkPalette.setColor(QPalette::WindowText, QColor(240, 240, 240));
        darkPalette.setColor(QPalette::ButtonText, QColor(240, 240, 240));
        QApplication::setPalette(darkPalette);

        const QImage iconImage = icons()->icon(QStringLiteral("configure")).pixmap(QSize(16, 16)).toImage();
        int brightPixels = 0;
        for (int y = 0; y < iconImage.height(); ++y) {
            for (int x = 0; x < iconImage.width(); ++x) {
                const QRgb px = iconImage.pixel(x, y);
                if (qAlpha(px) > 128 && qGray(px) >= 180) {
                    ++brightPixels;
                }
            }
        }
        QApplication::setPalette(savedPalette);
        QVERIFY(brightPixels > 0);
    }

    // 2. Classic ApplicationSettingsWidget opens via Settings button and closes cleanly
    auto* settingsButton = m_window->findChild<QPushButton*>(QStringLiteral("settingsButton"));
    QVERIFY(settingsButton);
    settingsButton->click();
    QTRY_VERIFY(m_window->findChild<ApplicationSettingsWidget*>() != nullptr);
    QPointer<QDialog> appSettingsDialog =
        qobject_cast<QDialog*>(m_window->findChild<ApplicationSettingsWidget*>()->window());
    QVERIFY(appSettingsDialog && appSettingsDialog->isVisible());
    appSettingsDialog->reject();
    QTRY_VERIFY(appSettingsDialog.isNull());

    // 3. Classic DatabaseSettingsDialog opens for unlocked vault and closes automatically on lock
    const auto path = createDisposableVault(QStringLiteral("bridge-gui.kdbx"));
    QVERIFY(!path.isEmpty());
    m_window->openDatabase(path, QStringLiteral("disposable"));

    auto* dbSettingsAction = m_window->findChild<QAction*>(QStringLiteral("actionDatabaseSettings"));
    QVERIFY(dbSettingsAction && dbSettingsAction->isEnabled());
    dbSettingsAction->trigger();
    QTRY_VERIFY(m_window->findChild<DatabaseSettingsDialog*>() != nullptr);
    QPointer<QDialog> dbSettingsDlg = qobject_cast<QDialog*>(m_window->findChild<DatabaseSettingsDialog*>()->window());
    QVERIFY(dbSettingsDlg && dbSettingsDlg->isVisible());

    m_window->findChild<QPushButton*>(QStringLiteral("lockButton"))->click();
    QTRY_VERIFY(dbSettingsDlg.isNull());

    // 4. Classic ReportsDialog opens for unlocked vault and closes automatically on lock
    m_window->openDatabase(path, QStringLiteral("disposable"));
    auto* reportsAction = m_window->findChild<QAction*>(QStringLiteral("actionDatabaseReports"));
    QVERIFY(reportsAction && reportsAction->isEnabled());
    reportsAction->trigger();
    QTRY_VERIFY(m_window->findChild<ReportsDialog*>() != nullptr);
    QPointer<QDialog> reportsDlg = qobject_cast<QDialog*>(m_window->findChild<ReportsDialog*>()->window());
    QVERIFY(reportsDlg && reportsDlg->isVisible());

    m_window->findChild<QPushButton*>(QStringLiteral("lockButton"))->click();
    QTRY_VERIFY(reportsDlg.isNull());
}

void TestModernGui::testInterfaceAndThemeSwitcher()
{
    qunsetenv("KEEPASSXC_GUI");

    // 1. Precedence matrix for GuiFrontendRegistry::resolveId(env, cfg)
    QCOMPARE(GuiFrontendRegistry::resolveId({}, {}), QStringLiteral("classic"));
    QCOMPARE(GuiFrontendRegistry::resolveId({}, QStringLiteral("classic")), QStringLiteral("classic"));
    QCOMPARE(GuiFrontendRegistry::resolveId({}, QStringLiteral("modern")), QStringLiteral("modern"));
    QCOMPARE(GuiFrontendRegistry::resolveId({}, QStringLiteral("  MODERN  ")), QStringLiteral("modern"));
    QCOMPARE(GuiFrontendRegistry::resolveId({}, QStringLiteral("invalid")), QStringLiteral("classic"));
    QCOMPARE(GuiFrontendRegistry::resolveId(QStringLiteral("classic"), QStringLiteral("modern")),
             QStringLiteral("classic"));
    QCOMPARE(GuiFrontendRegistry::resolveId(QStringLiteral("modern"), QStringLiteral("classic")),
             QStringLiteral("modern"));
    QCOMPARE(GuiFrontendRegistry::resolveId(QStringLiteral("bogus"), QStringLiteral("modern")),
             QStringLiteral("modern"));
    QCOMPARE(GuiFrontendRegistry::resolveId(QStringLiteral("bogus"), QStringLiteral("classic")),
             QStringLiteral("classic"));

    // 2. ModernWindow toolbar Theme menu: live Dark / Light switching & Classic interface prompt
    auto* themeButton = m_window->findChild<QPushButton*>(QStringLiteral("themeButton"));
    QVERIFY(themeButton && themeButton->menu());

    auto* actionThemeDark = m_window->findChild<QAction*>(QStringLiteral("actionThemeDark"));
    auto* actionThemeLight = m_window->findChild<QAction*>(QStringLiteral("actionThemeLight"));
    auto* actionInterfaceClassic = m_window->findChild<QAction*>(QStringLiteral("actionInterface_classic"));
    QVERIFY(actionThemeDark && actionThemeLight && actionInterfaceClassic);

    actionThemeDark->trigger();
    QCOMPARE(config()->get(Config::GUI_ApplicationTheme).toString(), QStringLiteral("dark"));
    QVERIFY(kpxcApp->isDarkTheme());
    QVERIFY(actionThemeDark->isChecked());

    actionThemeLight->trigger();
    QCOMPARE(config()->get(Config::GUI_ApplicationTheme).toString(), QStringLiteral("light"));
    QVERIFY(!kpxcApp->isDarkTheme());
    QVERIFY(actionThemeLight->isChecked());

    qputenv("KEEPASSXC_GUI", "modern");
    QVERIFY(GuiFrontendRegistry::isOverriddenByEnv());
    handleNextMessageBox([](QMessageBox* box) {
        for (auto* button : box->buttons()) {
            if (box->buttonRole(button) == QMessageBox::NoRole) {
                button->click();
                return;
            }
        }
        box->reject();
    });
    actionInterfaceClassic->trigger();
    QTRY_COMPARE(config()->get(Config::GUI_Interface).toString(), QStringLiteral("classic"));
    QVERIFY(!GuiFrontendRegistry::isOverriddenByEnv());
    QVERIFY(actionInterfaceClassic->isChecked());

    auto* actionInterfaceModern = m_window->findChild<QAction*>(QStringLiteral("actionInterface_modern"));
    QVERIFY(actionInterfaceModern);

    // 3. Bridged ApplicationSettingsWidget Interface & Theme dropdowns sync back to ModernWindow
    auto* settingsButton = m_window->findChild<QPushButton*>(QStringLiteral("settingsButton"));
    QVERIFY(settingsButton);
    settingsButton->click();
    QTRY_VERIFY(m_window->findChild<ApplicationSettingsWidget*>() != nullptr);
    auto* settingsWidget = m_window->findChild<ApplicationSettingsWidget*>();
    QPointer<QDialog> appSettingsDialog = qobject_cast<QDialog*>(settingsWidget->window());
    QVERIFY(appSettingsDialog && appSettingsDialog->isVisible());

    auto* interfaceCombo = settingsWidget->findChild<QComboBox*>(QStringLiteral("interfaceComboBox"));
    auto* themeCombo = settingsWidget->findChild<QComboBox*>(QStringLiteral("themeComboBox"));
    QVERIFY(interfaceCombo && themeCombo);
    QCOMPARE(interfaceCombo->count(), 2);
    QCOMPARE(themeCombo->count(), 4);
    QCOMPARE(interfaceCombo->currentData().toString(), QStringLiteral("classic"));

    const int modernIdx = interfaceCombo->findData(QStringLiteral("modern"));
    QVERIFY(modernIdx >= 0);
    interfaceCombo->setCurrentIndex(modernIdx);

    const int darkIdx = themeCombo->findData(QStringLiteral("dark"));
    QVERIFY(darkIdx >= 0);
    themeCombo->setCurrentIndex(darkIdx);

    auto* buttonBox = settingsWidget->findChild<QDialogButtonBox*>();
    QVERIFY(buttonBox && buttonBox->button(QDialogButtonBox::Ok));
    buttonBox->button(QDialogButtonBox::Ok)->click();
    QTRY_VERIFY(appSettingsDialog.isNull());

    QCOMPARE(config()->get(Config::GUI_ApplicationTheme).toString(), QStringLiteral("dark"));
    QCOMPARE(config()->get(Config::GUI_Interface).toString(), QStringLiteral("modern"));
    QVERIFY(kpxcApp->isDarkTheme());
    QVERIFY(actionThemeDark->isChecked());
    QVERIFY(actionInterfaceModern->isChecked());

    // Reset back cleanly
    qunsetenv("KEEPASSXC_GUI");
    config()->set(Config::GUI_ApplicationTheme, QStringLiteral("auto"));
    kpxcApp->applyTheme();
}

#include "TestModernGui.moc"
