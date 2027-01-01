/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 HandsomeTurtle0307
 */

#include "ModernInputs.h"

#include "IconFactory.h"
#include "Theme.h"

#include <QEnterEvent>
#include <QFontMetrics>
#include <QHideEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QScreen>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QVariantAnimation>
#include <QWheelEvent>

namespace {

constexpr int kPopupShadow = 10;
constexpr int kPopupGap = 6;
constexpr int kPopupRadius = 12;
constexpr int kPopupPadding = 6;
constexpr int kItemHeight = 34;
constexpr int kMaxVisibleRows = 9;
constexpr int kArrowZone = 34;

QColor mix(const QColor &first, const QColor &second, qreal amount)
{
    const qreal t = qBound(0.0, amount, 1.0);
    return QColor::fromRgbF(first.redF() + (second.redF() - first.redF()) * t,
                            first.greenF() + (second.greenF() - first.greenF()) * t,
                            first.blueF() + (second.blueF() - first.blueF()) * t,
                            first.alphaF() + (second.alphaF() - first.alphaF()) * t);
}

QColor surfaceFill(qreal progress)
{
    if (!Theme::isDarkMode()) {
        return QColor(255, 255, 255, 236);
    }
    return QColor(255, 255, 255, int(6 + 5 * progress));
}

QColor surfaceBorder(qreal progress)
{
    if (!Theme::isDarkMode()) {
        return QColor(23, 36, 58, int(40 + 55 * progress));
    }
    return QColor(255, 255, 255, int(22 + 40 * progress));
}

} // namespace

ModernLineEdit::ModernLineEdit(QWidget *parent)
    : QLineEdit(parent)
{
    setFrame(false);
    setAttribute(Qt::WA_Hover, true);
    setMinimumHeight(34);
    setStyleSheet(QStringLiteral(
        "QLineEdit { background: transparent; border: none; padding: 7px 10px;"
        "color: %1; selection-background-color: rgba(110, 231, 183, 90);"
        "selection-color: #FFFFFF; }"
        "QLineEdit:disabled { color: %2; }")
        .arg(Theme::TextPrimary.name(), Theme::TextMuted.name()));
    QPalette palette = this->palette();
    palette.setColor(QPalette::PlaceholderText, Theme::TextMuted);
    setPalette(palette);

    m_animation = new QVariantAnimation(this);
    m_animation->setDuration(Theme::MotionFast);
    m_animation->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_animation, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &value) {
        m_progress = qBound(0.0, value.toReal(), 1.0);
        update();
    });
}

ModernLineEdit::ModernLineEdit(const QString &text, QWidget *parent)
    : ModernLineEdit(parent)
{
    setText(text);
}

qreal ModernLineEdit::targetProgress() const
{
    if (!isEnabled()) {
        return 0.0;
    }
    if (hasFocus()) {
        return 1.0;
    }
    return underMouse() ? 0.45 : 0.0;
}

void ModernLineEdit::animateProgress(qreal target)
{
    if (!Theme::animationsEnabled()) {
        m_animation->stop();
        m_progress = target;
        update();
        return;
    }
    m_animation->stop();
    m_animation->setStartValue(m_progress);
    m_animation->setEndValue(target);
    m_animation->start();
}

void ModernLineEdit::focusInEvent(QFocusEvent *event)
{
    QLineEdit::focusInEvent(event);
    animateProgress(targetProgress());
}

void ModernLineEdit::focusOutEvent(QFocusEvent *event)
{
    QLineEdit::focusOutEvent(event);
    animateProgress(targetProgress());
}

void ModernLineEdit::enterEvent(QEnterEvent *event)
{
    QLineEdit::enterEvent(event);
    animateProgress(targetProgress());
}

void ModernLineEdit::leaveEvent(QEvent *event)
{
    QLineEdit::leaveEvent(event);
    animateProgress(targetProgress());
}

void ModernLineEdit::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const QColor fill = isEnabled() ? surfaceFill(m_progress)
                                    : (Theme::isDarkMode()
                                           ? QColor(255, 255, 255, 3)
                                           : QColor(255, 255, 255, 160));
    QColor border = isEnabled() ? surfaceBorder(m_progress)
                                : (Theme::isDarkMode()
                                       ? QColor(255, 255, 255, 14)
                                       : QColor(23, 36, 58, 24));
    if (hasFocus() && isEnabled()) {
        border = mix(border, Theme::Accent, 0.62 * m_progress);
        border.setAlpha(Theme::isDarkMode()
                            ? int(65 + 70 * m_progress)
                            : int(70 + 65 * m_progress));
    }

    painter.setBrush(fill);
    painter.setPen(QPen(border, 1.0));
    painter.drawRoundedRect(bounds, 10.0, 10.0);
    painter.end();

    QLineEdit::paintEvent(event);
}

