/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 HandsomeTurtle0307
 */

#pragma once

#include <QElapsedTimer>
#include <QLineEdit>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>
#include <QWidget>

class QVariantAnimation;
class ModernComboPopup;

class ModernLineEdit : public QLineEdit
{
public:
    explicit ModernLineEdit(QWidget *parent = nullptr);
    ModernLineEdit(const QString &text, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void animateProgress(qreal target);
    qreal targetProgress() const;

    QVariantAnimation *m_animation = nullptr;
    qreal m_progress = 0.0;
};

class ModernComboBox : public QWidget
{
    Q_OBJECT

public:
    explicit ModernComboBox(QWidget *parent = nullptr);
    ~ModernComboBox() override;

    void addItem(const QString &text, const QVariant &userData = QVariant());
    void addItems(const QStringList &texts);
    void clear();

    int count() const;
    int currentIndex() const;
    void setCurrentIndex(int index);
    QString currentText() const;
    void setCurrentText(const QString &text);
    QVariant currentData(int role = Qt::UserRole) const;
    QString itemText(int index) const;
    QVariant itemData(int index, int role = Qt::UserRole) const;
    int findText(const QString &text,
                 Qt::MatchFlags flags = Qt::MatchExactly) const;
    int findData(const QVariant &data,
                 int role = Qt::UserRole,
                 Qt::MatchFlags flags = Qt::MatchExactly | Qt::MatchCaseSensitive) const;

    void setEditable(bool editable);
    bool isEditable() const;
    QLineEdit *lineEdit() const;

    void setPlaceholderText(const QString &text);
    QString placeholderText() const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void currentIndexChanged(int index);
    void currentTextChanged(const QString &text);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    friend class ModernComboPopup;

    struct Item {
        QString text;
        QVariant data;
    };

    void showPopup();
    void hidePopup();
    void togglePopup();
    bool popupVisible() const;
    void handlePopupHidden();
    void updatePopupPosition();
    void animateProgress(qreal target);
    qreal targetProgress() const;
    void animateChevron(qreal target);
    void syncEditableText();

    QVector<Item> m_items;
    int m_currentIndex = -1;
    bool m_editable = false;
    bool m_hovered = false;
    QString m_placeholder;
    QLineEdit *m_lineEdit = nullptr;
    ModernComboPopup *m_popup = nullptr;
    QVariantAnimation *m_animation = nullptr;
    QVariantAnimation *m_chevronAnimation = nullptr;
    qreal m_progress = 0.0;
    qreal m_chevronProgress = 0.0;
    bool m_popupOpen = false;
    QElapsedTimer m_popupGuard;
};
