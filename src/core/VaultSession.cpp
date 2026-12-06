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

#include "VaultSession.h"

#include "core/Base32.h"
#include "core/Clock.h"
#include "core/CustomData.h"
#include "core/Database.h"
#include "core/DatabaseSave.h"
#include "core/Entry.h"
#include "core/EntryAttachments.h"
#include "core/EntryPlaceholders.h"
#include "core/EntrySearcher.h"
#include "core/Group.h"
#include "core/Metadata.h"
#include "core/PassphraseGenerator.h"
#include "core/PasswordGenerator.h"
#include "core/PasswordHealth.h"
#include "core/Totp.h"
#include "keys/FileKey.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QScopedValueRollback>
#include <QSet>

#include <algorithm>
#include <limits>
#include <utility>

namespace
{
    const auto TemplateUuid = QStringLiteral("_etm_template_uuid");
    const auto TemplateMarker = QStringLiteral("_etm_template");
    const auto TemplatePrefix = QStringLiteral("_etm_");
    const auto TemplatePosition = QStringLiteral("_etm_position_");
    const auto TemplateTitle = QStringLiteral("_etm_title_");
    const auto CustomFieldOrder = QStringLiteral("KeePassXC.CustomFieldOrder");

    void setError(QString* error, const QString& message)
    {
        if (error) {
            *error = message;
        }
    }

    bool isTotpAttribute(const QString& key)
    {
        return key == Totp::ATTRIBUTE_OTP || key == Totp::ATTRIBUTE_SEED || key == Totp::ATTRIBUTE_SETTINGS
               || key == Totp::KP2_TOTP_SECRET || key == Totp::KP2_TOTP_ALGORITHM || key == Totp::KP2_TOTP_LENGTH
               || key == Totp::KP2_TOTP_PERIOD;
    }

    bool isFieldVisible(const QString& key)
    {
        return !key.startsWith(TemplatePrefix) && !EntryAttributes::isPasskeyAttribute(key)
               && key != EntryAttributes::RememberCmdExecAttr && !isTotpAttribute(key);
    }

    bool isMasked(const EntryAttributes* attributes, const QString& key)
    {
        return key == EntryAttributes::PasswordKey || attributes->isProtected(key);
    }

    bool isCustomField(const QString& key)
    {
        return !EntryAttributes::isDefaultAttribute(key) && isFieldVisible(key);
    }

    int fieldPosition(const EntryAttributes* attributes, const QString& key)
    {
        bool valid;
        const auto position = attributes->value(TemplatePosition + key).toInt(&valid);
        return valid ? position : std::numeric_limits<int>::max();
    }

    QStringList orderedCustomFields(const QStringList& keys, const QString& savedOrder)
    {
        auto remaining = keys;
        QStringList result;
        const auto order = QJsonDocument::fromJson(savedOrder.toUtf8()).array();
        for (const auto& item : order) {
            if (item.isString() && remaining.removeOne(item.toString())) {
                result.append(item.toString());
            }
        }
        result.append(remaining);
        return result;
    }

    const Entry* findTemplate(const Database& database, const Entry& entry)
    {
        const auto link = entry.attributes()->value(TemplateUuid);
        const auto templateId = link.size() == 32 ? QUuid::fromRfc4122(QByteArray::fromHex(link.toLatin1())) : QUuid();
        const auto* definition = database.rootGroup()->findEntryByUuid(templateId);
        if (definition
            && (definition->attributes()->hasKey(TemplateMarker)
                || definition->group() == database.metadata()->entryTemplatesGroup())) {
            return definition;
        }
        return nullptr;
    }

    bool canRenameField(const EntryAttributes* attributes, const Entry* definition, const QString& key)
    {
        const auto titleKey = TemplateTitle + key;
        return isCustomField(key) && !attributes->hasKey(titleKey)
               && (!definition || !definition->attributes()->hasKey(titleKey));
    }

    bool isInSubtree(const Group* group, const Group* ancestor)
    {
        for (const auto* cursor = group; cursor != nullptr && ancestor != nullptr; cursor = cursor->parentGroup()) {
            if (cursor == ancestor) {
                return true;
            }
        }
        return false;
    }

    bool isRegularEntry(const Database& database, const Entry& entry)
    {
        return !entry.isRecycled() && !isInSubtree(entry.group(), database.metadata()->entryTemplatesGroup());
    }

    bool isWeakEntry(const Entry& entry)
    {
        const auto rawPassword = entry.password();
        if (rawPassword.isEmpty()) {
            return false;
        }
        const auto effectivePassword = EntryPlaceholders::matchReference(rawPassword).hasMatch()
                                           ? entry.resolveMultiplePlaceholders(rawPassword)
                                           : rawPassword;
        const auto quality = VaultSession::evaluatePassword(effectivePassword).quality;
        return quality == VaultSession::PasswordStrength::Quality::Bad
               || quality == VaultSession::PasswordStrength::Quality::Poor
               || quality == VaultSession::PasswordStrength::Quality::Weak;
    }