// ---------------------------------------------------------------------------
// Self-drawn combo popup. Replaces QComboBox's native popup container entirely
// (no native frame, no scroller arrows), keeping only one rounded card.
// ---------------------------------------------------------------------------

class ModernComboPopup : public QWidget
{
public:
    explicit ModernComboPopup(ModernComboBox *combo)
        : QWidget(combo,
                  Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
        , m_combo(combo)
    {
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setFocusPolicy(Qt::StrongFocus);
        setMouseTracking(true);
        setFont(combo->font());
        setVisible(false);

        m_revealAnimation = new QVariantAnimation(this);
        m_revealAnimation->setDuration(150);
        m_revealAnimation->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_revealAnimation, &QVariantAnimation::valueChanged, this,
                [this](const QVariant &value) {
            m_reveal = qBound(0.0, value.toReal(), 1.0);
            update();
        });
    }

    void detach() { m_combo = nullptr; }

    void prepareForShow(int maxRows)
    {
        if (!m_combo) {
            return;
        }
        m_hoverIndex = -1;
        m_activeIndex = m_combo->m_currentIndex;
        if (m_activeIndex < 0 && !m_combo->m_items.isEmpty()) {
            m_activeIndex = 0;
        }
        m_scroll = 0;

        const QFontMetrics fm(font());
        int widest = 0;
        for (const ModernComboBox::Item &item : m_combo->m_items) {
            widest = qMax(widest, fm.horizontalAdvance(item.text));
        }
        const int wanted = widest + 12 + 12 + 30;
        m_contentWidth = qMax(m_combo->width(), qMin(wanted, 460));

        const int total = m_combo->m_items.size();
        m_visibleRows = qBound(1, qMin(total, qMax(1, maxRows)), qMax(1, total));
        m_viewportHeight = m_visibleRows * kItemHeight;
        m_maxScroll = qMax(0, total * kItemHeight - m_viewportHeight);
        ensureActiveVisible();
    }

    QSize totalSize() const
    {
        return QSize(m_contentWidth + 2 * kPopupShadow,
                     m_viewportHeight + 2 * kPopupPadding + 2 * kPopupShadow);
    }

