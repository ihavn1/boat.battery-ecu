#pragma once

#include "battery_monitor.h"
#include "ecu_shutdown_interfaces.h"

namespace sensesp {

class BatteryShutdownPersistence : public ecu_common::IShutdownPersistence {
 public:
  BatteryShutdownPersistence(BatteryMonitor& house_monitor,
                             BatteryMonitor& starter_monitor)
      : house_monitor_(house_monitor), starter_monitor_(starter_monitor) {}

  bool save() override {
    const bool house_saved = house_monitor_.save_state();
    const bool starter_saved = starter_monitor_.save_state();
    return house_saved && starter_saved;
  }

 private:
  BatteryMonitor& house_monitor_;
  BatteryMonitor& starter_monitor_;
};

}  // namespace sensesp
