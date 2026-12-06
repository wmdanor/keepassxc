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

#include "ModernTheme.h"

#include <QFontMetrics>
#include <QIcon>
#include <QPainter>
#include <QPixmap>

#include <algorithm>

namespace
{
    QColor blend(const QColor& a, const QColor& b, qreal weightA)
    {
        const qreal t = std::clamp(weightA, 0.0, 1.0);
        return QColor::fromRgbF(a.redF() * t + b.redF() * (1.0 - t),
                                a.greenF() * t + b.greenF() * (1.0 - t),
                                a.blueF() * t + b.blueF() * (1.0 - t),
                                a.alphaF() * t + b.alphaF() * (1.0 - t));
    }

    QString rgbaCss(const QColor& color, qreal alpha)
    {
        return QStringLiteral("rgba(%1, %2, %3, %4)")
            .arg(color.red())
            .arg(color.green())
            .arg(color.blue())
            .arg(QString::number(std::clamp(alpha, 0.0, 1.0), 'f', 3));
    }
} // namespace

namespace ModernTheme
{
    ModernColors colors(const QPalette& palette)
    {
        ModernColors c;
        const auto window = palette.color(QPalette::Window);
        const auto base = palette.color(QPalette::Base);
        const auto text = palette.color(QPalette::Text);
        const auto highlight = palette.color(QPalette::Highlight);
        const auto highlightedText = palette.color(QPalette::HighlightedText);

        c.dark = window.lightness() < 128;
        c.windowBg = window;
        c.paneBg = base;
        c.cardBg = c.dark ? blend(base, window, 0.45).lighter(120) : base;
        c.cardBorder = blend(text, base, c.dark ? 0.16 : 0.14);
        c.divider = blend(text, base, c.dark ? 0.10 : 0.09);
        c.pillBg = c.dark ? blend(text, c.cardBg, 0.10) : blend(text, window, 0.06);
        c.hoverBg = blend(highlight, base, c.dark ? 0.18 : 0.12);
        c.primaryText = text;
        c.labelText = blend(text, c.cardBg, c.dark ? 0.70 : 0.64);
        c.infoText = blend(text, window, c.dark ? 0.50 : 0.46);
        c.linkText = c.dark ? QColor(QStringLiteral("#6db4ff")) : QColor(QStringLiteral("#135fd0"));
        c.accent = highlight;
        c.accentText = highlightedText;

        c.strengthBad = c.dark ? QColor(QStringLiteral("#f27474")) : QColor(QStringLiteral("#c93737"));
        c.strengthWeak = c.dark ? QColor(QStringLiteral("#f0a44b")) : QColor(QStringLiteral("#b86614"));
        c.strengthGood = c.dark ? QColor(QStringLiteral("#56c27f")) : QColor(QStringLiteral("#277e4b"));
        c.strengthExcellent = c.dark ? QColor(QStringLiteral("#5ed18f")) : QColor(QStringLiteral("#1a6b3d"));
        c.dangerText = c.dark ? QColor(QStringLiteral("#ff8a8a")) : QColor(QStringLiteral("#b92b2b"));
        c.dangerBg = rgbaCss(c.dangerText, c.dark ? 0.18 : 0.12).isEmpty() ? c.pillBg : c.dangerText;
        c.dangerBg.setAlphaF(c.dark ? 0.18 : 0.12);
        return c;
    }

    QColor strengthColor(const ModernColors& c, VaultSession::PasswordStrength::Quality quality)
    {
        switch (quality) {
        case VaultSession::PasswordStrength::Quality::Empty:
            return c.infoText;
        case VaultSession::PasswordStrength::Quality::Bad:
        case VaultSession::PasswordStrength::Quality::Poor:
            return c.strengthBad;
        case VaultSession::PasswordStrength::Quality::Weak:
            return c.strengthWeak;
        case VaultSession::PasswordStrength::Quality::Good:
            return c.strengthGood;
        case VaultSession::PasswordStrength::Quality::Excellent:
            return c.strengthExcellent;
        }
        return c.infoText;
    }

