/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Devs
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QScreen>
#include <QString>

namespace deskflow::gui {

class EffectWindow;

/**
 * Light effects for the moments the cursor changes computers, drawn in see-through windows that
 * never take clicks or focus:
 *
 * - a glow that builds up on the edge while this computer's own mouse pushes toward the
 *   computer in control (and flashes once the push is enough to switch the controlling computer)
 * - a flash on the edge where the cursor leaves this computer
 * - a shrinking ring where the cursor lands, so it's easy to find on a big desk
 * - a small status pill while the controlling computer changes, and how that went
 *
 * Nothing runs between transitions. Positions come from the core, in the core's desktop
 * coordinates (physical pixels on Windows), and are mapped to Qt's here.
 */
class TransitionOverlay : public QObject
{
  Q_OBJECT

public:
  explicit TransitionOverlay(QObject *parent = nullptr);
  ~TransitionOverlay() override;

  static TransitionOverlay *instance();

  //! A push toward the computer in control: \p edge is "left", "right", "top" or "bottom".
  void edgePush(const QString &edge, double progress, const QPoint &corePos);

  //! The cursor left this computer (\p entering false) or arrived at it, at \p corePos.
  void crossing(bool entering, const QPoint &corePos);

  //! The controlling computer is changing; shows a status pill until it's done.
  void swapStarted();
  //! \p inControl: whether this computer is now the one in control.
  void swapFinished(bool inControl);
  void swapFailed();

  //! Plays every effect once at the cursor at \p intensity (an effects::Intensity), for the settings dialog.
  void preview(int intensity);

  //! Whether the effects are turned on in the settings.
  static bool enabled();

private:
  void showEdgeFlash(QScreen *screen, int edge, const QPoint &pos);
  void showRing(const QPoint &pos, bool arriving);
  //! \p state is an effects::PillState.
  void showPill(int state, const QString &text, int lingerMs);
  void updatePressure(QScreen *screen, int edge, const QPoint &pos, double progress);

  QPointer<EffectWindow> m_pressure;
  double m_pressureTarget = 0;
  double m_pressureShown = 0;
  double m_pressureLastFrame = 0;
  double m_pressureLastReport = 0;

  QPointer<EffectWindow> m_pill;
  int m_pushEdge = -1;
  QPoint m_pushPos;
  QPointer<QScreen> m_pushScreen;
  QElapsedTimer m_sinceSwapStarted;
};

} // namespace deskflow::gui
