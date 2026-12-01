/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2015 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QString>

#include <functional>

void requestOSXNotificationPermission();
bool isOSXDevelopmentBuild();
bool showOSXNotification(const QString &title, const QString &body);
bool isOSXInterfaceStyleDark();
void forceAppActive();
void macOSNativeHide();
void installQuitHandler(std::function<bool()> shouldQuit);

class QWidget;
//! Puts a see-through effect window above everything (full screen apps too), on every space,
//! never taking clicks or focus and never hiding when the app is in the background.
void configureOSXOverlayWindow(QWidget *widget);
//! Whether "Reduce motion" is on in the accessibility settings.
bool isOSXReduceMotion();
