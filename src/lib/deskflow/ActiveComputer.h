/*
 * Deskflow -- mouse and keyboard sharing utility
 * SPDX-FileCopyrightText: (C) 2026 Deskflow Devs
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include "base/DirectionTypes.h"
#include "base/Event.h"

#include <QString>

#include <cstdint>
#include <string>
#include <utility>

namespace deskflow {

//! Platform name of this build, as sent in kMsgDPlatform and kMsgDActiveComputer.
inline std::string localPlatformName()
{
#if defined(_WIN32)
  return "windows";
#elif defined(__APPLE__)
  return "mac";
#else
  return "linux";
#endif
}

//! Name of an edge in ipc messages to the gui: "left", "right", "top", "bottom" or "".
inline QString directionName(Direction direction)
{
  switch (direction) {
  case Direction::Left:
    return QStringLiteral("left");
  case Direction::Right:
    return QStringLiteral("right");
  case Direction::Top:
    return QStringLiteral("top");
  case Direction::Bottom:
    return QStringLiteral("bottom");
  default:
    return {};
  }
}

/**
 * Tells the gui that the cursor left this computer at \p x, \p y ("leave") or arrived at it
 * ("enter"), in this computer's desktop coordinates, so it can show where.
 */
void notifyCrossing(bool entering, int32_t x, int32_t y);

//! Event data for EventTypes::AppDragPush.
class DragPushInfo : public EventData
{
public:
  explicit DragPushInfo(Direction direction) : m_direction(direction)
  {
    // do nothing
  }
  ~DragPushInfo() override = default;

  Direction m_direction;
};

//! Event data for EventTypes::AppSwitchToComputerRequest.
class SwitchRequestInfo : public EventData
{
public:
  explicit SwitchRequestInfo(std::string computer) : m_computer(std::move(computer))
  {
    // do nothing
  }
  ~SwitchRequestInfo() override = default;

  std::string m_computer;
};

} // namespace deskflow
