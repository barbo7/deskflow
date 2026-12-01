/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Devs
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "TransitionOverlay.h"

#include "TransitionEffects.h"
#include "common/Settings.h"

#include <QCursor>
#include <QGuiApplication>
#include <QPainter>
#include <QScreen>
#include <QTimer>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <functional>

#if defined(Q_OS_MACOS)
#include "OSXHelpers.h"
#elif defined(Q_OS_WIN)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#endif

namespace deskflow::gui {

using namespace effects;

namespace {

TransitionOverlay *s_instance = nullptr;

bool reducedMotion()
{
#if defined(Q_OS_MACOS)
  return isOSXReduceMotion();
#elif defined(Q_OS_WIN)
  BOOL animations = TRUE;
  return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0) && !animations;
#else
  return false;
#endif
}

int edgeFromName(const QString &name)
{
  if (name == QLatin1String("left"))
    return Left;
  if (name == QLatin1String("right"))
    return Right;
  if (name == QLatin1String("top"))
    return Top;
  if (name == QLatin1String("bottom"))
    return Bottom;
  return NoEdge;
}

/**
 * The core works in its platform's desktop coordinates: points on macOS, like Qt, but physical
 * pixels on Windows and X11, where Qt scales each screen from its own top-left corner.
 */
QPoint fromCore(const QPoint &pos)
{
#if defined(Q_OS_MACOS)
  return pos;
#else
  const auto screens = QGuiApplication::screens();
  for (const auto *screen : screens) {
    const auto geometry = screen->geometry();
    const auto ratio = screen->devicePixelRatio();
    const QRect native(
        geometry.topLeft(), QSize(qRound(geometry.width() * ratio), qRound(geometry.height() * ratio))
    );
    if (native.contains(pos)) {
      return geometry.topLeft() +
             QPoint(qRound((pos.x() - geometry.x()) / ratio), qRound((pos.y() - geometry.y()) / ratio));
    }
  }
  return pos;
#endif
}

QScreen *screenFor(const QPoint &pos)
{
  if (auto *screen = QGuiApplication::screenAt(pos); screen != nullptr)
    return screen;
  return QGuiApplication::primaryScreen();
}

/**
 * The edge of \p screen nearest to \p pos, if it's within \p slack. The cursor leaves a client
 * from the last place the server moved it to, which a quick flick leaves well short of the edge.
 */
int edgeAt(const QScreen *screen, const QPoint &pos, int slack = 3)
{
  if (screen == nullptr)
    return NoEdge;
  const auto g = screen->geometry();
  const int distances[] = {
      pos.x() - g.left(), g.right() - pos.x(), pos.y() - g.top(), g.bottom() - pos.y()
  };
  int nearest = NoEdge;
  for (int edge = Left; edge <= Bottom; ++edge) {
    if (distances[edge] <= slack && (nearest == NoEdge || distances[edge] < distances[nearest]))
      nearest = edge;
  }
  return nearest;
}

//! Where \p pos would meet \p edge of \p screen.
QPoint onEdge(const QScreen *screen, int edge, const QPoint &pos)
{
  const auto g = screen->geometry();
  switch (edge) {
  case Left:
    return {g.left(), pos.y()};
  case Right:
    return {g.right(), pos.y()};
  case Top:
    return {pos.x(), g.top()};
  default:
    return {pos.x(), g.bottom()};
  }
}

//! A window along \p edge of \p screen, centred on \p pos, big enough for the largest glow.
QRect glowRect(const QScreen *screen, int edge, const QPoint &pos)
{
  const auto g = screen->geometry();
  QRect rect;
  switch (edge) {
  case Left:
    rect = QRect(g.left(), pos.y() - kGlowLength / 2, kGlowDepth, kGlowLength);
    break;
  case Right:
    rect = QRect(g.right() - kGlowDepth + 1, pos.y() - kGlowLength / 2, kGlowDepth, kGlowLength);
    break;
  case Top:
    rect = QRect(pos.x() - kGlowLength / 2, g.top(), kGlowLength, kGlowDepth);
    break;
  default:
    rect = QRect(pos.x() - kGlowLength / 2, g.bottom() - kGlowDepth + 1, kGlowLength, kGlowDepth);
    break;
  }
  return rect.intersected(g);
}

//! Where on the edge of \p window (in its own coordinates) the glow is centred.
QPointF glowAnchor(const QRect &window, int edge, const QPoint &pos)
{
  switch (edge) {
  case Left:
    return {0, double(pos.y() - window.top())};
  case Right:
    return {double(window.width()), double(pos.y() - window.top())};
  case Top:
    return {double(pos.x() - window.left()), 0};
  default:
    return {double(pos.x() - window.left()), double(window.height())};
  }
}

QRect ringRect(const QPoint &pos)
{
  return {pos.x() - kRingBox / 2, pos.y() - kRingBox / 2, kRingBox, kRingBox};
}

const QPointF kRingCentre(kRingBox / 2.0, kRingBox / 2.0);

} // namespace