    VaultSession::EntryItem makeEntryItem(const Entry& entry)
    {
        const auto* attributes = entry.attributes();
        const auto title = attributes->isProtected(EntryAttributes::TitleKey) ? QString() : entry.title();
        const auto username = attributes->isProtected(EntryAttributes::UserNameKey) ? QString() : entry.username();
        const auto url = attributes->isProtected(EntryAttributes::URLKey) ? QString() : entry.url();
        return {entry.uuid(),
                title,
                username,
                entry.hasValidTotp(),
                entry.isRecycled(),
                entry.iconNumber(),
                entry.iconUuid(),
                url,
                entry.group() ? entry.group()->name() : QString(),
                entry.tagList(),
                entry.isExpired(),
                !entry.attachments()->isEmpty(),
                entry.timeInfo().creationTime().toLocalTime(),
                entry.timeInfo().lastModificationTime().toLocalTime()};
    }

    bool validateAndBuildTotp(const VaultSession::TotpEdit& totpEdit,
                              const QSharedPointer<Totp::Settings>& currentSettings,
                              QSharedPointer<Totp::Settings>& outSettings,
                              QString* error)
    {
        if (totpEdit.action == VaultSession::TotpEdit::Action::Keep) {
            return true;
        }
        if (totpEdit.action == VaultSession::TotpEdit::Action::Remove) {
            outSettings.reset();
            return true;
        }

        const auto input = totpEdit.secretOrUri.trimmed();
        if (input.isEmpty()) {
            setError(error, VaultSession::tr("Enter a TOTP secret key or otpauth:// URI."));
            return false;
        }

        if (input.startsWith(QStringLiteral("otpauth://"), Qt::CaseInsensitive)) {
            auto parsed = Totp::parseSettings(input);
            if (parsed.isNull()) {
                setError(error, VaultSession::tr("The otpauth:// URI is invalid."));
                return false;
            }
            const auto rawKey = parsed->key.toUpper().remove(QLatin1Char(' ')).remove(QLatin1Char('=')).toLatin1();
            if (rawKey.isEmpty() || !Base32::sanitizeInput(rawKey).startsWith(rawKey)) {
                setError(error, VaultSession::tr("The TOTP secret must be valid Base32."));
                return false;
            }
            const auto validError = Totp::checkValidSettings(parsed);
            if (!validError.isEmpty()) {
                setError(error, validError);
                return false;
            }
            outSettings = std::move(parsed);
            return true;
        }

        const auto key = input.toUpper().remove(QLatin1Char(' ')).remove(QLatin1Char('=')).toLatin1();
        const auto sanitizedKey = Base32::sanitizeInput(key);
        if (key.isEmpty() || !sanitizedKey.startsWith(key)) {
            setError(error, VaultSession::tr("The TOTP secret must be valid Base32."));
            return false;
        }

        auto digits = Totp::DEFAULT_DIGITS;
        auto step = Totp::DEFAULT_STEP;
        auto algorithm = Totp::DEFAULT_ALGORITHM;
        QString encoderShortName;
        auto format = currentSettings ? currentSettings->format : Totp::DEFAULT_FORMAT;

        if (totpEdit.steam) {
            digits = Totp::STEAM_DIGITS;
            encoderShortName = Totp::STEAM_SHORTNAME;
        } else if (totpEdit.custom) {
            if (totpEdit.digits < 1 || totpEdit.digits > 10) {
                setError(error, VaultSession::tr("TOTP digits must be between 1 and 10."));
                return false;
            }
            if (totpEdit.step < 1 || totpEdit.step > 86400) {
                setError(error, VaultSession::tr("TOTP period must be between 1 and 86400 seconds."));
                return false;
            }
            if (totpEdit.algorithm != Totp::Sha1 && totpEdit.algorithm != Totp::Sha256
                && totpEdit.algorithm != Totp::Sha512) {
                setError(error, VaultSession::tr("Unsupported TOTP algorithm."));
                return false;
            }
            digits = totpEdit.digits;
            step = totpEdit.step;
            algorithm = static_cast<Totp::Algorithm>(totpEdit.algorithm);
            if (format == Totp::StorageFormat::LEGACY) {
                format = Totp::DEFAULT_FORMAT;
            }
        }

        auto created =
            Totp::createSettings(QString::fromLatin1(key), digits, step, format, encoderShortName, algorithm);
        const auto validError = Totp::checkValidSettings(created);
        if (!validError.isEmpty()) {
            setError(error, validError);
            return false;
        }
        outSettings = std::move(created);
        return true;
    }

    void applyTotpAttributes(Entry& entry, const QSharedPointer<Totp::Settings>& settings)
    {
        auto* attributes = entry.attributes();
        const QStringList totpKeys{
            Totp::ATTRIBUTE_OTP,
            Totp::ATTRIBUTE_SEED,
            Totp::ATTRIBUTE_SETTINGS,
            Totp::KP2_TOTP_SECRET,
            Totp::KP2_TOTP_ALGORITHM,
            Totp::KP2_TOTP_LENGTH,
            Totp::KP2_TOTP_PERIOD,
        };
        for (const auto& key : totpKeys) {
            if (attributes->contains(key)) {
                attributes->remove(key);
            }
        }

        if (!settings || settings->key.isEmpty()) {
            return;
        }

        const auto text = Totp::writeSettings(settings,
                                              entry.resolveMultiplePlaceholders(entry.title()),
                                              entry.resolveMultiplePlaceholders(entry.username()));
        if (settings->format != Totp::StorageFormat::LEGACY) {
            attributes->set(Totp::ATTRIBUTE_OTP, text, true);
        } else {
            attributes->set(Totp::ATTRIBUTE_SEED, settings->key, true);
            attributes->set(Totp::ATTRIBUTE_SETTINGS, text);
        }
    }

