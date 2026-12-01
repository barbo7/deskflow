/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Devs
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "TransitionEffects.h"

#include <QColor>
#include <QConicalGradient>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace deskflow::gui::effects {

namespace {

const QColor kCyan(34, 211, 238);
const QColor kBlue(79, 140, 255);
const QColor kViolet(155, 92, 255);
const QColor kWhite(235, 245, 255);
const QColor kGreen(34, 197, 94);
const QColor kAmber(245, 158, 11);

Intensity s_intensity = Intensity::Normal;

/**
 * What each intensity looks like. They differ in kind, not just a little in size, since the
 * effects last under a second and a small change can't be told apart.
 */
struct Style
{
  double strength; //!< how bright the light is
  double scale;    //!< how big
  double pace;     //!< how long it lasts
  bool bloom;      //!< the wide light coming into the screen, not only the line on the edge
  bool rings;      //!< two rings closing in on an arrival, not one
  bool ripple;     //!< a wave spreading out from where the cursor lands, and a second light
};

const Style &style()
{
  static const Style kSubtle{0.6, 0.6, 0.7, false, false, false};
  static const Style kNormal{1.0, 1.0, 1.0, true, true, false};
  static const Style kVivid{1.0, 1.5, 1.35, true, true, true};
  switch (s_intensity) {
  case Intensity::Subtle:
    return kSubtle;
  case Intensity::Vivid:
    return kVivid;
  default:
    return kNormal;
  }
}

double scale()
{
  return style().scale;
}

double pace()
{
  return style().pace;
}

const int kPillHeight = 42;
const int kPillIcon = 20;
const int kPillPadding = 16;
const int kPillGap = 10;

QColor withAlpha(QColor color, double alpha)
{
  color.setAlphaF(static_cast<float>(std::clamp(alpha, 0.0, 1.0)));
  return color;
}

double clamp01(double value)
{
  return std::clamp(value, 0.0, 1.0);
}

double easeOutCubic(double u)
{
  const double v = 1.0 - clamp01(u);
  return 1.0 - v * v * v;
}

double smoothstep(double from, double to, double value)
{
  const double u = clamp01((value - from) / (to - from));
  return u * u * (3.0 - 2.0 * u);
}

QFont pillFont()
{
  QFont font = QGuiApplication::font();
  font.setPixelSize(14);
  font.setWeight(QFont::DemiBold);
  return font;
}

/**
 * A soft light coming in from the edge: a wide bloom that fades into the screen, and a bright
 * thin line on the edge itself. \p depth is how far into the screen it reaches.
 */
void drawGlow(QPainter &painter, const QPointF &anchor, int edge, double length, double depth, double alpha)
{
  alpha = std::min(1.0, alpha * style().strength);
  length *= scale();
  depth *= scale();
  if (alpha <= 0.003)
    return;

  // turn so the edge runs along x and the screen lies toward +y
  static const double kAngles[] = {-90, 90, 0, 180};
  painter.save();
  painter.translate(anchor);
  painter.rotate(kAngles[std::clamp(edge, 0, 3)]);

  // a vivid light is painted twice over, brighter than one layer can be
  const int layers = !style().bloom ? 0 : style().ripple ? 2 : 1;
  for (int layer = 0; layer < layers; ++layer) {
    painter.save();
    painter.scale(length / 2.0, depth * (layer == 0 ? 1.0 : 0.55));
    QRadialGradient bloom(QPointF(0, 0), 1.0);
    bloom.setColorAt(0.0, withAlpha(layer == 0 ? kBlue : kCyan, 0.95 * alpha));
    bloom.setColorAt(0.3, withAlpha(kViolet, 0.62 * alpha));
    bloom.setColorAt(0.65, withAlpha(kViolet, 0.2 * alpha));
    bloom.setColorAt(1.0, withAlpha(kViolet, 0));
    painter.fillRect(QRectF(-1, 0, 2, 1), bloom);
    painter.restore();
  }

  const double half = length * 0.42;
  QLinearGradient line(-half, 0, half, 0);
  line.setColorAt(0.0, withAlpha(kCyan, 0));
  line.setColorAt(0.25, withAlpha(kCyan, 0.85 * alpha));
  line.setColorAt(0.5, withAlpha(kWhite, alpha));
  line.setColorAt(0.75, withAlpha(kViolet, 0.85 * alpha));
  line.setColorAt(1.0, withAlpha(kViolet, 0));
  painter.fillRect(QRectF(-half, 0, 2 * half, 4.0), line);

  // a white-hot middle where the cursor is
  const double core = length * 0.16;
  QLinearGradient hot(-core, 0, core, 0);
  hot.setColorAt(0.0, withAlpha(Qt::white, 0));
  hot.setColorAt(0.5, withAlpha(Qt::white, 0.95 * alpha));
  hot.setColorAt(1.0, withAlpha(Qt::white, 0));
  painter.fillRect(QRectF(-core, 0, 2 * core, 2.0), hot);

  QLinearGradient haze(-half, 0, half, 0);
  haze.setColorAt(0.0, withAlpha(kCyan, 0));
  haze.setColorAt(0.5, withAlpha(kBlue, 0.5 * alpha));
  haze.setColorAt(1.0, withAlpha(kViolet, 0));
  painter.fillRect(QRectF(-half, 4.0, 2 * half, 8.0), haze);

  painter.restore();
}

//! A ring in the brand colours, with a faint dark halo so it shows on light backgrounds too.
void drawRing(QPainter &painter, const QPointF &centre, double radius, double width, double alpha, double turn)
{
  alpha = std::min(1.0, alpha * style().strength);
  radius *= scale();
  width *= std::sqrt(scale());
  if (alpha <= 0.003 || radius <= 0)
    return;
  painter.save();
  painter.setBrush(Qt::NoBrush);
  painter.setPen(QPen(QColor(0, 0, 0, int(70 * clamp01(alpha))), width + 3));
  painter.drawEllipse(centre, radius, radius);

  QConicalGradient colours(centre, turn);
  colours.setColorAt(0.0, withAlpha(kCyan, alpha));
  colours.setColorAt(0.33, withAlpha(kBlue, alpha));
  colours.setColorAt(0.66, withAlpha(kViolet, alpha));
  colours.setColorAt(1.0, withAlpha(kCyan, alpha));
  painter.setPen(QPen(QBrush(colours), width));
  painter.drawEllipse(centre, radius, radius);
  painter.restore();
}

void drawBloom(QPainter &painter, const QPointF &centre, double radius, double alpha)
{
  alpha = std::min(1.0, alpha * style().strength);
  radius *= scale();
  if (alpha <= 0.003)
    return;
  painter.save();
  QRadialGradient light(centre, radius);
  light.setColorAt(0.0, withAlpha(kWhite, 0.9 * alpha));
  light.setColorAt(0.3, withAlpha(kBlue, 0.55 * alpha));
  light.setColorAt(1.0, withAlpha(kViolet, 0));
  painter.setPen(Qt::NoPen);
  painter.setBrush(light);
  painter.drawEllipse(centre, radius, radius);
  painter.restore();
}

} // namespace

