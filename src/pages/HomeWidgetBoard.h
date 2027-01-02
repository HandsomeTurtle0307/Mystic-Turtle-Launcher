/*
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (C) 2026 HandsomeTurtle0307
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License.
 */

#pragma once

#include <QString>
#include <QWidget>

#include <memory>

class QHideEvent;
class QShowEvent;

// Draggable widget dashboard shown on the right side of the home page.
// Widgets are arranged on a 12x6 grid; the layout is persisted locally in
// home-widgets.json next to global-settings.json.
class HomeWidgetBoard : public QWidget
{
    Q_OBJECT

public:
    explicit HomeWidgetBoard(QWidget *parent = nullptr);
    ~HomeWidgetBoard() override;

    void setGameContext(const QString &gameDirectory, const QString &versionName);
    void refreshNow();

signals:
    void notifyRequested(const QString &message);

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    struct Private;
    std::unique_ptr<Private> d;
};