    QString buildStylesheet(const ModernColors& c)
    {
        return QStringLiteral(R"(
            QWidget#modernBody {
                background: %1;
                color: %2;
            }
            QLabel[role="paneTitle"] {
                color: %2;
                font-weight: 700;
                font-size: 13pt;
            }
            QLabel[role="entryTitle"] {
                color: %2;
                font-weight: 700;
                font-size: 15pt;
            }
            QLabel[role="sectionHeader"] {
                color: %3;
                font-weight: 700;
                font-size: 9pt;
            }
            QLabel[role="fieldLabel"] {
                color: %3;
                font-weight: 600;
                font-size: 8.5pt;
            }
            QLabel[role="fieldValue"] {
                color: %2;
                font-size: 10.5pt;
            }
            QLabel[role="fieldMono"] {
                color: %2;
                font-size: 10.5pt;
            }
            QLabel[role="totpCode"] {
                color: %2;
                font-weight: 700;
                font-size: 16pt;
            }
            QLabel[role="urlValue"] {
                color: %5;
                font-size: 10.5pt;
            }
            QLabel[role="infoText"] {
                color: %4;
                font-size: 9pt;
            }
            QLabel#editorError {
                color: %11;
                font-weight: 600;
            }
            QTreeWidget#groupTree, QListWidget#entryList {
                background: %6;
                border: 1px solid %7;
                border-radius: 8px;
                padding: 6px 4px;
                outline: 0;
            }
            QScrollArea#detailScroll, QWidget#detailViewport, QWidget#entryDetails {
                background: transparent;
            }
            QSplitter::handle {
                background: transparent;
            }
            QSplitter::handle:horizontal {
                width: 8px;
            }
            QSplitter::handle:hover {
                background: %14;
                border-radius: 3px;
            }
            QScrollBar:vertical {
                background: transparent;
                width: 8px;
                margin: 4px 2px 4px 0px;
            }
            QScrollBar::handle:vertical {
                background: %7;
                border-radius: 3px;
                min-height: 28px;
            }
            QScrollBar::handle:vertical:hover {
                background: %4;
            }
            QScrollBar:horizontal {
                background: transparent;
                height: 8px;
                margin: 0px 4px 2px 4px;
            }
            QScrollBar::handle:horizontal {
                background: %7;
                border-radius: 3px;
                min-width: 28px;
            }
            QScrollBar::handle:horizontal:hover {
                background: %4;
            }
            QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical,
            QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical,
            QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal,
            QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal {
                background: transparent;
                height: 0px;
                width: 0px;
            }
            QFrame#fieldCard {
                background: %8;
                border: 1px solid %7;
                border-radius: 8px;
            }
            QFrame#fieldDivider {
                background: %9;
                border: none;
                min-height: 1px;
                max-height: 1px;
            }
            QFrame#entryIconTile {
                background: %10;
                border: 1px solid %7;
                border-radius: 8px;
            }
            QLineEdit, QPlainTextEdit, QComboBox, QSpinBox {
                background: %6;
                color: %2;
                border: 1px solid %7;
                border-radius: 6px;
                padding: 5px 8px;
            }
            QComboBox#entrySortCombo {
                border-radius: 10px;
                padding: 3px 10px;
                font-size: 8.5pt;
            }
            QComboBox#entrySortCombo::drop-down {
                border: none;
                width: 18px;
            }
            QLineEdit:focus, QPlainTextEdit:focus, QComboBox:focus, QSpinBox:focus {
                border: 1px solid %12;
            }
            QLabel#badgePill, QLabel#tagPill {
                background: %10;
                color: %3;
                border: 1px solid %7;
                border-radius: 10px;
                padding: 2px 8px;
                font-size: 8.5pt;
            }
            QLabel#expiredPill {
                background: %13;
                color: %11;
                border: 1px solid %11;
                border-radius: 10px;
                padding: 2px 8px;
                font-size: 8.5pt;
                font-weight: 600;
            }
            QLabel#strengthPill {
                background: %10;
                border: 1px solid %7;
                border-radius: 9px;
                padding: 1px 7px;
                font-size: 8.5pt;
                font-weight: 600;
            }
            QPushButton[role="primaryAction"] {
                background: %12;
                color: %15;
                border: 1px solid %12;
                border-radius: 6px;
                padding: 5px 12px;
                font-weight: 600;
            }
            QPushButton[role="primaryAction"]:hover {
                background: %16;
                border: 1px solid %16;
            }
            QPushButton[role="primaryAction"]:disabled {
                background: %10;
                color: %4;
                border: 1px solid %9;
            }
            QPushButton[role="subtleAction"] {
                background: %10;
                color: %2;
                border: 1px solid %7;
                border-radius: 6px;
                padding: 4px 10px;
            }
            QPushButton[role="subtleAction"]:hover {
                background: %14;
                border: 1px solid %12;
            }
            QPushButton[role="subtleAction"]:checked {
                background: %12;
                color: %15;
                border: 1px solid %12;
            }
            QPushButton[role="subtleAction"]:disabled {
                background: transparent;
                color: %4;
                border: 1px solid %9;
            }
            QPushButton[role="filterChip"] {
                background: %10;
                color: %3;
                border: 1px solid %7;
                border-radius: 12px;
                padding: 3px 10px;
                font-size: 8.5pt;
            }
            QPushButton[role="filterChip"]:hover {
                background: %14;
                color: %2;
            }
            QPushButton[role="filterChip"]:checked {
                background: %12;
                color: %15;
                border: 1px solid %12;
                font-weight: 600;
            }
            QProgressBar#totpProgressBar {
                background: %9;
                border: none;
                border-radius: 2px;
            }
            QProgressBar#totpProgressBar::chunk {
                background: %12;
                border-radius: 2px;
            }
        )")
            .arg(c.windowBg.name(),
                 c.primaryText.name(),
                 c.labelText.name(),
                 c.infoText.name(),
                 c.linkText.name(),
                 c.paneBg.name(),
                 c.cardBorder.name(),
                 c.cardBg.name(),
                 c.divider.name(),
                 c.pillBg.name(),
                 c.dangerText.name(),
                 c.accent.name(),
                 rgbaCss(c.dangerText, c.dark ? 0.18 : 0.10),
                 c.hoverBg.name(),
                 c.accentText.name(),
                 (c.dark ? c.accent.lighter(114) : c.accent.darker(108)).name());
    }
} // namespace ModernTheme

