#include "notification/notification_history_store.h"
#include "notification/notification_manager.h"
#include "notification_history_test_utils.h"
#include "security/encrypted_file_store.h"
#include "tests/test_check.h"

#include <cstdint>
#include <deque>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {

  Notification makeNotification(std::uint32_t id, NotificationOrigin origin, NotificationActionStyle style) {
    return Notification{
        .id = id,
        .origin = origin,
        .appName = "Noctalia",
        .summary = "Screenshot saved",
        .body = "screenshot.png",
        .timeout = 6000,
        .urgency = Urgency::Normal,
        .actions = {"default", "Open", "photo", "Open", "copy", "Copy"},
        .actionStyle = style,
        .receivedTime = Clock::now(),
        .receivedWallClock = WallClock::now(),
    };
  }

  NotificationHistoryEntry entryFor(Notification notification) {
    return NotificationHistoryEntry{.notification = std::move(notification), .active = false, .eventSerial = 1};
  }

  std::optional<NotificationActionStyle>
  loadedStyle(const std::deque<NotificationHistoryEntry>& entries, std::uint32_t id) {
    for (const auto& entry : entries) {
      if (entry.notification.id == id) {
        return entry.notification.actionStyle;
      }
    }
    return std::nullopt;
  }

} // namespace

int main() {
  const auto dir = std::filesystem::temp_directory_path()
      / ("noctalia-test-" + std::to_string(static_cast<long long>(getpid())) + "-history-action-style");
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  const auto path = dir / "history.enc";
  const auto key = notificationHistoryTestKey();

  std::deque<NotificationHistoryEntry> saved;
  saved.push_back(entryFor(makeNotification(1, NotificationOrigin::Internal, NotificationActionStyle::Icon)));
  saved.push_back(entryFor(makeNotification(2, NotificationOrigin::Internal, NotificationActionStyle::Auto)));
  saved.push_back(entryFor(makeNotification(3, NotificationOrigin::Internal, NotificationActionStyle::Text)));
  // External notifications only ever draw text, whatever the file says.
  saved.push_back(entryFor(makeNotification(4, NotificationOrigin::External, NotificationActionStyle::Icon)));
  const bool wrote = saveNotificationHistoryToFile(path, saved, 5, 1, key);

  // The style survives a save and load.
  std::deque<NotificationHistoryEntry> loaded;
  std::uint32_t nextId = 0;
  std::uint64_t changeSerial = 0;
  const bool read = loadNotificationHistoryFromFile(path, loaded, nextId, changeSerial, key);

  // A history file written before the field existed loads as text.
  auto json = readNotificationHistoryJson(path, key);
  for (auto& entry : json.at("entries")) {
    entry.at("notification").erase("action_style");
  }
  const std::string legacyText = json.dump();
  const std::vector<std::uint8_t> legacyBytes(legacyText.begin(), legacyText.end());
  const bool wroteLegacy = security::writeEncryptedFile(path, legacyBytes, key, {"notification-history-v1", "history"});
  std::deque<NotificationHistoryEntry> legacy;
  const bool readLegacy = loadNotificationHistoryFromFile(path, legacy, nextId, changeSerial, key);

  // Remove the temp dir before checking: TEST_CHECK exits without running destructors.
  std::filesystem::remove_all(dir);

  TEST_CHECK(wrote && read && wroteLegacy && readLegacy);
  TEST_CHECK(loaded.size() == 4 && legacy.size() == 4);
  TEST_CHECK(loadedStyle(loaded, 1) == NotificationActionStyle::Icon);
  TEST_CHECK(loadedStyle(loaded, 2) == NotificationActionStyle::Auto);
  TEST_CHECK(loadedStyle(loaded, 3) == NotificationActionStyle::Text);
  TEST_CHECK(loadedStyle(loaded, 4) == NotificationActionStyle::Text);
  for (const std::uint32_t id : {1U, 2U, 3U, 4U}) {
    TEST_CHECK(loadedStyle(legacy, id) == NotificationActionStyle::Text);
  }
  return 0;
}