    struct PreparedEdit
    {
        QSet<QString> keysToKeep;
        QJsonArray requestedOrder;
        QList<VaultSession::CustomFieldEdit> writes;
        QSharedPointer<Totp::Settings> totpSettings;
    };

    bool validateEntryEdit(const Database& database,
                           const Entry* existingEntry,
                           const VaultSession::EntryEdit& edit,
                           PreparedEdit& prepared,
                           QString* error)
    {
        const auto* attributes = existingEntry ? existingEntry->attributes() : nullptr;
        for (auto it = edit.standardFields.cbegin(); it != edit.standardFields.cend(); ++it) {
            if (!EntryAttributes::isDefaultAttribute(it.key())) {
                setError(error, VaultSession::tr("The field %1 is unavailable for editing.").arg(it.key()));
                return false;
            }
        }

        QSet<QString> originalKeys;
        QSet<QString> finalKeys;
        const auto* definition = existingEntry ? findTemplate(database, *existingEntry) : nullptr;
        for (const auto& field : edit.customFields) {
            if (field.originalKey
                && (!attributes || !isCustomField(*field.originalKey) || !attributes->hasKey(*field.originalKey)
                    || originalKeys.contains(*field.originalKey))) {
                setError(error, VaultSession::tr("A custom field changed while the editor was open."));
                return false;
            }

            const auto unchangedName = field.originalKey && *field.originalKey == field.key;
            if (field.originalKey && !unchangedName && !canRenameField(attributes, definition, *field.originalKey)) {
                setError(error, VaultSession::tr("The template defines the name of %1.").arg(*field.originalKey));
                return false;
            }
            if ((!unchangedName && field.key.trimmed().isEmpty()) || !isCustomField(field.key)
                || finalKeys.contains(field.key)) {
                setError(error,
                         field.key.trimmed().isEmpty()
                             ? VaultSession::tr("Enter a name for each new custom field.")
                             : VaultSession::tr("The field name %1 is reserved or already in use.").arg(field.key));
                return false;
            }

            finalKeys.insert(field.key);
            prepared.requestedOrder.append(field.key);
            if (field.originalKey) {
                originalKeys.insert(*field.originalKey);
            }
            if (unchangedName) {
                prepared.keysToKeep.insert(field.key);
                if (!field.value && attributes->isProtected(field.key) == field.protect) {
                    continue;
                }
            }

            auto write = field;
            if (!write.value) {
                write.value = field.originalKey ? attributes->value(*field.originalKey) : QString();
            }
            prepared.writes.append(std::move(write));
        }

        const auto currentTotp = existingEntry ? existingEntry->totpSettings() : QSharedPointer<Totp::Settings>();
        return validateAndBuildTotp(edit.totp, currentTotp, prepared.totpSettings, error);
    }

    void applyPreparedEdit(Entry& entry, const VaultSession::EntryEdit& edit, const PreparedEdit& prepared)
    {
        auto* attributes = entry.attributes();
        for (auto it = edit.standardFields.cbegin(); it != edit.standardFields.cend(); ++it) {
            if (it.key() == EntryAttributes::PasswordKey) {
                entry.setPassword(it.value());
            } else if (it.key() == EntryAttributes::URLKey) {
                entry.setUrl(it.value());
            } else {
                attributes->set(it.key(), it.value(), attributes->isProtected(it.key()));
            }
        }
        for (const auto& key : attributes->customKeys()) {
            if (isCustomField(key) && !prepared.keysToKeep.contains(key)) {
                attributes->remove(key);
            }
        }
        for (const auto& field : prepared.writes) {
            attributes->set(field.key, *field.value, field.protect);
        }
        if (edit.rememberCustomFieldOrder || entry.customData()->contains(CustomFieldOrder)) {
            if (prepared.requestedOrder.isEmpty()) {
                entry.customData()->remove(CustomFieldOrder);
            } else {
                const auto order = QJsonDocument(prepared.requestedOrder).toJson(QJsonDocument::Compact);
                entry.customData()->set(CustomFieldOrder, QString::fromUtf8(order));
            }
        }
        if (edit.tags) {
            entry.setTags(edit.tags->join(QLatin1Char(',')));
        }
        if (edit.totp.action != VaultSession::TotpEdit::Action::Keep) {
            applyTotpAttributes(entry, prepared.totpSettings);
        }
    }
} // namespace

VaultSession::VaultSession(QObject* parent)
    : QObject(parent)
{
}

VaultSession::~VaultSession() = default;