SidebarDelegate::SidebarDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
{
}

void SidebarDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const auto c = ModernTheme::colors(option.palette);
    const auto kind = static_cast<ModernTheme::SidebarKind>(index.data(ModernTheme::KindRole).toInt());

    if (kind == ModernTheme::SidebarKind::SectionHeader) {
        auto font = option.font;
        font.setPointSizeF(std::max(8.0, font.pointSizeF() - 1.0));
        font.setBold(true);
        painter->setFont(font);
        painter->setPen(c.infoText);
        const auto rect = option.rect.adjusted(8, 8, -8, -2);
        painter->drawText(rect, Qt::AlignLeft | Qt::AlignBottom, index.data(Qt::DisplayRole).toString().toUpper());
        painter->restore();
        return;
    }

    const bool selected = option.state.testFlag(QStyle::State_Selected);
    const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
    const auto pillRect = option.rect.adjusted(2, 1, -2, -1);

    if (selected) {
        const auto fill = option.state.testFlag(QStyle::State_Active) ? c.accent : blend(c.accent, c.paneBg, 0.72);
        painter->setPen(Qt::NoPen);
        painter->setBrush(fill);
        painter->drawRoundedRect(pillRect, 6, 6);
    } else if (hovered) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(c.hoverBg);
        painter->drawRoundedRect(pillRect, 6, 6);
    }

    const auto contentRect = pillRect.adjusted(6, 0, -8, 0);
    int leftOffset = contentRect.left();

    const auto icon = index.data(Qt::DecorationRole).value<QIcon>();
    if (!icon.isNull()) {
        const QSize iconSize(16, 16);
        const QRect iconRect(
            leftOffset, contentRect.center().y() - iconSize.height() / 2, iconSize.width(), iconSize.height());
        icon.paint(painter, iconRect, Qt::AlignCenter, selected ? QIcon::Selected : QIcon::Normal);
        leftOffset += iconSize.width() + 7;
    }

    int rightLimit = contentRect.right();
    const auto countVar = index.data(ModernTheme::CountRole);
    if (countVar.isValid()) {
        const auto countText = QString::number(countVar.toInt());
        auto countFont = option.font;
        countFont.setPointSizeF(std::max(8.0, countFont.pointSizeF() - 0.8));
        painter->setFont(countFont);
        const QFontMetrics countFm(countFont);
        const int countWidth = countFm.horizontalAdvance(countText);
        const QRect countRect(rightLimit - countWidth, contentRect.top(), countWidth, contentRect.height());
        painter->setPen(selected ? blend(c.accentText, c.accent, 0.82) : c.infoText);
        painter->drawText(countRect, Qt::AlignRight | Qt::AlignVCenter, countText);
        rightLimit -= countWidth + 8;
    }

    auto textFont = option.font;
    if (selected) {
        textFont.setWeight(QFont::DemiBold);
    }
    painter->setFont(textFont);
    painter->setPen(selected ? c.accentText : c.primaryText);
    const QRect textRect(leftOffset, contentRect.top(), std::max(0, rightLimit - leftOffset), contentRect.height());
    const auto elided =
        QFontMetrics(textFont).elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, textRect.width());
    painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, elided);

    painter->restore();
}

QSize SidebarDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    const auto kind = static_cast<ModernTheme::SidebarKind>(index.data(ModernTheme::KindRole).toInt());
    const int height = (kind == ModernTheme::SidebarKind::SectionHeader) ? 26 : 30;
    return QSize(option.rect.width(), height);
}

EntryListDelegate::EntryListDelegate(QObject* parent)
    : QStyledItemDelegate(parent)
{
}

void EntryListDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const auto c = ModernTheme::colors(option.palette);
    const bool selected = option.state.testFlag(QStyle::State_Selected);
    const bool hovered = option.state.testFlag(QStyle::State_MouseOver);
    const auto itemRect = option.rect.adjusted(2, 2, -2, -2);

    if (selected) {
        const auto fill = option.state.testFlag(QStyle::State_Active) ? c.accent : blend(c.accent, c.paneBg, 0.72);
        painter->setPen(Qt::NoPen);
        painter->setBrush(fill);
        painter->drawRoundedRect(itemRect, 7, 7);
    } else if (hovered) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(c.hoverBg);
        painter->drawRoundedRect(itemRect, 7, 7);
    }

    const auto contentRect = itemRect.adjusted(8, 6, -8, -6);

    // 32x32 entry icon tile on the left
    const int tileSize = 32;
    const QRect tileRect(contentRect.left(), contentRect.center().y() - tileSize / 2, tileSize, tileSize);
    painter->setPen(selected ? blend(c.accentText, c.accent, 0.25) : c.cardBorder);
    painter->setBrush(selected ? blend(c.accentText, c.accent, 0.16) : c.pillBg);
    painter->drawRoundedRect(tileRect, 7, 7);

    const auto pixmap = index.data(ModernTheme::IconPixmapRole).value<QPixmap>();
    if (!pixmap.isNull()) {
        const auto scaled = pixmap.scaled(20, 20, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        const QPoint topLeft(tileRect.center().x() - scaled.width() / 2, tileRect.center().y() - scaled.height() / 2);
        painter->drawPixmap(topLeft, scaled);
    }

    // Right-aligned compact badges (2FA, Expired)
    int rightEdge = contentRect.right();
    auto badgeFont = option.font;
    badgeFont.setPointSizeF(std::max(7.5, badgeFont.pointSizeF() - 1.5));
    badgeFont.setWeight(QFont::DemiBold);
    const QFontMetrics badgeFm(badgeFont);

    const auto drawBadge = [&](const QString& text, const QColor& fg, const QColor& bg, const QColor& border) {
        const int w = badgeFm.horizontalAdvance(text) + 12;
        const int h = badgeFm.height() + 4;
        const QRect badgeRect(rightEdge - w, contentRect.center().y() - h / 2, w, h);
        painter->setPen(border);
        painter->setBrush(bg);
        painter->drawRoundedRect(badgeRect, 6, 6);
        painter->setFont(badgeFont);
        painter->setPen(fg);
        painter->drawText(badgeRect, Qt::AlignCenter, text);
        rightEdge -= w + 5;
    };

    if (index.data(ModernTheme::HasTotpRole).toBool()) {
        drawBadge(QStringLiteral("2FA"),
                  selected ? c.accentText : c.labelText,
                  selected ? blend(c.accentText, c.accent, 0.18) : c.pillBg,
                  selected ? blend(c.accentText, c.accent, 0.35) : c.cardBorder);
    }
    if (index.data(ModernTheme::ExpiredRole).toBool()) {
        drawBadge(QStringLiteral("EXP"),
                  selected ? c.accentText : c.dangerText,
                  selected ? blend(c.accentText, c.accent, 0.18) : c.dangerBg,
                  selected ? blend(c.accentText, c.accent, 0.35) : c.dangerText);
    }

    const int textLeft = tileRect.right() + 10;
    const int textWidth = std::max(0, rightEdge - textLeft);

    auto titleFont = option.font;
    titleFont.setWeight(QFont::DemiBold);
    auto subFont = option.font;
    subFont.setPointSizeF(std::max(8.0, subFont.pointSizeF() - 0.8));

    const int halfH = contentRect.height() / 2;
    const QRect titleRect(textLeft, contentRect.top(), textWidth, halfH);
    const QRect subRect(textLeft, contentRect.top() + halfH, textWidth, contentRect.height() - halfH);

    painter->setFont(titleFont);
    painter->setPen(selected ? c.accentText : c.primaryText);
    const auto title = index.data(ModernTheme::TitleRole).toString();
    painter->drawText(titleRect,
                      Qt::AlignLeft | Qt::AlignBottom,
                      QFontMetrics(titleFont).elidedText(title, Qt::ElideRight, textWidth));

    const auto subtitle = index.data(ModernTheme::SubtitleRole).toString();
    if (!subtitle.isEmpty()) {
        painter->setFont(subFont);
        painter->setPen(selected ? blend(c.accentText, c.accent, 0.82) : c.infoText);
        painter->drawText(subRect,
                          Qt::AlignLeft | Qt::AlignTop,
                          QFontMetrics(subFont).elidedText(subtitle, Qt::ElideRight, textWidth));
    }

    painter->restore();
}

QSize EntryListDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& /*index*/) const
{
    return QSize(option.rect.width(), 54);
}
