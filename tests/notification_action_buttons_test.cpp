#include "render/core/renderer.h"
#include "render/core/texture_manager.h"
#include "shell/notification/notification_action_buttons.h"
#include "tests/test_check.h"
#include "ui/controls/button.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

  class StubRenderer final : public Renderer {
  public:
    // Advance proportional to the font size, so button widths follow the scale predictably.
    TextMetrics measureText(
        std::string_view text, float fontSize, const TextFont&, float maxWidth, int maxLines, TextAlign, TextEllipsize,
        bool
    ) override {
      const float advance = fontSize * 0.6F;
      const float natural = static_cast<float>(text.size()) * advance;
      float width = natural;
      int lineCount = text.empty() ? 0 : 1;
      if (maxWidth > 0.0F && natural > maxWidth) {
        const float perLine = std::floor(maxWidth / advance) * advance;
        lineCount = perLine > 0.0F ? static_cast<int>(std::ceil(natural / perLine)) : 1;
        if (maxLines > 0) {
          lineCount = std::min(lineCount, maxLines);
        }
        width = maxWidth;
      }
      return TextMetrics{
          .width = width,
          .right = width,
          .bottom = fontSize * static_cast<float>(lineCount),
          .lineCount = lineCount,
      };
    }

    TextMetrics measureFont(float fontSize, const TextFont&) override { return TextMetrics{.bottom = fontSize}; }

    void measureTextCursorStops(
        std::string_view, float, const std::vector<std::size_t>&, std::vector<float>&, const TextFont&
    ) override {}

    void measureTextCursorStopsWrapped(
        std::string_view, float, const std::vector<std::size_t>&, float, std::vector<TextCursorStop>&, const TextFont&
    ) override {}

    TextMetrics measureGlyph(char32_t, float) override {
      return TextMetrics{
          .width = 18.0F,
          .left = 1.5F,
          .right = 19.5F,
          .top = -15.0F,
          .bottom = 3.0F,
          .inkTop = -15.0F,
          .inkBottom = 3.0F,
          .inkLeft = 1.5F,
          .inkRight = 19.5F,
      };
    }

    TextureManager& textureManager() override { std::abort(); }
    float renderScale() const noexcept override { return 1.0F; }
  };

} // namespace

int main() {
  StubRenderer renderer;
  // Two short labels: one row at 300 px, two rows at 100 px.
  const std::vector<NotificationActionItem> items = {
      {.key = "photo", .label = "Open", .glyph = "photo"}, {.key = "copy", .label = "Copy", .glyph = "copy"}
  };
  constexpr float kGap = 4.0F;

  // Auto draws text when the text buttons fit one row, icons when they would wrap.
  TEST_CHECK(!notificationActionsUseIcons(renderer, NotificationActionStyle::Auto, items, 1.0F, 300.0F, kGap));
  TEST_CHECK(notificationActionsUseIcons(renderer, NotificationActionStyle::Auto, items, 1.0F, 100.0F, kGap));
  // A larger scale makes the same labels wider, so they no longer fit the same row.
  TEST_CHECK(!notificationActionsUseIcons(renderer, NotificationActionStyle::Auto, items, 1.0F, 200.0F, kGap));
  TEST_CHECK(notificationActionsUseIcons(renderer, NotificationActionStyle::Auto, items, 3.0F, 200.0F, kGap));
  // A single button is always one row.
  TEST_CHECK(!notificationActionsUseIcons(renderer, NotificationActionStyle::Auto, {items.front()}, 1.0F, 10.0F, kGap));

  // Text and Icon don't measure.
  TEST_CHECK(!notificationActionsUseIcons(renderer, NotificationActionStyle::Text, items, 1.0F, 10.0F, kGap));
  TEST_CHECK(notificationActionsUseIcons(renderer, NotificationActionStyle::Icon, items, 1.0F, 1000.0F, kGap));

  // Icon buttons carry the label as tooltip, text buttons as text.
  const auto icon = makeNotificationActionButton("copy", "Copy", true, 1.0F);
  const auto text = makeNotificationActionButton("copy", "Copy", false, 1.0F);
  TEST_CHECK(icon->glyph() != nullptr && icon->label() == nullptr);
  TEST_CHECK(text->label() != nullptr);

  // History: a screenshot notification with its own Open button shows that one only.
  const auto historyItems = [](std::vector<std::string> actions, NotificationOrigin origin) {
    return notificationHistoryActionItems(
        Notification{
            .id = 1,
            .origin = origin,
            .actions = std::move(actions),
            .actionStyle = NotificationActionStyle::Icon,
        }
    );
  };
  const auto openCount = [](const std::vector<NotificationActionItem>& actionItems) {
    return std::ranges::count(actionItems, std::string("photo"), &NotificationActionItem::glyph);
  };
  {
    const auto withOpen =
        historyItems({"default", "Open", "photo", "Open", "copy", "Copy"}, NotificationOrigin::Internal);
    TEST_CHECK(withOpen.size() == 2 && openCount(withOpen) == 1);
    TEST_CHECK(withOpen.front().key == "photo");
  }
  // With an empty button list, "default" stays as the one way to open the file, drawn as the photo glyph.
  {
    const auto onlyDefault = historyItems({"default", "Open"}, NotificationOrigin::Internal);
    TEST_CHECK(onlyDefault.size() == 1 && openCount(onlyDefault) == 1);
    TEST_CHECK(onlyDefault.front().key == "default" && onlyDefault.front().label == "Open");
    // It counts in the auto decision like any other button.
    TEST_CHECK(!notificationActionsUseIcons(renderer, NotificationActionStyle::Auto, onlyDefault, 1.0F, 10.0F, kGap));
  }
  // An external app's "default" is never dropped, whatever its other keys are called.
  {
    const auto external = historyItems({"default", "View", "photo", "Photo"}, NotificationOrigin::External);
    TEST_CHECK(external.size() == 2 && external.front().key == "default");
  }
  return 0;
}