void setIntensity(Intensity intensity)
{
  s_intensity = intensity;
}

Intensity intensity()
{
  return s_intensity;
}

double edgeFlashDuration(bool reduced)
{
  return (reduced ? 0.45 : 0.8) * pace();
}

double arrivalDuration(bool reduced)
{
  return (reduced ? 0.6 : 0.9) * pace();
}

double departureDuration()
{
  return 0.5 * pace();
}

void paintPressure(QPainter &painter, const QPointF &anchor, int edge, double progress, double t, bool reduced)
{
  const double p = clamp01(progress);
  const double breathe = reduced ? 1.0 : 0.9 + 0.1 * std::sin(t * 9.0);
  const double depth = reduced ? 70 : 24 + 96 * p;
  const double length = reduced ? 420 : 300 + 280 * p;
  drawGlow(painter, anchor, edge, length, depth, (0.45 + 0.55 * p) * breathe);
}

void paintEdgeFlash(QPainter &painter, const QPointF &anchor, int edge, double t, bool reduced)
{
  const double u = clamp01(t / edgeFlashDuration(reduced));
  t /= pace();
  const double grow = reduced ? 1.0 : easeOutCubic(u);
  const double fade = std::pow(1.0 - u, 1.6);
  // a bright hit, then the light runs into the screen as it fades
  drawGlow(painter, anchor, edge, 440 + 150 * grow, 95 + 50 * grow, fade);
  if (!reduced) {
    const double hit = std::max(0.0, 1.0 - t / 0.14);
    drawGlow(painter, anchor, edge, 300, 40, hit);
  }
  if (!reduced && style().ripple) {
    // a second, wider wave of light runs along the edge after the first
    const double late = clamp01((t - 0.12) / 0.6);
    if (late > 0)
      drawGlow(painter, anchor, edge, 400 + 220 * easeOutCubic(late), 70, 0.7 * std::pow(1.0 - late, 1.4));
  }
}

void paintArrival(QPainter &painter, const QPointF &centre, double t, bool reduced)
{
  t /= pace();
  if (reduced) {
    const double alpha = smoothstep(0, 0.08, t) * (1.0 - smoothstep(0.3, 0.6, t));
    drawRing(painter, centre, 22, 3, alpha, 0);
    drawBloom(painter, centre, 16, 0.6 * alpha);
    return;
  }

  // two rings closing in on the cursor, then a soft flash where it is
  const auto ring = [&painter, &centre, t](double delay, double from, double to, double width) {
    const double local = t - delay;
    if (local < 0)
      return;
    const double u = clamp01(local / 0.55);
    const double alpha = smoothstep(0, 0.06, local) * (1.0 - smoothstep(0.55, 1.0, u));
    drawRing(painter, centre, from + (to - from) * easeOutCubic(u), width, alpha, -220 * u);
  };
  if (!style().rings) {
    // a quiet arrival: one small ring, no flash
    ring(0.0, 75, 14, 2.5);
    return;
  }
  ring(0.0, 100, 16, 3.0);
  ring(0.12, 66, 12, 2.0);
  const double flash = std::sin(std::numbers::pi * clamp01((t - 0.3) / 0.6));
  drawBloom(painter, centre, 30, 0.75 * flash);

  if (style().ripple) {
    // once it has landed, a wave spreads out from the cursor
    const double u = clamp01((t - 0.45) / 0.5);
    if (u > 0)
      drawRing(painter, centre, 16 + 70 * easeOutCubic(u), 2.5, std::pow(1.0 - u, 1.5), 140 * u);
  }
}

