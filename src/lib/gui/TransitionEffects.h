/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Devs
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <QFont>
#include <QPointF>
#include <QSize>
#include <QString>

class QPainter;

/**
 * Drawing for the transition effects, one frame at a time, without any windows: the overlay
 * paints these into its see-through windows, and they can be rendered to images too.
 * Every painter takes \p t, the seconds since the effect began.
 */
namespace deskflow::gui::effects {

enum Edge
{
  NoEdge = -1,
  Left = 0,
  Right = 1,
  Top = 2,
  Bottom = 3
};

//! How strong the effects are, as in the settings.
enum class Intensity
{
  Subtle = 0,
  Normal = 1,
  Vivid = 2
};

//! Applies to every effect painted from now on.
void setIntensity(Intensity intensity);
Intensity intensity();

// the largest glow (vivid), which sets the size of the window it's drawn in
inline constexpr int kGlowLength = 920;
inline constexpr int kGlowDepth = 230;
// the box a ring is drawn in, centred on the cursor
inline constexpr int kRingBox = 320;

double edgeFlashDuration(bool reduced);
double arrivalDuration(bool reduced);
double departureDuration();

/**
 * The glow of a push toward the computer in control: \p anchor is the point on the edge, and
 * \p progress (0 to 1) how far the push has got.
 */
void paintPressure(QPainter &painter, const QPointF &anchor, int edge, double progress, double t, bool reduced);

//! The flash on the edge where the cursor leaves.
void paintEdgeFlash(QPainter &painter, const QPointF &anchor, int edge, double t, bool reduced);

//! Rings closing in on where the cursor arrives.
void paintArrival(QPainter &painter, const QPointF &centre, double t, bool reduced);

//! A ring opening out where the cursor vanishes, when it didn't leave over an edge.
void paintDeparture(QPainter &painter, const QPointF &centre, double t, bool reduced);

enum class PillState
{
  Working,
  Done,
  Failed
};

struct Pill
{
  PillState state = PillState::Working;
  QString text;
  //! seconds it stays up, fading out at the end
  double linger = 2;
  bool fadeIn = true;
};

//! Room around the pill for its shadow.
inline constexpr int kPillMargin = 10;

//! The size of the window a pill needs, its shadow included.
QSize pillSize(const QString &text);

//! A small status pill: a spinner, a tick or a warning sign, and a line of text.
void paintPill(QPainter &painter, const Pill &pill, double t);

} // namespace deskflow::gui::effects