    void startReveal()
    {
        m_revealAnimation->stop();
        if (!Theme::animationsEnabled()) {
            m_reveal = 1.0;
            update();
            return;
        }
        m_reveal = 0.0;
        m_revealAnimation->setStartValue(0.0);
        m_revealAnimation->setEndValue(1.0);
        m_revealAnimation->start();
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (!m_combo) {
            return;
        }
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setOpacity(m_reveal);
        painter.translate(0.0, (1.0 - m_reveal) * 6.0);

        const QRectF card = cardRect();
        const bool dark = Theme::isDarkMode();

        for (int i = kPopupShadow; i >= 1; --i) {
            const qreal t = qreal(i) / kPopupShadow;
            const QColor shade(0, 0, 0, int(52.0 * (1.0 - t) * (1.0 - t)) + 2);
            const qreal grow = i * 0.7;
            const QRectF layer = card.adjusted(-grow, -grow + 3.0, grow, grow + 3.0);
            painter.setPen(Qt::NoPen);
            painter.setBrush(shade);
            painter.drawRoundedRect(layer, kPopupRadius + grow * 0.6,
                                    kPopupRadius + grow * 0.6);
        }

        painter.setBrush(dark ? QColor(21, 28, 36) : QColor(255, 255, 255));
        painter.setPen(QPen(dark ? QColor(255, 255, 255, 30)
                                 : QColor(23, 36, 58, 36),
                            1.0));
        painter.drawRoundedRect(card.adjusted(0.5, 0.5, -0.5, -0.5),
                                kPopupRadius, kPopupRadius);

        const QRectF list = listRect();
        const int count = m_combo->m_items.size();
        const int scrollbarSpace = m_maxScroll > 0 ? 6 : 0;
        const QFontMetrics fm(font());

        painter.save();
        painter.setClipRect(list);
        for (int i = 0; i < count; ++i) {
            const qreal top = list.top() + i * kItemHeight - m_scroll;
            if (top + kItemHeight <= list.top() || top >= list.bottom()) {
                continue;
            }
            const QRectF row(list.left(), top, list.width() - scrollbarSpace,
                             kItemHeight);
            const bool selected = i == m_combo->m_currentIndex;
            const bool hovered = i == m_hoverIndex;
            if (selected || hovered) {
                QColor highlight;
                if (selected && hovered) {
                    highlight = dark ? QColor(110, 231, 183, 46)
                                     : QColor(52, 211, 153, 50);
                } else if (selected) {
                    highlight = dark ? QColor(110, 231, 183, 30)
                                     : QColor(52, 211, 153, 36);
                } else {
                    highlight = dark ? QColor(255, 255, 255, 16)
                                     : QColor(23, 36, 58, 14);
                }
                painter.setPen(Qt::NoPen);
                painter.setBrush(highlight);
                painter.drawRoundedRect(row.adjusted(0.0, 1.5, 0.0, -1.5), 8.0, 8.0);
            }

            const QColor textColor = selected
                ? (dark ? Theme::Accent : QColor(4, 120, 87))
                : Theme::TextPrimary;
            const QRectF textRect = row.adjusted(12.0, 0.0,
                                                 -(selected ? 30.0 : 10.0), 0.0);
            painter.setPen(textColor);
            painter.setFont(font());
            const QString label = fm.elidedText(m_combo->m_items.at(i).text,
                                                Qt::ElideRight,
                                                int(textRect.width()));
            painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, label);
            if (selected) {
                const QRectF checkRect(row.right() - 28.0,
                                       row.center().y() - 8.0, 16.0, 16.0);
                Icons::paint(painter, Icons::Type::Check, checkRect, textColor, 1.8);
            }
        }
        painter.restore();

        if (m_maxScroll > 0) {
            const qreal trackTop = list.top() + 3.0;
            const qreal trackHeight = list.height() - 6.0;
            const qreal contentHeight = qreal(count) * kItemHeight;
            const qreal thumbHeight =
                qMax(22.0, trackHeight * m_viewportHeight / contentHeight);
            const qreal thumbTop =
                trackTop + (trackHeight - thumbHeight) * (qreal(m_scroll) / m_maxScroll);
            painter.setPen(Qt::NoPen);
            painter.setBrush(dark ? QColor(255, 255, 255, 46)
                                  : QColor(23, 36, 58, 46));
            painter.drawRoundedRect(QRectF(list.right() - 4.0, thumbTop, 3.0, thumbHeight),
                                    1.5, 1.5);
        }
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        const int row = rowAt(event->position());
        if (row != m_hoverIndex) {
            m_hoverIndex = row;
            if (row >= 0) {
                m_activeIndex = row;
            }
            update();
        }
        setCursor(row >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
    }