void paintDeparture(QPainter &painter, const QPointF &centre, double t, bool reduced)
{
  const double u = clamp01(t / departureDuration());
  const double radius = reduced ? 24 : 14 + 70 * easeOutCubic(u);
  drawRing(painter, centre, radius, 2.5, std::pow(1.0 - u, 1.6), 360 * u);
}

QSize pillSize(const QString &text)
{
  const QFontMetrics metrics(pillFont());
  const int width = kPillPadding + kPillIcon + kPillGap + metrics.horizontalAdvance(text) + kPillPadding + 2;
  return {width + 2 * kPillMargin, kPillHeight + 2 * kPillMargin};
}

void paintPill(QPainter &painter, const Pill &pill, double t)
{
  const auto size = pillSize(pill.text);
  const double width = size.width() - 2 * kPillMargin;
  const double height = kPillHeight;

  const double appear = pill.fadeIn ? smoothstep(0, 0.18, t) : 1.0;
  const double vanish = 1.0 - smoothstep(pill.linger - 0.3, pill.linger, t);
  painter.save();
  painter.setOpacity(appear * vanish);
  // a slight rise as it appears
  painter.translate(0, (1.0 - appear) * 6);

  const QRectF body(kPillMargin, kPillMargin, width, height);
  const double round = height / 2.0;
  for (int i = 3; i >= 1; --i) {
    QPainterPath shadow;
    shadow.addRoundedRect(body.adjusted(-i * 2, -i * 2 + 2, i * 2, i * 2 + 2), round + i * 2, round + i * 2);
    painter.fillPath(shadow, QColor(0, 0, 0, 14));
  }
  QPainterPath shape;
  shape.addRoundedRect(body, round, round);
  painter.fillPath(shape, QColor(16, 18, 28, 235));

  QLinearGradient rim(body.topLeft(), body.topRight());
  rim.setColorAt(0, withAlpha(kCyan, 0.9));
  rim.setColorAt(0.5, withAlpha(kBlue, 0.9));
  rim.setColorAt(1, withAlpha(kViolet, 0.9));
  painter.setPen(QPen(QBrush(rim), 1.3));
  painter.setBrush(Qt::NoBrush);
  painter.drawPath(shape);

  const QPointF icon(kPillMargin + kPillPadding + kPillIcon / 2.0, kPillMargin + height / 2.0);
  if (pill.state == PillState::Working) {
    QConicalGradient sweep(icon, -360.0 * std::fmod(t / 0.9, 1.0));
    sweep.setColorAt(0.0, kCyan);
    sweep.setColorAt(0.5, kViolet);
    sweep.setColorAt(0.75, withAlpha(kViolet, 0));
    sweep.setColorAt(1.0, withAlpha(kCyan, 0));
    painter.setPen(QPen(QBrush(sweep), 2.6, Qt::SolidLine, Qt::RoundCap));
    const double r = kPillIcon / 2.0 - 2;
    painter.drawEllipse(icon, r, r);
  } else {
    painter.setPen(Qt::NoPen);
    painter.setBrush(pill.state == PillState::Done ? kGreen : kAmber);
    const double pop = 1.0 + 0.18 * std::sin(std::numbers::pi * clamp01(t / 0.3));
    const double r = kPillIcon / 2.0 * pop;
    painter.drawEllipse(icon, r, r);
    painter.setPen(QPen(Qt::white, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    if (pill.state == PillState::Done) {
      // the tick draws itself
      const double draw = clamp01((t - 0.08) / 0.25);
      const QPointF a = icon + QPointF(-4.5, 0.5);
      const QPointF b = icon + QPointF(-1.2, 3.8);
      const QPointF c = icon + QPointF(5.0, -3.6);
      QPainterPath tick;
      tick.moveTo(a);
      if (draw < 0.4) {
        tick.lineTo(a + (b - a) * (draw / 0.4));
      } else {
        tick.lineTo(b);
        tick.lineTo(b + (c - b) * ((draw - 0.4) / 0.6));
      }
      painter.drawPath(tick);
    } else {
      painter.drawLine(icon + QPointF(0, -5), icon + QPointF(0, 1.5));
      painter.drawPoint(icon + QPointF(0, 5));
    }
  }

  painter.setFont(pillFont());
  painter.setPen(QColor(240, 244, 255));
  const QRectF textArea(
      kPillMargin + kPillPadding + kPillIcon + kPillGap, kPillMargin, width - kPillPadding - kPillIcon - kPillGap,
      height
  );
  painter.drawText(textArea, Qt::AlignVCenter | Qt::AlignLeft, pill.text);
  painter.restore();
}

} // namespace deskflow::gui::effects