bool VaultSession::unlock(const QString& path, const QString& password, const QString& keyFile, QString* error)
{
    if (m_database || m_busy) {
        setError(error, tr("Lock the current database before opening another."));
        return false;
    }

    auto key = QSharedPointer<CompositeKey>::create();
    if (!password.isEmpty()) {
        key->addKey(QSharedPointer<PasswordKey>::create(password));
    }
    if (!keyFile.isEmpty()) {
        auto fileKey = QSharedPointer<FileKey>::create();
        QString keyError;
        if (!fileKey->load(keyFile, &keyError)) {
            setError(error, tr("Failed to open key file: %1").arg(keyError));
            return false;
        }
        key->addKey(fileKey);
    }

    auto database = QSharedPointer<Database>::create();
    bool opened;
    {
        // Key derivation runs a nested event loop.
        QScopedValueRollback<bool> busy(m_busy, true);
        opened = database->open(path, key, error);
        if (!opened && password.isEmpty() && !m_lockPending) {
            // Key-file-only and explicit empty-password databases have different keys.
            key->addKey(QSharedPointer<PasswordKey>::create(password));
            database = QSharedPointer<Database>::create();
            opened = database->open(path, key, error);
        }
    }
    if (std::exchange(m_lockPending, false)) {
        setError(error, tr("Unlock canceled by a lock request."));
        return false;
    }
    if (!opened) {
        return false;
    }

    m_database = std::move(database);
    m_database->updateTagList();
    emit unlockedChanged(true);
    return true;
}

bool VaultSession::adoptDatabase(const QSharedPointer<Database>& database, QString* error)
{
    if (m_database || m_busy) {
        setError(error, tr("Lock the current database before opening another."));
        return false;
    }
    if (!database || !database->key()) {
        setError(error, tr("The database is invalid or has no master key."));
        return false;
    }
    m_database = database;
    m_database->updateTagList();
    emit unlockedChanged(true);
    return true;
}

void VaultSession::lock()
{
    if (m_busy) {
        m_lockPending = true;
    } else if (m_database) {
        m_database.reset();
        emit unlockedChanged(false);
    }
}

bool VaultSession::isUnlocked() const
{
    return bool(m_database);
}

bool VaultSession::isBusy() const
{
    return m_busy;
}

bool VaultSession::hasChanges() const
{
    return m_database && m_database->isModified();
}

bool VaultSession::canEdit() const
{
    return m_database && !m_database->hasMinorVersionMismatch();
}

bool VaultSession::recycleBinEnabled() const
{
    return m_database && m_database->metadata()->recycleBinEnabled();
}

QString VaultSession::filePath() const
{
    return m_database ? m_database->filePath() : QString();
}

QSharedPointer<Database> VaultSession::legacyDatabase() const
{
    return m_database;
}

QList<VaultSession::GroupItem> VaultSession::groups() const
{
    QList<GroupItem> result;
    if (m_database) {
        const auto* recycleBin = m_database->metadata()->recycleBin();
        const auto* templatesGroup = m_database->metadata()->entryTemplatesGroup();
        for (const auto* group : m_database->rootGroup()->groupsRecursive(true)) {
            const auto* parent = group->parentGroup();
            const bool isBin = (group == recycleBin);
            const bool isTemplates = (group == templatesGroup);
            int count = 0;
            const auto groupEntries = group->entriesRecursive(false);
            if (isBin || isTemplates) {
                count = groupEntries.size();
            } else {
                for (const auto* entry : groupEntries) {
                    if (isRegularEntry(*m_database, *entry)) {
                        ++count;
                    }
                }
            }
            result.append({group->uuid(),
                           parent ? parent->uuid() : QUuid(),
                           group->name(),
                           isBin,
                           group->iconNumber(),
                           group->iconUuid(),
                           count,
                           isTemplates});
        }
    }
    return result;
}

QUuid VaultSession::defaultCreateGroup(const QUuid& preferredGroup) const
{
    if (!m_database) {
        return {};
    }
    if (!preferredGroup.isNull()) {
        if (const auto* group = m_database->rootGroup()->findGroupByUuid(preferredGroup);
            group && !group->isRecycled() && group != m_database->metadata()->entryTemplatesGroup()) {
            return group->uuid();
        }
    }
    return m_database->rootGroup()->uuid();
}

QString VaultSession::defaultUserName() const
{
    return m_database ? m_database->metadata()->defaultUserName() : QString();
}

QStringList VaultSession::tags() const
{
    return m_database ? m_database->tagList() : QStringList();
}

VaultSession::VaultSummary VaultSession::summary() const
{
    VaultSummary result;
    if (!m_database || m_busy) {
        return result;
    }
    for (const auto* entry : m_database->rootGroup()->entriesRecursive(false)) {
        if (entry->isRecycled()) {
            ++result.recycledEntries;
            continue;
        }
        if (!isRegularEntry(*m_database, *entry)) {
            continue;
        }
        ++result.totalEntries;
        if (entry->hasValidTotp()) {
            ++result.totpEntries;
        }
        if (isWeakEntry(*entry)) {
            ++result.weakEntries;
        }
        if (entry->isExpired()) {
            ++result.expiredEntries;
        }
    }
    return result;
}