/**
 * A see-through, click-through window that redraws itself every frame until its time is up
 * (or, with a negative duration, until told), then deletes itself.
 */
class EffectWindow : public QWidget
{
public:
  //! Gets the seconds since the window appeared.
  using Painter = std::function<void(QPainter &, double)>;

  EffectWindow(const QRect &rect, double duration, Painter painter)
      : QWidget(
            nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput |
                         Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint
        ),
        m_duration(duration),
        m_painter(std::move(painter))
  {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_MacAlwaysShowToolWindow);
    setFocusPolicy(Qt::NoFocus);
    setGeometry(rect);

    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(16);
    QObject::connect(&m_timer, &QTimer::timeout, this, [this] {
#if defined(Q_OS_MACOS)
      // qt sets its own window level once the window is on screen; put ours back
      if (m_frames++ < 3)
        configureOSXOverlayWindow(this);
#endif
      if (m_duration >= 0 && elapsed() >= m_duration) {
        m_timer.stop();
        close();
        return;
      }
      update();
    });

    m_clock.start();
    m_timer.start();
    show();
#if defined(Q_OS_MACOS)
    // above full screen apps, the menu bar and the dock, on every space
    configureOSXOverlayWindow(this);
#endif
  }

  double elapsed() const
  {
    return double(m_clock.nsecsElapsed()) / 1e9;
  }

  //! Ends the effect \p seconds from now.
  void finishIn(double seconds)
  {
    m_duration = elapsed() + seconds;
  }

  void setPainter(Painter painter)
  {
    m_painter = std::move(painter);
  }

protected:
  void paintEvent(QPaintEvent *) override
  {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(rect(), Qt::transparent);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    if (m_painter)
      m_painter(painter, elapsed());
  }

private:
  double m_duration;
  Painter m_painter;
  QTimer m_timer;
  QElapsedTimer m_clock;
  int m_frames = 0;
};

TransitionOverlay::TransitionOverlay(QObject *parent) : QObject(parent)
{
  s_instance = this;
}

TransitionOverlay::~TransitionOverlay()
{
  if (m_pressure)
    m_pressure->close();
  if (m_pill)
    m_pill->close();
  if (s_instance == this)
    s_instance = nullptr;
}

TransitionOverlay *TransitionOverlay::instance()
{
  return s_instance;
}

bool TransitionOverlay::enabled()
{
  if (!Settings::value(Settings::Gui::TransitionEffects).toBool())
    return false;
  setIntensity(static_cast<Intensity>(std::clamp(Settings::value(Settings::Gui::TransitionIntensity).toInt(), 0, 2)));
  return true;
}

