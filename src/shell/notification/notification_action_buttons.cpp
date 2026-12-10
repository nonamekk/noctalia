#include "shell/notification/notification_action_buttons.h"

#include "i18n/i18n.h"
#include "notification/notification_manager.h"
#include "render/core/renderer.h"
#include "ui/builders.h"
#include "ui/controls/button.h"
#include "ui/style.h"
#include "util/string_utils.h"

#include <algorithm>
#include <cstddef>

namespace {

  constexpr std::string_view kOpenGlyph = "photo";

  std::string historyActionLabel(std::string_view actionKey, std::string_view actionLabel) {
    if (!StringUtils::isBlank(actionLabel)) {
      return std::string(actionLabel);
    }
    if (actionKey == "default") {
      return i18n::tr("notifications.actions.open");
    }
    if (actionKey == "inline-reply") {
      return i18n::tr("notifications.inline-reply.button");
    }
    return i18n::tr("notifications.actions.fallback");
  }

} // namespace

std::unique_ptr<Button>
makeNotificationActionButton(std::string_view glyph, std::string_view label, bool icon, float scale) {
  if (icon) {
    auto button = ui::button({
        .glyph = std::string(glyph),
        .glyphSize = Style::fontSizeBody * scale,
        .variant = ButtonVariant::Default,
        .padding = Style::spaceXs * scale,
        .styleRadius = Style::radiusMd,
        .styleRadiusScale = scale,
    });
    button->setTooltip(label);
    return button;
  }
  return ui::button({
      .text = std::string(label),
      .fontSize = Style::fontSizeCaption * scale,
      .variant = ButtonVariant::Default,
  });
}

bool notificationActionsUseIcons(
    Renderer& renderer, NotificationActionStyle style, const std::vector<NotificationActionItem>& items, float scale,
    float rowWidth, float gap
) {
  switch (style) {
  case NotificationActionStyle::Text:
    return false;
  case NotificationActionStyle::Icon:
    return true;
  case NotificationActionStyle::Auto:
    break;
  }
  std::vector<std::unique_ptr<Button>> textButtons;
  textButtons.reserve(items.size());
  for (const auto& item : items) {
    textButtons.push_back(makeNotificationActionButton(item.glyph, item.label, false, scale));
  }
  return wrapButtonsIntoRows(renderer, textButtons, rowWidth, gap).size() > 1;
}

std::vector<NotificationActionItem> notificationHistoryActionItems(const Notification& notification) {
  const auto& actions = notification.actions;
  const std::size_t limit = std::min(actions.size(), kMaxNotificationActions * 2);
  bool hasOpenButton = false;
  if (notification.origin == NotificationOrigin::Internal) {
    for (std::size_t i = 0; i + 1 < limit; i += 2) {
      hasOpenButton = hasOpenButton || actions[i] == kOpenGlyph;
    }
  }

  std::vector<NotificationActionItem> items;
  for (std::size_t i = 0; i + 1 < limit; i += 2) {
    const std::string& actionKey = actions[i];
    if (actionKey.empty()) {
      continue;
    }
    std::string glyph = actionKey;
    if (actionKey == "default") {
      if (hasOpenButton) {
        continue;
      }
      glyph = kOpenGlyph;
    }
    items.push_back({
        .key = actionKey,
        .label = historyActionLabel(actionKey, actions[i + 1]),
        .glyph = std::move(glyph),
    });
  }
  return items;
}