    void leaveEvent(QEvent *) override
    {
        if (m_hoverIndex != -1) {
            m_hoverIndex = -1;
            update();
        }
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            const int row = rowAt(event->position());
            if (row >= 0) {
                choose(row);
            } else if (m_combo && !cardRect().contains(event->position())) {
                m_combo->hidePopup();
            }
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void wheelEvent(QWheelEvent *event) override
    {
        if (m_maxScroll <= 0) {
            event->accept();
            return;
        }
        const int delta = event->angleDelta().y();
        if (delta != 0) {
            const int steps = delta / 120 != 0 ? delta / 120 : (delta > 0 ? 1 : -1);
            m_scroll = qBound(0, m_scroll - steps * kItemHeight * 2, m_maxScroll);
            if (m_combo) {
                m_hoverIndex = rowAt(event->position());
            }
            update();
        }
        event->accept();
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (!m_combo) {
            QWidget::keyPressEvent(event);
            return;
        }
        const int count = m_combo->m_items.size();
        if (count <= 0) {
            QWidget::keyPressEvent(event);
            return;
        }
        switch (event->key()) {
        case Qt::Key_Up:
            m_activeIndex = qMax(0, m_activeIndex - 1);
            break;
        case Qt::Key_Down:
            m_activeIndex = qMin(count - 1, m_activeIndex + 1);
            break;
        case Qt::Key_PageUp:
            m_activeIndex = qMax(0, m_activeIndex - m_visibleRows);
            break;
        case Qt::Key_PageDown:
            m_activeIndex = qMin(count - 1, m_activeIndex + m_visibleRows);
            break;
        case Qt::Key_Home:
            m_activeIndex = 0;
            break;
        case Qt::Key_End:
            m_activeIndex = count - 1;
            break;
        case Qt::Key_Return:
        case Qt::Key_Enter:
        case Qt::Key_Space:
            if (m_activeIndex >= 0 && m_activeIndex < count) {
                choose(m_activeIndex);
            }
            event->accept();
            return;
        case Qt::Key_Escape:
        case Qt::Key_Tab:
        case Qt::Key_Backtab:
            m_combo->hidePopup();
            event->accept();
            return;
        default:
            QWidget::keyPressEvent(event);
            return;
        }
        m_hoverIndex = m_activeIndex;
        ensureActiveVisible();
        update();
        event->accept();
    }

    void hideEvent(QHideEvent *event) override
    {
        m_revealAnimation->stop();
        if (m_combo) {
            m_combo->handlePopupHidden();
        }
        QWidget::hideEvent(event);
    }

private:
    QRectF cardRect() const
    {
        return QRectF(rect()).adjusted(kPopupShadow, kPopupShadow,
                                       -kPopupShadow, -kPopupShadow);
    }

    QRectF listRect() const
    {
        return cardRect().adjusted(kPopupPadding, kPopupPadding,
                                   -kPopupPadding, -kPopupPadding);
    }

    void ensureActiveVisible()
    {
        if (m_activeIndex < 0) {
            return;
        }
        const int top = m_activeIndex * kItemHeight;
        const int bottom = top + kItemHeight;
        if (top < m_scroll) {
            m_scroll = top;
        } else if (bottom > m_scroll + m_viewportHeight) {
            m_scroll = bottom - m_viewportHeight;
        }
        m_scroll = qBound(0, m_scroll, m_maxScroll);
    }

    int rowAt(const QPointF &pos) const
    {
        if (!m_combo) {
            return -1;
        }
        const QRectF list = listRect();
        if (!list.contains(pos)) {
            return -1;
        }
        if (m_maxScroll > 0 && pos.x() > list.right() - 6.0) {
            return -1;
        }
        const qreal offset = pos.y() - list.top() + m_scroll;
        const int row = int(offset / kItemHeight);
        if (row < 0 || row >= m_combo->m_items.size()) {
            return -1;
        }
        return row;
    }

    void choose(int row)
    {
        if (!m_combo) {
            return;
        }
        m_combo->setCurrentIndex(row);
        m_combo->hidePopup();
    }

    ModernComboBox *m_combo = nullptr;
    QVariantAnimation *m_revealAnimation = nullptr;
    int m_contentWidth = 0;
    int m_viewportHeight = 0;
    int m_visibleRows = 0;
    int m_scroll = 0;
    int m_maxScroll = 0;
    int m_hoverIndex = -1;
    int m_activeIndex = -1;
    qreal m_reveal = 1.0;
};

// ---------------------------------------------------------------------------
// ModernComboBox
// ---------------------------------------------------------------------------

ModernComboBox::ModernComboBox(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_Hover, true);
    setMinimumHeight(34);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);

    QPalette palette = this->palette();
    palette.setColor(QPalette::PlaceholderText, Theme::TextMuted);
    setPalette(palette);

    m_animation = new QVariantAnimation(this);
    m_animation->setDuration(Theme::MotionFast);
    m_animation->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_animation, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &value) {
        m_progress = qBound(0.0, value.toReal(), 1.0);
        update();
    });

    m_chevronAnimation = new QVariantAnimation(this);
    m_chevronAnimation->setDuration(160);
    m_chevronAnimation->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_chevronAnimation, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &value) {
        m_chevronProgress = qBound(0.0, value.toReal(), 1.0);
        update();
    });
}

ModernComboBox::~ModernComboBox()
{
    if (m_popup) {
        m_popup->detach();
        m_popup = nullptr;
    }
}

void ModernComboBox::addItem(const QString &text, const QVariant &userData)
{
    m_items.append(Item{text, userData});
    if (m_currentIndex < 0) {
        m_currentIndex = 0;
        syncEditableText();
        emit currentIndexChanged(0);
        emit currentTextChanged(text);
    }
    update();
}