void TransitionOverlay::edgePush(const QString &edgeName, double progress, const QPoint &corePos)
{
  if (!enabled())
    return;
  const auto pos = fromCore(corePos);
  auto *screen = screenFor(pos);
  int edge = edgeFromName(edgeName);
  if (edge == NoEdge)
    edge = edgeAt(screen, pos);
  if (edge == NoEdge)
    return;

  m_pushEdge = edge;
  m_pushPos = pos;
  m_pushScreen = screen;

  if (progress >= 1.0) {
    // enough to switch: the pressure glow goes out in a flash
    if (m_pressure)
      m_pressure->close();
    showEdgeFlash(screen, edge, pos);
    m_sinceSwapStarted.start();
    showPill(int(PillState::Working), tr("Switching the controlling computer…"), 8000);
    return;
  }
  updatePressure(screen, edge, pos, progress);
}

void TransitionOverlay::updatePressure(QScreen *screen, int edge, const QPoint &pos, double progress)
{
  const auto rect = glowRect(screen, edge, pos);
  if (!m_pressure) {
    if (progress <= 0)
      return;
    m_pressureShown = 0;
    m_pressureLastFrame = 0;
    m_pressure = new EffectWindow(rect, -1, {});
  } else if (m_pressure->geometry() != rect) {
    m_pressure->setGeometry(rect);
  }

  m_pressureTarget = progress;
  m_pressureLastReport = m_pressure->elapsed();

  // the glow chases the reported push, and goes out on its own once the reports stop
  const auto anchor = glowAnchor(rect, edge, pos);
  const bool reduced = reducedMotion();
  m_pressure->setPainter([this, edge, anchor, reduced](QPainter &painter, double t) {
    const double dt = std::max(0.0, t - m_pressureLastFrame);
    m_pressureLastFrame = t;
    if (t - m_pressureLastReport > 0.45)
      m_pressureTarget = 0;
    // quicker on the way up than on the way down
    const double rate = m_pressureTarget > m_pressureShown ? 14.0 : 6.0;
    m_pressureShown += (m_pressureTarget - m_pressureShown) * (1.0 - std::exp(-rate * dt));
    if (m_pressureTarget <= 0 && m_pressureShown < 0.02) {
      if (m_pressure)
        m_pressure->finishIn(0);
      return;
    }
    paintPressure(painter, anchor, edge, m_pressureShown, t, reduced);
  });
  m_pressure->update();
}

void TransitionOverlay::crossing(bool entering, const QPoint &corePos)
{
  if (!enabled())
    return;
  const auto pos = fromCore(corePos);

  if (entering) {
    showRing(pos, true);
    return;
  }

  if (m_pressure)
    m_pressure->close();

  auto *screen = screenFor(pos);
  if (const int edge = edgeAt(screen, pos, 64); edge != NoEdge) {
    showEdgeFlash(screen, edge, onEdge(screen, edge, pos));
  } else {
    // switched with a hotkey or a button: the cursor vanishes from where it was
    showRing(pos, false);
  }
}

void TransitionOverlay::showEdgeFlash(QScreen *screen, int edge, const QPoint &pos)
{
  if (screen == nullptr)
    return;
  const auto rect = glowRect(screen, edge, pos);
  const auto anchor = glowAnchor(rect, edge, pos);
  const bool reduced = reducedMotion();
  new EffectWindow(rect, edgeFlashDuration(reduced), [edge, anchor, reduced](QPainter &painter, double t) {
    paintEdgeFlash(painter, anchor, edge, t, reduced);
  });
}

void TransitionOverlay::showRing(const QPoint &pos, bool arriving)
{
  const bool reduced = reducedMotion();
  if (arriving) {
    new EffectWindow(ringRect(pos), arrivalDuration(reduced), [reduced](QPainter &painter, double t) {
      paintArrival(painter, kRingCentre, t, reduced);
    });
  } else {
    new EffectWindow(ringRect(pos), departureDuration(), [reduced](QPainter &painter, double t) {
      paintDeparture(painter, kRingCentre, t, reduced);
    });
  }
}

