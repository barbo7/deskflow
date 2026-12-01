/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Devs
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#include "EdgePushAccumulatorTests.h"

#include "deskflow/EdgePushAccumulator.h"

using deskflow::EdgePushAccumulator;
using namespace std::chrono_literals;

namespace {

const auto kRight = static_cast<uint32_t>(DirectionMask::RightMask);

EdgePushAccumulator::Edges atRight()
{
  EdgePushAccumulator::Edges at;
  at.right = true;
  return at;
}

} // namespace

void EdgePushAccumulatorTests::feed_pushIntoWatchedEdge_triggersAtThreshold()
{
  EdgePushAccumulator push(kRight, 100);
  auto now = EdgePushAccumulator::Clock::now();

  QVERIFY(!push.feed(40, 0, atRight(), now));
  QVERIFY(!push.feed(40, 0, atRight(), now += 10ms));
  QVERIFY(push.feed(40, 0, atRight(), now += 10ms));
}

void EdgePushAccumulatorTests::progress_growsWithPushAndFades()
{
  EdgePushAccumulator push(kRight, 100);
  auto now = EdgePushAccumulator::Clock::now();
  QCOMPARE(push.progress(now), 0.0);

  push.feed(25, 0, atRight(), now += 10ms);
  QCOMPARE(push.progress(now), 0.25);
  QCOMPARE(push.direction(), Direction::Right);
  push.feed(25, 0, atRight(), now += 10ms);
  QCOMPARE(push.progress(now), 0.5);

  // a push that stops moving fades once the window has passed
  QCOMPARE(push.progress(now + 1s), 0.0);

  // and a completed push starts again from nothing
  push.feed(60, 0, atRight(), now += 10ms);
  QCOMPARE(push.progress(now), 0.0);
}

void EdgePushAccumulatorTests::pushDirection_findsTheEdge()
{
  EdgePushAccumulator::Edges at;
  at.right = true;
  QCOMPARE(EdgePushAccumulator::pushDirection(5, 0, at), Direction::Right);
  QCOMPARE(EdgePushAccumulator::pushDirection(-5, 0, at), Direction::NoDirection);
  QCOMPARE(EdgePushAccumulator::pushDirection(0, 5, at), Direction::NoDirection);

  at = {};
  at.top = true;
  QCOMPARE(EdgePushAccumulator::pushDirection(0, -5, at), Direction::Top);
}

void EdgePushAccumulatorTests::feed_pushIntoUnwatchedEdge_neverTriggers()
{
  EdgePushAccumulator push(kRight, 100);
  auto now = EdgePushAccumulator::Clock::now();
  EdgePushAccumulator::Edges atLeft;
  atLeft.left = true;

  for (int i = 0; i < 10; ++i) {
    QVERIFY(!push.feed(-50, 0, atLeft, now += 10ms));
  }
}

void EdgePushAccumulatorTests::feed_movingAlongEdge_neverTriggers()
{
  // e.g. dragging a scroll bar at the right edge of the screen
  EdgePushAccumulator push(kRight, 100);
  auto now = EdgePushAccumulator::Clock::now();

  for (int i = 0; i < 10; ++i) {
    QVERIFY(!push.feed(0, 50, atRight(), now += 10ms));
  }
}

void EdgePushAccumulatorTests::feed_awayFromEdge_resetsPush()
{
  EdgePushAccumulator push(kRight, 100);
  auto now = EdgePushAccumulator::Clock::now();

  QVERIFY(!push.feed(60, 0, atRight(), now += 10ms));
  QVERIFY(!push.feed(-5, 0, atRight(), now += 10ms));
  QVERIFY(!push.feed(60, 0, atRight(), now += 10ms));
  QVERIFY(push.feed(60, 0, atRight(), now += 10ms));
}

void EdgePushAccumulatorTests::feed_stillAtEdge_keepsPush()
{
  // a slow trackpad sends movements that round to nothing in between
  EdgePushAccumulator push(kRight, 100);
  auto now = EdgePushAccumulator::Clock::now();

  QVERIFY(!push.feed(60, 0, atRight(), now += 10ms));
  QVERIFY(!push.feed(0, 0, atRight(), now += 10ms));
  QVERIFY(!push.feed(0, 3, atRight(), now += 10ms));
  QVERIFY(push.feed(60, 0, atRight(), now += 10ms));
}

void EdgePushAccumulatorTests::feed_offEdge_resetsPush()
{
  EdgePushAccumulator push(kRight, 100);
  auto now = EdgePushAccumulator::Clock::now();

  QVERIFY(!push.feed(60, 0, atRight(), now += 10ms));
  QVERIFY(!push.feed(0, 0, {}, now += 10ms));
  QVERIFY(!push.feed(60, 0, atRight(), now += 10ms));
}

void EdgePushAccumulatorTests::feed_pause_resetsPush()
{
  EdgePushAccumulator push(kRight, 100);
  auto now = EdgePushAccumulator::Clock::now();

  QVERIFY(!push.feed(60, 0, atRight(), now));
  QVERIFY(!push.feed(60, 0, atRight(), now += 1s));
  QVERIFY(push.feed(60, 0, atRight(), now += 10ms));
}

void EdgePushAccumulatorTests::feed_afterTrigger_staysQuiet()
{
  EdgePushAccumulator push(kRight, 100);
  auto now = EdgePushAccumulator::Clock::now();

  QVERIFY(push.feed(200, 0, atRight(), now));
  QVERIFY(!push.feed(200, 0, atRight(), now += 1s));
  QVERIFY(push.feed(200, 0, atRight(), now += 5s));
}

QTEST_MAIN(EdgePushAccumulatorTests)