void ModernComboBox::addItems(const QStringList &texts)
{
    for (const QString &text : texts) {
        addItem(text);
    }
}

void ModernComboBox::clear()
{
    if (m_items.isEmpty() && m_currentIndex < 0) {
        return;
    }
    if (m_popupOpen) {
        hidePopup();
    }
    const int previousIndex = m_currentIndex;
    const QString previousText = currentText();
    m_items.clear();
    m_currentIndex = -1;
    if (m_lineEdit) {
        const QSignalBlocker blocker(m_lineEdit);
        m_lineEdit->clear();
    }
    if (previousIndex != -1) {
        emit currentIndexChanged(-1);
    }
    if (!previousText.isEmpty()) {
        emit currentTextChanged(QString());
    }
    update();
}

int ModernComboBox::count() const
{
    return m_items.size();
}

int ModernComboBox::currentIndex() const
{
    return m_currentIndex;
}

void ModernComboBox::setCurrentIndex(int index)
{
    if (index < -1 || index >= m_items.size()) {
        return;
    }
    if (index == m_currentIndex) {
        syncEditableText();
        return;
    }
    const int previousIndex = m_currentIndex;
    const QString previousText = currentText();
    m_currentIndex = index;
    syncEditableText();
    if (m_currentIndex != previousIndex) {
        emit currentIndexChanged(m_currentIndex);
    }
    const QString newText = currentText();
    if (newText != previousText) {
        emit currentTextChanged(newText);
    }
    update();
}

QString ModernComboBox::currentText() const
{
    if (m_lineEdit) {
        return m_lineEdit->text();
    }
    if (m_currentIndex >= 0 && m_currentIndex < m_items.size()) {
        return m_items.at(m_currentIndex).text;
    }
    return QString();
}

void ModernComboBox::setCurrentText(const QString &text)
{
    const int match = findText(text);
    if (match >= 0) {
        setCurrentIndex(match);
        return;
    }
    if (!m_editable || !m_lineEdit) {
        return;
    }
    const int previousIndex = m_currentIndex;
    const QString previousText = currentText();
    m_currentIndex = -1;
    {
        const QSignalBlocker blocker(m_lineEdit);
        m_lineEdit->setText(text);
    }
    if (previousIndex != -1) {
        emit currentIndexChanged(-1);
    }
    if (previousText != text) {
        emit currentTextChanged(text);
    }
    update();
}

QVariant ModernComboBox::currentData(int role) const
{
    if (m_currentIndex < 0 || m_currentIndex >= m_items.size()) {
        return QVariant();
    }
    return itemData(m_currentIndex, role);
}

QString ModernComboBox::itemText(int index) const
{
    if (index < 0 || index >= m_items.size()) {
        return QString();
    }
    return m_items.at(index).text;
}

QVariant ModernComboBox::itemData(int index, int role) const
{
    if (index < 0 || index >= m_items.size() || role != Qt::UserRole) {
        return QVariant();
    }
    return m_items.at(index).data;
}

int ModernComboBox::findText(const QString &text, Qt::MatchFlags flags) const
{
    const bool caseSensitive = flags.testFlag(Qt::MatchCaseSensitive);
    const bool contains = flags.testFlag(Qt::MatchContains);
    for (int i = 0; i < m_items.size(); ++i) {
        const QString &candidate = m_items.at(i).text;
        if (contains) {
            if (candidate.contains(text, caseSensitive ? Qt::CaseSensitive
                                                       : Qt::CaseInsensitive)) {
                return i;
            }
        } else if (candidate.compare(text, caseSensitive ? Qt::CaseSensitive
                                                         : Qt::CaseInsensitive) == 0) {
            return i;
        }
    }
    return -1;
}

int ModernComboBox::findData(const QVariant &data, int role, Qt::MatchFlags flags) const
{
    Q_UNUSED(flags)
    if (role != Qt::UserRole) {
        return -1;
    }
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i).data == data) {
            return i;
        }
    }
    return -1;
}

