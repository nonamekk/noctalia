#pragma once

#include "notification/notification.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

class Button;
class Renderer;

// Action buttons shared by the notification toast and the Control Center history card.

struct NotificationActionItem {
  std::string key;   // passed back when the button is clicked
  std::string label; // text, or the tooltip of an icon button
  std::string glyph; // icon buttons; glyph-keyed notifications use the key
};

// An icon button showing the glyph with the label as tooltip, or a text button.
std::unique_ptr<Button>
makeNotificationActionButton(std::string_view glyph, std::string_view label, bool icon, float scale);

// The Control Center history card's buttons. History has no click-to-open, so "default" gets an Open button too,
// drawn with the photo glyph as an icon. An internal notification that has its own Open button ("photo", the
// screenshot notification) shows only that one.
std::vector<NotificationActionItem> notificationHistoryActionItems(const Notification& notification);

// Whether the buttons draw as icons. Auto wraps the text buttons with wrapButtonsIntoRows at the caller's row width
// and gap, the same call its layout makes, and picks icons when they take more than one row.
bool notificationActionsUseIcons(
    Renderer& renderer, NotificationActionStyle style, const std::vector<NotificationActionItem>& items, float scale,
    float rowWidth, float gap
);