QList<VaultSession::TagItem> VaultSession::tagItems() const
{
    QList<TagItem> result;
    if (!m_database || m_busy) {
        return result;
    }
    QHash<QString, int> counts;
    for (const auto* entry : m_database->rootGroup()->entriesRecursive(false)) {
        if (!isRegularEntry(*m_database, *entry)) {
            continue;
        }
        for (const auto& tag : entry->tagList()) {
            counts[tag] += 1;
        }
    }
    result.reserve(counts.size());
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        result.append({it.key(), it.value()});
    }
    std::sort(result.begin(), result.end(), [](const TagItem& a, const TagItem& b) {
        return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
    });
    return result;
}

QList<VaultSession::EntryItem> VaultSession::entries(const QUuid& group, const QString& query) const
{
    return entries(EntryFilter{SmartFilter::None, group, {}, query, false, false, SortOrder::Default});
}

QList<VaultSession::EntryItem> VaultSession::entries(const EntryFilter& filter) const
{
    QList<EntryItem> result;
    if (!m_database || m_busy) {
        return result;
    }

    const auto queryTrimmed = filter.query.trimmed();
    EntrySearcher searcher(false, true);
    QList<Entry*> candidates;
    bool requireRegular = false;

    switch (filter.smart) {
    case SmartFilter::None: {
        const auto* base = m_database->rootGroup()->findGroupByUuid(filter.groupId);
        if (!base) {
            return result;
        }
        const bool inBin = isInSubtree(base, m_database->metadata()->recycleBin());
        candidates = queryTrimmed.isEmpty() ? base->entries() : searcher.search(filter.query, base, inBin);
        break;
    }
    case SmartFilter::RecycleBin: {
        const auto* recycleBin = m_database->metadata()->recycleBin();
        if (!recycleBin) {
            return result;
        }
        candidates = queryTrimmed.isEmpty() ? recycleBin->entriesRecursive(false)
                                            : searcher.search(filter.query, recycleBin, true);
        break;
    }
    case SmartFilter::AllItems:
    case SmartFilter::WithTotp:
    case SmartFilter::Weak:
    case SmartFilter::Expired:
    case SmartFilter::Tag:
        requireRegular = true;
        candidates = queryTrimmed.isEmpty() ? m_database->rootGroup()->entriesRecursive(false)
                                            : searcher.search(filter.query, m_database->rootGroup());
        break;
    }

    for (const auto* entry : candidates) {
        if (!entry) {
            continue;
        }
        if (requireRegular && !isRegularEntry(*m_database, *entry)) {
            continue;
        }
        switch (filter.smart) {
        case SmartFilter::WithTotp:
            if (!entry->hasValidTotp()) {
                continue;
            }
            break;
        case SmartFilter::Weak:
            if (!isWeakEntry(*entry)) {
                continue;
            }
            break;
        case SmartFilter::Expired:
            if (!entry->isExpired()) {
                continue;
            }
            break;
        case SmartFilter::Tag:
            if (filter.tag.isEmpty() || !entry->tagList().contains(filter.tag)) {
                continue;
            }
            break;
        case SmartFilter::None:
        case SmartFilter::AllItems:
        case SmartFilter::RecycleBin:
            break;
        }

        if (filter.onlyWithTotp && !entry->hasValidTotp()) {
            continue;
        }
        if (filter.onlyWithUrl
            && (entry->attributes()->isProtected(EntryAttributes::URLKey) || entry->url().trimmed().isEmpty())) {
            continue;
        }

        result.append(makeEntryItem(*entry));
    }

    switch (filter.sort) {
    case SortOrder::Default:
        break;
    case SortOrder::TitleAsc:
        std::stable_sort(result.begin(), result.end(), [](const EntryItem& a, const EntryItem& b) {
            const int cmp = QString::compare(a.title, b.title, Qt::CaseInsensitive);
            return cmp != 0 ? cmp < 0 : a.id < b.id;
        });
        break;
    case SortOrder::TitleDesc:
        std::stable_sort(result.begin(), result.end(), [](const EntryItem& a, const EntryItem& b) {
            const int cmp = QString::compare(a.title, b.title, Qt::CaseInsensitive);
            return cmp != 0 ? cmp > 0 : a.id < b.id;
        });
        break;
    case SortOrder::ModifiedDesc:
        std::stable_sort(result.begin(), result.end(), [](const EntryItem& a, const EntryItem& b) {
            if (a.lastModificationTime != b.lastModificationTime) {
                return a.lastModificationTime > b.lastModificationTime;
            }
            return QString::compare(a.title, b.title, Qt::CaseInsensitive) < 0;
        });
        break;
    case SortOrder::CreatedDesc:
        std::stable_sort(result.begin(), result.end(), [](const EntryItem& a, const EntryItem& b) {
            if (a.creationTime != b.creationTime) {
                return a.creationTime > b.creationTime;
            }
            return QString::compare(a.title, b.title, Qt::CaseInsensitive) < 0;
        });
        break;
    }

    return result;
}