void ModernComboBox::setEditable(bool editable)
{
    if (m_editable == editable) {
        return;
    }
    m_editable = editable;
    if (editable) {
        if (!m_lineEdit) {
            m_lineEdit = new QLineEdit(this);
            m_lineEdit->setFrame(false);
            m_lineEdit->setStyleSheet(QStringLiteral(
                "QLineEdit { background: transparent; border: none; padding: 0px;"
                " margin: 0px; color: %1;"
                " selection-background-color: rgba(110, 231, 183, 90);"
                " selection-color: #FFFFFF; }"
                "QLineEdit:disabled { color: %2; }")
                .arg(Theme::TextPrimary.name(), Theme::TextMuted.name()));
            QPalette palette = m_lineEdit->palette();
            palette.setColor(QPalette::PlaceholderText, Theme::TextMuted);
            m_lineEdit->setPalette(palette);
            m_lineEdit->setPlaceholderText(m_placeholder);
            m_lineEdit->installEventFilter(this);
            m_lineEdit->setGeometry(11, 0,
                                    qMax(0, width() - 11 - kArrowZone), height());
            connect(m_lineEdit, &QLineEdit::textChanged, this,
                    [this](const QString &text) {
                const int previousIndex = m_currentIndex;
                const int match = findText(text);
                m_currentIndex = match;
                if (m_currentIndex != previousIndex) {
                    emit currentIndexChanged(m_currentIndex);
                }
                emit currentTextChanged(text);
                update();
            });
        }
        syncEditableText();
        m_lineEdit->show();
        setFocusProxy(m_lineEdit);
        setCursor(Qt::ArrowCursor);
    } else {
        if (m_lineEdit) {
            m_lineEdit->removeEventFilter(this);
            m_lineEdit->deleteLater();
            m_lineEdit = nullptr;
        }
        setFocusProxy(nullptr);
        setCursor(Qt::PointingHandCursor);
    }
    update();
}

bool ModernComboBox::isEditable() const
{
    return m_editable;
}

QLineEdit *ModernComboBox::lineEdit() const
{
    return m_lineEdit;
}

void ModernComboBox::setPlaceholderText(const QString &text)
{
    m_placeholder = text;
    if (m_lineEdit) {
        m_lineEdit->setPlaceholderText(text);
    }
    update();
}

QString ModernComboBox::placeholderText() const
{
    return m_placeholder;
}

QSize ModernComboBox::sizeHint() const
{
    return QSize(200, 38);
}

QSize ModernComboBox::minimumSizeHint() const
{
    return QSize(72, 34);
}

qreal ModernComboBox::targetProgress() const
{
    if (!isEnabled()) {
        return 0.0;
    }
    if (m_popupOpen || hasFocus() || (m_lineEdit && m_lineEdit->hasFocus())) {
        return 1.0;
    }
    return m_hovered ? 0.45 : 0.0;
}

void ModernComboBox::animateProgress(qreal target)
{
    if (!Theme::animationsEnabled()) {
        m_animation->stop();
        m_progress = target;
        update();
        return;
    }
    m_animation->stop();
    m_animation->setStartValue(m_progress);
    m_animation->setEndValue(target);
    m_animation->start();
}

void ModernComboBox::animateChevron(qreal target)
{
    if (!Theme::animationsEnabled()) {
        m_chevronAnimation->stop();
        m_chevronProgress = target;
        update();
        return;
    }
    m_chevronAnimation->stop();
    m_chevronAnimation->setStartValue(m_chevronProgress);
    m_chevronAnimation->setEndValue(target);
    m_chevronAnimation->start();
}

void ModernComboBox::syncEditableText()
{
    if (!m_lineEdit) {
        return;
    }
    const QSignalBlocker blocker(m_lineEdit);
    m_lineEdit->setText(m_currentIndex >= 0 && m_currentIndex < m_items.size()
                            ? m_items.at(m_currentIndex).text
                            : QString());
}

void ModernComboBox::showPopup()
{
    if (!isEnabled() || m_items.isEmpty()) {
        return;
    }
    if (m_popupOpen && m_popup && m_popup->isVisible()) {
        return;
    }
    if (!m_popup) {
        m_popup = new ModernComboPopup(this);
    }
    QScreen *scr = screen();
    const QRect avail = scr ? scr->availableGeometry()
                            : QRect(mapToGlobal(QPoint(0, 0)), QSize(1280, 720));
    const int availableHeight =
        qMax(int(kItemHeight + 2 * kPopupPadding + 2 * kPopupShadow),
             int(avail.height() * 0.6));
    const int maxRows = qBound(
        1,
        (availableHeight - 2 * kPopupPadding - 2 * kPopupShadow) / kItemHeight,
        kMaxVisibleRows);

    m_popupOpen = true;
    m_popup->prepareForShow(maxRows);
    updatePopupPosition();
    m_popup->startReveal();
    m_popup->show();
    m_popup->raise();
    m_popup->setFocus(Qt::PopupFocusReason);
    animateChevron(1.0);
    animateProgress(targetProgress());
    update();
}

