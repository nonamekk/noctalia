#pragma once

#include "notification/notification.h"

#include <cmath>
#include <utility>

// Tallest a notification preview image gets, before scale. Shared by the toast and the Control Center history card.
inline constexpr float kNotificationPreviewMaxHeight = 140.0F;

// Preview size in a text column: full width at the image's aspect, capped in height.
inline std::pair<float, float>
notificationPreviewSize(const NotificationPreview& preview, float maxWidth, float scale) {
  if (preview.width <= 0 || preview.height <= 0 || maxWidth <= 0.0F) {
    return {0.0F, 0.0F};
  }
  const float aspect = static_cast<float>(preview.width) / static_cast<float>(preview.height);
  float height = maxWidth / aspect;
  float width = maxWidth;
  const float maxHeight = kNotificationPreviewMaxHeight * scale;
  if (height > maxHeight) {
    height = maxHeight;
    width = height * aspect;
  }
  return {std::round(width), std::round(height)};
}