VaultSession::EntryDetails VaultSession::details(const QUuid& id) const
{
    EntryDetails result;
    const auto* entry = m_database && !m_busy ? m_database->rootGroup()->findEntryByUuid(id) : nullptr;
    if (!entry) {
        return result;
    }

    result.groupId = entry->group() ? entry->group()->uuid() : QUuid();
    result.groupName = entry->group() ? entry->group()->name() : QString();
    result.iconNumber = entry->iconNumber();
    result.iconUuid = entry->iconUuid();
    result.recycled = entry->isRecycled();
    result.canRestore = result.recycled;
    result.expired = entry->isExpired();
    if (entry->timeInfo().expires()) {
        result.expiryTime = entry->timeInfo().expiryTime().toLocalTime();
    }
    result.tags = entry->tagList();
    const auto rawPassword = entry->password();
    const auto effectivePassword = EntryPlaceholders::matchReference(rawPassword).hasMatch()
                                       ? entry->resolveMultiplePlaceholders(rawPassword)
                                       : rawPassword;
    result.passwordStrength = evaluatePassword(effectivePassword);
    result.creationTime = entry->timeInfo().creationTime().toLocalTime();
    result.lastModificationTime = entry->timeInfo().lastModificationTime().toLocalTime();

    const auto totpSettings = entry->totpSettings();
    if (totpSettings) {
        result.totp.configured = true;
        result.totp.valid = entry->hasValidTotp();
        result.totp.step = totpSettings->step;
        result.totp.digits = totpSettings->digits;
        result.totp.steam = totpSettings->encoder.shortName == Totp::STEAM_SHORTNAME;
        result.totp.algorithm = static_cast<int>(totpSettings->algorithm);
    }

    const auto* attributes = entry->attributes();
    auto keys = EntryAttributes::DefaultAttributes;
    auto custom = attributes->customKeys();

    // KeePass2Android stores links as hex UUIDs in entry strings, and field
    // presentation as strings on the referenced entry.
    const auto* definition = findTemplate(*m_database, *entry);
    const EntryAttributes* templateFields = nullptr;
    if (definition) {
        templateFields = definition->attributes();
        if (!isMasked(templateFields, EntryAttributes::TitleKey)) {
            result.templateName = definition->title();
        }
        std::stable_sort(custom.begin(), custom.end(), [templateFields](const QString& first, const QString& second) {
            return fieldPosition(templateFields, first) < fieldPosition(templateFields, second);
        });
    }
    keys.append(orderedCustomFields(custom, entry->customData()->value(CustomFieldOrder)));

    for (const auto& key : keys) {
        if (!isFieldVisible(key)) {
            continue;
        }
        auto name = key == EntryAttributes::UserNameKey ? tr("Username") : key;
        if (templateFields) {
            const auto titleKey = TemplateTitle + key;
            if (!templateFields->isProtected(titleKey) && !templateFields->value(titleKey).isEmpty()) {
                name = templateFields->value(titleKey);
            }
        }
        const auto value = attributes->value(key);
        const auto masked = isMasked(attributes, key);
        result.fields.append({key,
                              name,
                              masked ? QString() : value,
                              masked,
                              !value.isEmpty(),
                              !EntryAttributes::isDefaultAttribute(key),
                              canRenameField(attributes, definition, key)});
    }
    return result;
}

QByteArray VaultSession::customIconData(const QUuid& iconUuid) const
{
    if (!m_database || m_busy || iconUuid.isNull() || !m_database->metadata()->hasCustomIcon(iconUuid)) {
        return {};
    }
    return m_database->metadata()->customIcon(iconUuid).data;
}

QString VaultSession::fieldValue(const QUuid& id, const QString& key) const
{
    const auto* entry = m_database && !m_busy ? m_database->rootGroup()->findEntryByUuid(id) : nullptr;
    return entry && isFieldVisible(key) ? entry->attributes()->value(key) : QString();
}

VaultSession::TotpCode VaultSession::totpCode(const QUuid& id) const
{
    TotpCode result;
    const auto* entry = m_database && !m_busy ? m_database->rootGroup()->findEntryByUuid(id) : nullptr;
    if (!entry || !entry->hasValidTotp()) {
        return result;
    }

    const auto settings = entry->totpSettings();
    bool valid = false;
    const auto code = entry->totp(&valid);
    if (!valid || !settings || settings->step == 0) {
        return result;
    }

    const auto epoch = Clock::currentSecondsSinceEpoch();
    result.valid = true;
    result.code = code;
    result.stepSeconds = settings->step;
    result.remainingSeconds = settings->step - (epoch % settings->step);
    result.steam = settings->encoder.shortName == Totp::STEAM_SHORTNAME;
    return result;
}

QUrl VaultSession::launchUrl(const QUuid& id, QString* error) const
{
    const auto* entry = m_database && !m_busy ? m_database->rootGroup()->findEntryByUuid(id) : nullptr;
    if (!entry) {
        setError(error, tr("The entry is unavailable."));
        return {};
    }

    const auto rawUrl = entry->resolveMultiplePlaceholders(entry->url()).trimmed();
    if (rawUrl.isEmpty()) {
        setError(error, tr("This entry has no URL."));
        return {};
    }
    if (rawUrl.startsWith(QStringLiteral("cmd://"), Qt::CaseInsensitive)) {
        setError(error, tr("Command URLs (cmd://) are not supported."));
        return {};
    }
    if (rawUrl.startsWith(QStringLiteral("kdbx://"), Qt::CaseInsensitive)) {
        setError(error, tr("Database URLs (kdbx://) are not supported."));
        return {};
    }

    const QUrl url(entry->webUrl());
    if (!url.isValid() || (url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("https"))
        || url.host().isEmpty()) {
        setError(error, tr("Only http:// and https:// URLs can be opened."));
        return {};
    }
    return url;
}