void ModernComboBox::hidePopup()
{
    if (m_popup && m_popup->isVisible()) {
        m_popup->hide();
    }
    if (m_popupOpen) {
        handlePopupHidden();
    }
}

void ModernComboBox::togglePopup()
{
    if (popupVisible()) {
        hidePopup();
    } else {
        showPopup();
    }
}

bool ModernComboBox::popupVisible() const
{
    return m_popupOpen && m_popup && m_popup->isVisible();
}

void ModernComboBox::handlePopupHidden()
{
    if (!m_popupOpen) {
        return;
    }
    m_popupOpen = false;
    m_popupGuard.start();
    animateChevron(0.0);
    animateProgress(targetProgress());
    update();
}

void ModernComboBox::updatePopupPosition()
{
    if (!m_popup) {
        return;
    }
    const QSize total = m_popup->totalSize();
    QScreen *scr = screen();
    const QRect avail = scr ? scr->availableGeometry()
                            : QRect(mapToGlobal(QPoint(0, 0)), QSize(1280, 720));

    const QPoint origin = mapToGlobal(QPoint(0, 0));
    int x = origin.x() - kPopupShadow;
    int y = mapToGlobal(QPoint(0, height() + kPopupGap)).y() - kPopupShadow;
    if (y + total.height() > avail.bottom() - 4) {
        const int aboveBottom = mapToGlobal(QPoint(0, -kPopupGap)).y();
        y = aboveBottom - total.height() + kPopupShadow;
        if (y < avail.top() + 4) {
            y = qMax(avail.top() + 4, avail.bottom() - 4 - total.height());
        }
    }
    x = qBound(avail.left() + 4, x,
               qMax(avail.left() + 4, avail.right() - total.width() - 4));
    m_popup->setGeometry(x, y, total.width(), total.height());
}

void ModernComboBox::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const bool enabled = isEnabled();
    const QColor fill = enabled ? surfaceFill(m_progress)
                                : (Theme::isDarkMode()
                                       ? QColor(255, 255, 255, 3)
                                       : QColor(255, 255, 255, 160));
    QColor border = enabled ? surfaceBorder(m_progress)
                            : (Theme::isDarkMode()
                                   ? QColor(255, 255, 255, 14)
                                   : QColor(23, 36, 58, 24));
    const bool emphasised =
        hasFocus() || m_popupOpen || (m_lineEdit && m_lineEdit->hasFocus());
    if (emphasised && enabled) {
        border = mix(border, Theme::Accent, 0.62 * m_progress);
        border.setAlpha(Theme::isDarkMode()
                            ? int(65 + 70 * m_progress)
                            : int(70 + 65 * m_progress));
    }
    painter.setBrush(fill);
    painter.setPen(QPen(border, 1.0));
    painter.drawRoundedRect(bounds, 10.0, 10.0);

    if (!m_editable) {
        const QRect textRect(11, 0, qMax(0, width() - 11 - kArrowZone), height());
        const bool hasSelection =
            m_currentIndex >= 0 && m_currentIndex < m_items.size();
        const QString label = hasSelection ? m_items.at(m_currentIndex).text
                                           : m_placeholder;
        const QColor textColor =
            !enabled ? Theme::TextMuted
                     : (hasSelection ? Theme::TextPrimary : Theme::TextMuted);
        painter.setPen(textColor);
        painter.setFont(font());
        painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
                         fontMetrics().elidedText(label, Qt::ElideRight,
                                                  textRect.width()));
    }

    const QRectF chevronRect(width() - 25, (height() - 16) / 2.0, 16, 16);
    painter.save();
    painter.translate(chevronRect.center());
    painter.rotate(180.0 * m_chevronProgress);
    painter.translate(-chevronRect.center());
    Icons::paint(painter, Icons::Type::ChevronDown, chevronRect,
                 enabled ? mix(Theme::TextMuted, Theme::TextPrimary, 0.55)
                         : Theme::TextMuted,
                 1.6);
    painter.restore();
}

