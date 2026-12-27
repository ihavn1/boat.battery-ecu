#include "shutdown_helper.h"

#include "battery_shutdown_persistence.h"
#include "ecu_shutdown_coordinator.h"
#include "ecu_shutdown_interfaces.h"
#include "esp32_shutdown_adapters.h"
#include "esp32_shutdown_monitor.h"
#include "shutdown_interfaces.h"

namespace sensesp {

void setupShutdownMonitor(BatteryMonitor& house_monitor,
                          BatteryMonitor& starter_monitor, uint8_t pin,
                          uint64_t debounce_ms) {
  auto* clock = new ecu_common::Esp32Clock();
  auto* persistence =
      new BatteryShutdownPersistence(house_monitor, starter_monitor);
  auto* sleep_controller = new ecu_common::Esp32DeepSleepController();
  auto* coordinator = new ecu_common::ShutdownCoordinator(
      *clock, *persistence, *sleep_controller, debounce_ms);
  auto* monitor = new ecu_common::Esp32ShutdownMonitor(pin, *coordinator);
  monitor->begin();
}

}  // namespace sensesp
