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

  const NotificationActionRestore kRestore{.kind = "screenshot-saved", .target = "/shots/screenshot.png"};
  const NotificationPreview kPreview{.path = "/shots/screenshot.png", .width = 1920, .height = 1080};

  Notification makeNotification(std::uint32_t id, NotificationOrigin origin) {
    return Notification{
        .id = id,
        .origin = origin,
        .appName = "Noctalia",
        .summary = "Screenshot saved",
        .timeout = 6000,
        .urgency = Urgency::Normal,
        .actions = {"default", "Open", "photo", "Open"},
        .historyPreview = kPreview,
        .historyIcon = std::string("noctalia-glyph:screenshot"),
        .actionRestore = kRestore,
        .receivedTime = Clock::now(),
        .receivedWallClock = WallClock::now(),
    };
  }

  const Notification* findLoaded(const std::deque<NotificationHistoryEntry>& entries, std::uint32_t id) {
    for (const auto& entry : entries) {
      if (entry.notification.id == id) {
        return &entry.notification;
      }
    }
    return nullptr;
  }

  // The history store keeps the history preview, icon and action restore of internal entries.
  void checkStore() {
    const auto dir = std::filesystem::temp_directory_path()
        / ("noctalia-test-" + std::to_string(static_cast<long long>(getpid())) + "-history-restore");
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto path = dir / "history.enc";
    const auto key = notificationHistoryTestKey();

    std::deque<NotificationHistoryEntry> saved;
    saved.push_back({.notification = makeNotification(1, NotificationOrigin::Internal), .active = false});
    saved.push_back({.notification = makeNotification(2, NotificationOrigin::External), .active = false});
    const bool wrote = saveNotificationHistoryToFile(path, saved, 3, 1, key);
    std::deque<NotificationHistoryEntry> loaded;
    std::uint32_t nextId = 0;
    std::uint64_t serial = 0;
    const bool read = loadNotificationHistoryFromFile(path, loaded, nextId, serial, key);

    // History written before these fields existed loads without them.
    auto json = readNotificationHistoryJson(path, key);
    for (auto& entry : json.at("entries")) {
      for (const char* field : {"history_preview", "history_icon", "action_restore"}) {
        entry.at("notification").erase(field);
      }
    }
    const std::string legacyText = json.dump();
    const std::vector<std::uint8_t> legacyBytes(legacyText.begin(), legacyText.end());
    const bool wroteLegacy =
        security::writeEncryptedFile(path, legacyBytes, key, {"notification-history-v1", "history"});
    std::deque<NotificationHistoryEntry> legacy;
    const bool readLegacy = loadNotificationHistoryFromFile(path, legacy, nextId, serial, key);
    // Remove the temp dir before checking: TEST_CHECK exits without running destructors.
    std::filesystem::remove_all(dir);

    TEST_CHECK(wrote && read && wroteLegacy && readLegacy);
    const Notification* internal = findLoaded(loaded, 1);
    TEST_CHECK(internal != nullptr);
    TEST_CHECK(internal->historyPreview == kPreview);
    TEST_CHECK(internal->historyIcon == std::optional<std::string>("noctalia-glyph:screenshot"));
    TEST_CHECK(internal->actionRestore == kRestore);
    // External entries never carry them.
    const Notification* external = findLoaded(loaded, 2);
    TEST_CHECK(external != nullptr);
    TEST_CHECK(!external->historyPreview && !external->historyIcon && !external->actionRestore);
    const Notification* old = findLoaded(legacy, 1);
    TEST_CHECK(old != nullptr);
    TEST_CHECK(!old->historyPreview && !old->historyIcon && !old->actionRestore);
  }

  // A history entry whose live handler is gone gets its actions back from the registered restorer.
  void checkRestorer() {
    NotificationManager manager;
    std::vector<std::string> liveKeys;
    std::vector<std::string> restoredKeys;
    std::vector<std::pair<std::uint32_t, std::string>> restores;
    manager.setInternalActionRestorer(
        kRestore.kind,
        [&](std::uint32_t id, const NotificationActionRestore& restore) -> InternalNotificationActionHandler {
          restores.emplace_back(id, restore.target);
          return
              [&restoredKeys](const std::string& actionKey, const std::string&) { restoredKeys.push_back(actionKey); };
        }
    );

    const auto add = [&manager, &liveKeys](std::string summary, std::optional<NotificationActionRestore> restore) {
      return manager.addOrReplace(
          NotificationRequest{
              .appName = "Noctalia",
              .summary = std::move(summary),
              .origin = NotificationOrigin::Internal,
              .persistInHistory = true,
              .actions = {"default", "Open", "photo", "Open"},
              .actionHandler =
                  [&liveKeys](const std::string& actionKey, const std::string&) { liveKeys.push_back(actionKey); },
              .actionRestore = std::move(restore),
          }
      );
    };
    const auto shot = add("shot", kRestore);
    const auto plain = add("plain", std::nullopt);
    const auto unknown = add("unknown", NotificationActionRestore{.kind = "other", .target = "x"});

    // While live, the live handler runs.
    TEST_CHECK(manager.invokeAction(shot, "photo", false));
    TEST_CHECK(liveKeys == std::vector<std::string>{"photo"} && restores.empty());

    // Dismissed toasts keep their history entry but lose the live handler.
    for (const auto id : {shot, plain, unknown}) {
      TEST_CHECK(manager.close(id, CloseReason::Dismissed));
    }
    TEST_CHECK(manager.canInvokeFromHistory(shot));
    TEST_CHECK(!manager.canInvokeFromHistory(plain));
    TEST_CHECK(!manager.canInvokeFromHistory(unknown));

    TEST_CHECK(manager.invokeAction(shot, "photo", true));
    TEST_CHECK(restores.size() == 1 && restores.front() == std::pair{shot, kRestore.target});
    TEST_CHECK(restoredKeys == std::vector<std::string>{"photo"});
    // A restorable entry keeps its buttons after an action.
    TEST_CHECK(manager.canInvokeFromHistory(shot));
    TEST_CHECK(manager.invokeAction(shot, "default", true));
    TEST_CHECK(restoredKeys == std::vector<std::string>({"photo", "default"}));

    // Other internal entries stay as before.
    TEST_CHECK(!manager.invokeAction(plain, "photo", true));
    TEST_CHECK(liveKeys.size() == 1);

    // Without a restorer the entry is not invokable.
    manager.setInternalActionRestorer(kRestore.kind, nullptr);
    TEST_CHECK(!manager.canInvokeFromHistory(shot));
    TEST_CHECK(!manager.invokeAction(shot, "photo", true));
  }

} // namespace

int main() {
  checkStore();
  checkRestorer();
  return 0;
}