void ModernComboBox::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !isEnabled()) {
        QWidget::mousePressEvent(event);
        return;
    }
    event->accept();
    if (m_popupGuard.isValid() && m_popupGuard.elapsed() < 180) {
        return;
    }
    if (m_editable) {
        const bool onArrow = event->position().x() >= width() - kArrowZone;
        if (onArrow) {
            togglePopup();
        } else {
            setFocus(Qt::MouseFocusReason);
            if (m_lineEdit) {
                m_lineEdit->setFocus(Qt::MouseFocusReason);
            }
        }
    } else {
        setFocus(Qt::MouseFocusReason);
        togglePopup();
    }
}

void ModernComboBox::mouseMoveEvent(QMouseEvent *event)
{
    if (m_editable) {
        setCursor(event->position().x() >= width() - kArrowZone
                      ? Qt::PointingHandCursor
                      : Qt::ArrowCursor);
    }
    QWidget::mouseMoveEvent(event);
}

void ModernComboBox::keyPressEvent(QKeyEvent *event)
{
    if (m_editable && m_lineEdit) {
        QWidget::keyPressEvent(event);
        return;
    }
    const bool altDown = event->modifiers().testFlag(Qt::AltModifier);
    switch (event->key()) {
    case Qt::Key_Up:
        if (!altDown && m_currentIndex > 0) {
            setCurrentIndex(m_currentIndex - 1);
        }
        event->accept();
        return;
    case Qt::Key_Down:
        if (altDown) {
            showPopup();
        } else if (m_currentIndex + 1 < m_items.size()) {
            setCurrentIndex(m_currentIndex + 1);
        }
        event->accept();
        return;
    case Qt::Key_F4:
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        togglePopup();
        event->accept();
        return;
    case Qt::Key_Escape:
        if (popupVisible()) {
            hidePopup();
        }
        event->accept();
        return;
    default:
        break;
    }
    QWidget::keyPressEvent(event);
}

void ModernComboBox::wheelEvent(QWheelEvent *event)
{
    if (!isEnabled() || m_popupOpen || !hasFocus()) {
        event->ignore();
        return;
    }
    const int delta = event->angleDelta().y();
    if (delta != 0 && !m_items.isEmpty()) {
        const int step = delta > 0 ? -1 : 1;
        setCurrentIndex(qBound(0, m_currentIndex + step, m_items.size() - 1));
    }
    event->accept();
}

void ModernComboBox::focusInEvent(QFocusEvent *event)
{
    QWidget::focusInEvent(event);
    animateProgress(targetProgress());
}

void ModernComboBox::focusOutEvent(QFocusEvent *event)
{
    QWidget::focusOutEvent(event);
    animateProgress(targetProgress());
}

void ModernComboBox::enterEvent(QEnterEvent *event)
{
    m_hovered = true;
    animateProgress(targetProgress());
    QWidget::enterEvent(event);
}

void ModernComboBox::leaveEvent(QEvent *event)
{
    m_hovered = false;
    animateProgress(targetProgress());
    QWidget::leaveEvent(event);
}

void ModernComboBox::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_lineEdit) {
        m_lineEdit->setGeometry(11, 0, qMax(0, width() - 11 - kArrowZone), height());
    }
}

void ModernComboBox::hideEvent(QHideEvent *event)
{
    hidePopup();
    QWidget::hideEvent(event);
}

void ModernComboBox::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::EnabledChange && !isEnabled()) {
        hidePopup();
    }
    QWidget::changeEvent(event);
}

bool ModernComboBox::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_lineEdit) {
        switch (event->type()) {
        case QEvent::FocusIn:
        case QEvent::FocusOut:
            animateProgress(targetProgress());
            break;
        case QEvent::Enter:
            m_hovered = true;
            animateProgress(targetProgress());
            break;
        case QEvent::Leave:
            m_hovered = false;
            animateProgress(targetProgress());
            break;
        case QEvent::KeyPress: {
            const auto *keyEvent = static_cast<QKeyEvent *>(event);
            if (keyEvent->key() == Qt::Key_Down
                || keyEvent->key() == Qt::Key_Up
                || keyEvent->key() == Qt::Key_F4) {
                showPopup();
                return true;
            }
            break;
        }
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}