QUuid VaultSession::createEntry(const QUuid& group, const EntryEdit& edit, QString* error)
{
    auto* target = canEdit() && !m_busy ? m_database->rootGroup()->findGroupByUuid(group) : nullptr;
    if (!target || target->isRecycled()) {
        setError(error, tr("Select a valid group before creating an entry."));
        return {};
    }

    PreparedEdit prepared;
    if (!validateEntryEdit(*m_database, nullptr, edit, prepared, error)) {
        return {};
    }

    auto* entry = new Entry();
    entry->setUuid(QUuid::createUuid());
    const auto* meta = m_database->metadata();
    auto* attributes = entry->attributes();
    attributes->set(EntryAttributes::TitleKey, QString(), meta->protectTitle());
    attributes->set(EntryAttributes::UserNameKey, meta->defaultUserName(), meta->protectUsername());
    attributes->set(EntryAttributes::PasswordKey, QString(), meta->protectPassword());
    attributes->set(EntryAttributes::URLKey, QString(), meta->protectUrl());
    attributes->set(EntryAttributes::NotesKey, QString(), meta->protectNotes());
    target->applyGroupIconOnCreateTo(entry);
    entry->setGroup(target);

    applyPreparedEdit(*entry, edit, prepared);
    m_database->updateTagList();
    return entry->uuid();
}

bool VaultSession::updateEntry(const QUuid& id, const EntryEdit& edit, QString* error)
{
    auto* entry = canEdit() && !m_busy ? m_database->rootGroup()->findEntryByUuid(id) : nullptr;
    if (!entry) {
        setError(error, tr("The entry is unavailable for editing."));
        return false;
    }

    PreparedEdit prepared;
    if (!validateEntryEdit(*m_database, entry, edit, prepared, error)) {
        return false;
    }

    entry->beginUpdate();
    applyPreparedEdit(*entry, edit, prepared);
    entry->endUpdate();
    m_database->updateTagList();
    return true;
}

QUuid VaultSession::duplicateEntry(const QUuid& id, QString* error)
{
    auto* entry = canEdit() && !m_busy ? m_database->rootGroup()->findEntryByUuid(id) : nullptr;
    if (!entry || entry->isRecycled() || !entry->group()) {
        setError(error, tr("The entry cannot be duplicated."));
        return {};
    }

    auto* clone = entry->clone(Entry::CloneDefault | Entry::CloneRenameTitle);
    clone->setGroup(entry->group());
    m_database->updateTagList();
    return clone->uuid();
}

int VaultSession::referenceCount(const QUuid& id) const
{
    const auto* entry = m_database && !m_busy ? m_database->rootGroup()->findEntryByUuid(id) : nullptr;
    if (!entry) {
        return 0;
    }
    auto references = m_database->rootGroup()->referencesRecursive(entry);
    references.removeAll(const_cast<Entry*>(entry));
    return references.size();
}

bool VaultSession::recycleEntry(const QUuid& id, QString* error)
{
    auto* entry = canEdit() && !m_busy ? m_database->rootGroup()->findEntryByUuid(id) : nullptr;
    if (!entry || entry->isRecycled()) {
        setError(error, tr("The entry cannot be moved to the Recycle Bin."));
        return false;
    }
    if (!recycleBinEnabled()) {
        setError(error, tr("Recycle Bin is disabled for this database."));
        return false;
    }

    m_database->recycleEntry(entry);
    m_database->updateTagList();
    return true;
}

bool VaultSession::restoreEntry(const QUuid& id, QString* error)
{
    auto* entry = canEdit() && !m_busy ? m_database->rootGroup()->findEntryByUuid(id) : nullptr;
    if (!entry || !entry->isRecycled()) {
        setError(error, tr("Only entries in the Recycle Bin can be restored."));
        return false;
    }

    auto* target = entry->previousParentGroup();
    if (!target || target->isRecycled()) {
        target = m_database->rootGroup();
    }
    entry->setGroup(target, false);
    entry->setPreviousParentGroup(nullptr);
    m_database->updateTagList();
    return true;
}

bool VaultSession::deleteEntryPermanently(const QUuid& id, ReferenceHandling references, QString* error)
{
    auto* entry = canEdit() && !m_busy ? m_database->rootGroup()->findEntryByUuid(id) : nullptr;
    if (!entry) {
        setError(error, tr("The entry is unavailable for deletion."));
        return false;
    }

    if (references == ReferenceHandling::Overwrite) {
        auto referencing = m_database->rootGroup()->referencesRecursive(entry);
        referencing.removeAll(entry);
        for (auto* ref : referencing) {
            ref->beginUpdate();
            ref->replaceReferencesWithValues(entry);
            ref->endUpdate();
        }
    }

    delete entry;
    m_database->updateTagList();
    return true;
}