void TransitionOverlay::showPill(int state, const QString &text, int lingerMs)
{
  // replace the one showing, without fading in again
  const bool replacing = m_pill != nullptr;
  if (m_pill)
    m_pill->close();

  Pill pill;
  pill.state = static_cast<PillState>(state);
  pill.text = text;
  pill.linger = lingerMs / 1000.0;
  pill.fadeIn = !replacing;
  const auto size = pillSize(text);
  const int width = size.width() - 2 * kPillMargin;
  const int height = size.height() - 2 * kPillMargin;

  // next to the edge that was pushed, or at the top of the screen with the cursor
  const bool nearEdge = m_pushScreen != nullptr && m_pushEdge != NoEdge && m_sinceSwapStarted.isValid() &&
                        m_sinceSwapStarted.elapsed() < 15000 && QGuiApplication::screens().contains(m_pushScreen);
  auto *screen = nearEdge ? m_pushScreen.data() : screenFor(QCursor::pos());
  const auto g = screen->geometry();
  QPoint topLeft;
  if (nearEdge) {
    const int inset = 34;
    switch (m_pushEdge) {
    case Left:
      topLeft = QPoint(g.left() + inset, m_pushPos.y() - height / 2);
      break;
    case Right:
      topLeft = QPoint(g.right() - inset - width, m_pushPos.y() - height / 2);
      break;
    case Top:
      topLeft = QPoint(m_pushPos.x() - width / 2, g.top() + inset + 24);
      break;
    default:
      topLeft = QPoint(m_pushPos.x() - width / 2, g.bottom() - inset - height);
      break;
    }
  } else {
    topLeft = QPoint(g.center().x() - width / 2, g.top() + int(g.height() * 0.08));
  }
  topLeft.setX(std::clamp(topLeft.x(), g.left() + 8, std::max(g.left() + 8, g.right() - width - 8)));
  topLeft.setY(std::clamp(topLeft.y(), g.top() + 8, std::max(g.top() + 8, g.bottom() - height - 8)));

  const QRect rect(topLeft - QPoint(kPillMargin, kPillMargin), size);
  m_pill = new EffectWindow(rect, pill.linger, [pill](QPainter &painter, double t) { paintPill(painter, pill, t); });
}

void TransitionOverlay::swapStarted()
{
  if (!enabled())
    return;
  if (!m_sinceSwapStarted.isValid() || m_sinceSwapStarted.elapsed() > 15000)
    m_sinceSwapStarted.start();
  showPill(int(PillState::Working), tr("Switching the controlling computer…"), 50000);
}

void TransitionOverlay::swapFinished(bool inControl)
{
  if (!enabled())
    return;
  showPill(
      int(PillState::Done),
      inControl ? tr("This computer is now in control") : tr("The other computer is now in control"), 2400
  );
  m_sinceSwapStarted.invalidate();
}

void TransitionOverlay::swapFailed()
{
  if (!enabled())
    return;
  showPill(int(PillState::Failed), tr("Couldn't switch, back to how it was"), 3600);
  m_sinceSwapStarted.invalidate();
}

void TransitionOverlay::preview(int intensity)
{
  setIntensity(static_cast<Intensity>(std::clamp(intensity, 0, 2)));
  const auto cursor = QCursor::pos();
  auto *screen = screenFor(cursor);
  const auto g = screen->geometry();
  const QPoint onEdge(g.right(), std::clamp(cursor.y(), g.top() + 80, g.bottom() - 80));

  showEdgeFlash(screen, Right, onEdge);
  QTimer::singleShot(450, this, [this] { showRing(QCursor::pos(), true); });
  QTimer::singleShot(1100, this, [this] {
    m_sinceSwapStarted.invalidate();
    showPill(int(PillState::Done), tr("Transition effects are on"), 2200);
  });
}

} // namespace deskflow::gui