bool VaultSession::save(QString* error)
{
    if (!canEdit() || m_busy) {
        setError(error, tr("The database is unavailable for saving."));
        return false;
    }
    if (!hasChanges()) {
        return true;
    }

    bool saved;
    {
        QScopedValueRollback<bool> busy(m_busy, true);
        saved = saveDatabaseWithSettings(*m_database, {}, error);
    }
    if (std::exchange(m_lockPending, false)) {
        lock();
    }
    return saved;
}

bool VaultSession::saveAs(const QString& filePath, QString* error)
{
    if (!isUnlocked() || m_busy || filePath.isEmpty()) {
        setError(error, tr("The database is unavailable for saving."));
        return false;
    }

    bool saved;
    {
        QScopedValueRollback<bool> busy(m_busy, true);
        saved = saveDatabaseWithSettings(*m_database, filePath, error);
    }
    if (std::exchange(m_lockPending, false)) {
        lock();
    }
    return saved;
}

VaultSession::PasswordStrength VaultSession::evaluatePassword(const QString& password)
{
    PasswordStrength result;
    if (password.isEmpty()) {
        return result;
    }

    PasswordHealth health(password);
    result.entropy = health.entropy();
    result.score = health.score();
    switch (health.quality()) {
    case PasswordHealth::Quality::Bad:
        result.quality = PasswordStrength::Quality::Bad;
        break;
    case PasswordHealth::Quality::Poor:
        result.quality = PasswordStrength::Quality::Poor;
        break;
    case PasswordHealth::Quality::Weak:
        result.quality = PasswordStrength::Quality::Weak;
        break;
    case PasswordHealth::Quality::Good:
        result.quality = PasswordStrength::Quality::Good;
        break;
    case PasswordHealth::Quality::Excellent:
        result.quality = PasswordStrength::Quality::Excellent;
        break;
    }
    return result;
}

VaultSession::PasswordOptions VaultSession::defaultPasswordOptions()
{
    PasswordGenerator generator;
    generator.loadSettingsFromConfig();

    PasswordOptions options;
    options.length = qBound(8, generator.getLength(), 128);
    const auto classes = generator.getActiveClasses();
    options.lower = classes.testFlag(PasswordGenerator::LowerLetters);
    options.upper = classes.testFlag(PasswordGenerator::UpperLetters);
    options.numbers = classes.testFlag(PasswordGenerator::Numbers);
    options.symbols = (classes & PasswordGenerator::SpecialCharacters) != PasswordGenerator::NoClass;
    options.excludeLookAlike = generator.getFlags().testFlag(PasswordGenerator::ExcludeLookAlike);
    if (!options.lower && !options.upper && !options.numbers && !options.symbols) {
        options.lower = true;
        options.upper = true;
        options.numbers = true;
    }
    return options;
}

QString VaultSession::generatePassword(const PasswordOptions& options, QString* error)
{
    if (options.length < 1 || options.length > 256) {
        setError(error, tr("Password length must be between 1 and 256 characters."));
        return {};
    }

    PasswordGenerator::CharClasses classes = PasswordGenerator::NoClass;
    if (options.lower) {
        classes |= PasswordGenerator::LowerLetters;
    }
    if (options.upper) {
        classes |= PasswordGenerator::UpperLetters;
    }
    if (options.numbers) {
        classes |= PasswordGenerator::Numbers;
    }
    if (options.symbols) {
        classes |= PasswordGenerator::SpecialCharacters;
    }
    if (classes == PasswordGenerator::NoClass) {
        setError(error, tr("Select at least one character group."));
        return {};
    }

    PasswordGenerator::GeneratorFlags baseFlags = PasswordGenerator::NoFlags;
    if (options.excludeLookAlike) {
        baseFlags |= PasswordGenerator::ExcludeLookAlike;
    }

    PasswordGenerator generator;
    generator.setLength(options.length);
    generator.setCharClasses(classes);
    generator.setFlags(baseFlags | PasswordGenerator::CharFromEveryGroup);
    if (!generator.isValid()) {
        generator.setFlags(baseFlags);
    }
    if (!generator.isValid()) {
        setError(error, tr("Unable to generate a password with the selected options."));
        return {};
    }
    return generator.generatePassword();
}

bool VaultSession::isPassphraseAvailable()
{
    PassphraseGenerator generator;
    return generator.isWordListValid();
}

QString VaultSession::generatePassphrase(const PassphraseOptions& options, QString* error)
{
    PassphraseGenerator generator;
    if (!generator.isWordListValid()) {
        setError(error, tr("Passphrase word list is unavailable."));
        return {};
    }

    generator.setWordCount(qBound(1, options.wordCount, 20));
    generator.setWordSeparator(options.separator);
    switch (options.wordCase) {
    case 1:
        generator.setWordCase(PassphraseGenerator::TITLECASE);
        break;
    case 2:
        generator.setWordCase(PassphraseGenerator::UPPERCASE);
        break;
    case 3:
        generator.setWordCase(PassphraseGenerator::MIXEDCASE);
        break;
    default:
        generator.setWordCase(PassphraseGenerator::LOWERCASE);
        break;
    }
    return generator.generatePassphrase();
}
