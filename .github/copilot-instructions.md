# ESP32 Battery Monitor for Marine Vessel (SensESP-based)

## Project Overview
ESP32-based battery monitoring system for a boat, measuring voltage, current, power, temperature, and tracking amp-hours (Ah) for both house (200Ah) and starter (110Ah) batteries. Integrates with Signal K server for marine data distribution and allows remote configuration via Node-RED.

**Hardware:**
- AZ-Delivery ESP32 Dev Kit C V4
- 2x INA226 current/voltage sensors (I2C addresses: 0x40 house, 0x41 starter)
- Dallas OneWire temperature sensors on GPIO 25

**Key Dependencies:**
- SensESP 3.1.1 (Signal K integration framework)
- INA226 sensor library
- OneWire temperature sensors
- ESP32 Arduino framework 3.20017+

**Shared implementation:** Battery domain/configuration, Ah calculation,
BatteryMonitor, sensor/storage interfaces, INA226/NVS adapters, and the
SensESP Signal K/PUT pipeline live in
`../all-ecu-workspace/boat.ecu-common/include/battery` and
`../all-ecu-workspace/boat.ecu-common/src/battery_helper.cpp`. Keep house and
starter names, Signal K paths, capacities, I2C sensor instances, and the
`house`/`start` persistence key prefixes project-specific. Preserve the
`battcfg` namespace, immediate PUT saves, hourly safety net, and both-battery
shutdown save semantics.

## Architecture & Data Flow

### SOLID Architecture Overview
The codebase follows SOLID principles with clear separation of concerns:

```
┌──────────────────────────────────────────────────────────────┐
│                     Application Layer                         │
│                      (main.cpp)                               │
│  - Uses factories to create domain and infrastructure objects │
│  - Wires dependencies using dependency injection              │
└──────────────────────────────────────────────────────────────┘
                              ↓
┌──────────────────────────────────────────────────────────────┐
│                    Orchestration Layer                        │
│           (BatteryMonitor, TemperatureMonitor)                │
│  - Coordinates domain objects and infrastructure              │
│  - Manages periodic tasks (read, integrate, persist)          │
│  - No business logic, only workflow coordination              │
└──────────────────────────────────────────────────────────────┘
                              ↓
┌─────────────────────┬────────────────────────────────────────┐
│   Domain Layer      │      Infrastructure Layer              │
│   (Battery,         │  (ISensor, ITemperatureSensor,         │
│    AmpHourCalc,     │   IStorageProvider, NVSStorageAdapter) │
│    BatteryConfig)   │                                        │
│                     │  - Abstract interfaces                 │
│  - Pure business    │  - Concrete hardware implementations   │
│    logic            │  - No domain knowledge                 │
│  - Framework-free   │                                        │
└─────────────────────┴────────────────────────────────────────┘
```

### Core Components

1. **Domain Layer** (Pure Business Logic)
   - **Battery** ([../all-ecu-workspace/boat.ecu-common/include/battery/battery.h](../all-ecu-workspace/boat.ecu-common/include/battery/battery.h))
     - Core entity: tracks voltage, current, power, Ah, SOC
     - Uses AmpHourCalculator for Coulomb counting
     - Framework-agnostic, testable without hardware

   - **AmpHourCalculator** ([../all-ecu-workspace/boat.ecu-common/include/battery/ah_calculator.h](../all-ecu-workspace/boat.ecu-common/include/battery/ah_calculator.h))
     - Integrates current over time to track Ah
     - Applies charge/discharge efficiency compensation
     - Clamps Ah between 0 and battery capacity

   - **BatteryConfig** ([../all-ecu-workspace/boat.ecu-common/include/battery/battery_config.h](../all-ecu-workspace/boat.ecu-common/include/battery/battery_config.h))
     - Immutable configuration: chip name, Signal K paths, capacity
     - Value object pattern for dependency injection

2. **Orchestration Layer** (Application Services)
   - **BatteryMonitor** ([../all-ecu-workspace/boat.ecu-common/include/battery/battery_monitor.h](../all-ecu-workspace/boat.ecu-common/include/battery/battery_monitor.h))
     - Coordinates Battery domain object with ISensor and IStorageProvider
     - Manages periodic tasks: update_readings(), integrate(), maybe_persist()
     - Handles persistence: immediate on PUT, hourly safety-net if ≥0.5 Ah delta
       (GPIO34 shutdown handling below is now the primary persistence path)

   - **TemperatureMonitor** ([src/temperature_monitor.cpp](src/temperature_monitor.cpp), [include/temperature_monitor.h](include/temperature_monitor.h))
     - Coordinates temperature sensors with Signal K
     - Reads sensors at configured interval (2s default)

3. **Infrastructure Layer** (Hardware Abstraction)
   - **ISensor** ([../all-ecu-workspace/boat.ecu-common/include/battery/sensors/i_sensor.h](../all-ecu-workspace/boat.ecu-common/include/battery/sensors/i_sensor.h))
     - Interface: `voltage()`, `current()`, `power()`
     - Implementations: INA226Adapter, MockSensor

   - **ITemperatureSensor** ([include/i_temperature_sensor.h](include/i_temperature_sensor.h))
     - Interface: `temperature()`
     - Implementations: DallasOneWireAdapter, MockTemperatureSensor

   - **IStorageProvider** ([../all-ecu-workspace/boat.ecu-common/include/battery/storage/i_storage_provider.h](../all-ecu-workspace/boat.ecu-common/include/battery/storage/i_storage_provider.h))
     - Interface: `save(key, value)`, `load(key, default_value)`
     - Implementation: NVSStorageAdapter wraps ESP32 Preferences

4. **Factory Layer** (Object Creation)
   - **BatteryFactory** ([include/battery_factory.h](include/battery_factory.h))
     - Configures Battery instances for this ECU; shared monitoring is in `ecu-common`
     - Methods: `createHouseBattery()`, `createStarterBattery()`

   - **SensorFactory** ([src/sensor_factory.cpp](src/sensor_factory.cpp), [include/sensor_factory.h](include/sensor_factory.h))
     - Creates hardware sensor instances (INA226, DS18B20)
     - Methods: `createHouseBatterySensor()`, `createStarterBatterySensor()`

5. **Signal K Integration** ([../all-ecu-workspace/boat.ecu-common/src/battery_helper.cpp](../all-ecu-workspace/boat.ecu-common/src/battery_helper.cpp))
   - Wires Battery/BatteryMonitor to SensESP framework
   - RepeatSensor lambdas sample Battery state at 1Hz
   - SKOutputFloat publishes to Signal K paths
   - SKPutRequestListener handles remote configuration
   - Custom ValueConsumer classes persist changes immediately

6. **Temperature Monitoring** ([src/onewire_helper.cpp](src/onewire_helper.cpp))
   - Dallas OneWire sensors on GPIO 25
   - Read every 2s (TEMPERATURE_READ_DELAY_MS)
   - Applied linear calibration transforms

7. **Emergency Shutdown Persistence** (`include/battery_shutdown_persistence.h`,
   `src/shutdown_helper.cpp`,
   `../all-ecu-workspace/boat.ecu-common/include/ecu_shutdown_coordinator.h`)
   - The shared `ecu_common::ShutdownCoordinator` debounces GPIO34, calls the
     Battery persistence adapter, and requests deep sleep only when both saves
     succeed.
   - `BatteryShutdownPersistence` always attempts both house and starter saves,
     even if the first fails.
   - The shared `Esp32ShutdownMonitor` uses a GPIO34 falling-edge ISR and a
     dedicated FreeRTOS task; it stops WiFi before saving.
   - `shutdown_helper.cpp` wires the shared ESP32 clock/sleep adapters and
     monitor through `setupShutdownMonitor()` from `main.cpp`.
   - GPIO34 uses plain `INPUT` (no internal pull-up): the signal is driven by
     an external voltage divider, and a pull-up would load/skew its level

### Data Pipeline Pattern
```
Hardware Layer:
  INA226 Sensor (0x40, 0x41) → ISensor interface

Orchestration Layer:
  BatteryMonitor.update_readings() → Battery.update_sensor_readings()
  BatteryMonitor.integrate() → Battery.integrate_current()
  BatteryMonitor.maybe_persist() → IStorageProvider.save()

Domain Layer:
  Battery → AmpHourCalculator.integrate_current() → Ah value
  Battery.soc() → (Ah / Current Capacity) * 100  [returns 0-100%]

Signal K Layer (shared battery_helper.cpp):
  RepeatSensor<float>([battery]() { return battery->voltage(); })
    → SKOutputFloat("electrical.batteries.house.voltage")

  RepeatSensor<float>([battery]() { return battery->soc() / 100.0f; })
    → SKOutputFloat("electrical.batteries.house.capacity.stateOfCharge")  [0-1 ratio]

  SKPutRequestListener<float>("electrical.batteries.house.capacity.remaining")
    → AhConsumer → battery->set_ah() → monitor->save_state()
```

### Hardware Configuration
- INA226 sensors: 256-sample averaging, shunt 0.0075Ω, LSB 0.250mA
- House battery: I2C 0x40, 200Ah capacity
- Starter battery: I2C 0x41, 110Ah capacity
- Temperature sensors: Dallas OneWire, GPIO 25
- Shutdown signal: GPIO34, active low, falling edge, driven by an external voltage divider

## Development Workflows

### Build & Deploy
```bash
# Build for ESP32 (uses default_envs = az-delivery-devkit-v4)
pio run

# Upload to device
pio run --target upload

# Monitor serial output (115200 baud)
pio device monitor

# Clean build artifacts
pio run --target clean
```

### Key Build Configuration ([platformio.ini](platformio.ini))
- Platform: espressif32@^6.9.0
- Framework: Arduino
- Board: az-delivery-devkit-v4
- Monitor: 115200 baud with esp32_exception_decoder filter
- Debug level: ARDUHAL_LOG_LEVEL_VERBOSE
- Partition: min_spiffs.csv

### Debugging
- Serial logging via SensESP's `SetupLogging()` (called in setup())
- All debug Serial.print statements removed from production code (see CHANGELOG.md)
- Use `monitor_filters = esp32_exception_decoder` for crash analysis

## Signal K Configuration

### Runtime Parameters (Configurable via SK PUT)
Each battery exposes these Signal K paths for configuration:

| Parameter | House Path | Starter Path | Type | Range |
|-----------|-----------|--------------|------|-------|
| Remaining capacity | `electrical.batteries.house.capacity.remaining` | `electrical.batteries.starter.capacity.remaining` | float | joules |
| Actual capacity | `electrical.batteries.house.capacity.actual` | `electrical.batteries.starter.capacity.actual` | float | joules |
| Nominal capacity | `electrical.batteries.house.capacity.nominal` | `electrical.batteries.starter.capacity.nominal` | float | joules |
| State of charge | `electrical.batteries.house.capacity.stateOfCharge` | `electrical.batteries.starter.capacity.stateOfCharge` | float | ratio 0-1 |
| Charge efficiency | `electrical.batteries.house.configuration.chargeEfficiency` | `electrical.batteries.starter.configuration.chargeEfficiency` | float | 0-100% |
| Discharge efficiency | `electrical.batteries.house.configuration.dischargeEfficiency` | `electrical.batteries.starter.configuration.dischargeEfficiency` | float | 0-100% |

**Example PUT request** (see [NODE_RED_CONFIGURATION.md](NODE_RED_CONFIGURATION.md) for Node-RED flows):
```http
PUT http://signalk-server:3000/signalk/v1/api/vessels/self/electrical/batteries/house/capacity/remaining
Content-Type: application/json

{"value": 4320000}
```

### Implementation Pattern for SK PUT Listeners
Custom `ValueConsumer<float>` classes handle SK PUT requests by wrapping Battery setters:
```cpp
class RemainingCapacityConsumer : public ValueConsumer<float> {
 public:
  RemainingCapacityConsumer(Battery* bat, BatteryMonitor* mon, float nominal_voltage)
      : battery_(bat), monitor_(mon), nominal_voltage_(nominal_voltage) {}
  void set(const float& new_value) override {
      battery_->set_ah(new_value / (nominal_voltage_ * 3600.0f));
      monitor_->save_state();  // Persist immediately on manual set
  }
 private:
  Battery* battery_;
  BatteryMonitor* monitor_;
};

auto* remaining_capacity_input =
  new SKPutRequestListener<float>(config.remaining_capacity_path());
remaining_capacity_input->connect_to(
  new RemainingCapacityConsumer(battery, monitor, config.nominal_voltage()));
```
This pattern ensures immediate persistence to NVS when configuration is updated remotely.

## Project-Specific Conventions

### Pin References
Use GPIO numbers (not Arduino pin mapping) with named constants:
```cpp
static constexpr uint8_t ONEWIRE_PIN = 25;  // Good
// Avoid: hardcoding 25 or using D25
```

### I2C Addressing
House battery: 0x40, Starter battery: 0x41 (defined in [src/main.cpp](src/main.cpp))

### NVS Persistence Keys
- Namespace: `"battcfg"`
- Key pattern: `{chip_name}_{parameter}` (e.g., `house_ah`, `start_charge`)
- Keep chip_name short (<8 chars) to stay within ESP32 NVS 15-char key limit

### Capacity Distinction
- **Marked Capacity**: Nameplate rating (200Ah house, 110Ah starter) - constant
- **Current Capacity**: Actual usable capacity (may degrade over battery life) - used for SOC calculation and Ah clamping

### Signal K Path Structure
Follow standard: `electrical.batteries.{house|starter}.{parameter}`
Custom efficiency paths use the `configuration` branch because Signal K has no
standard battery fields for coulomb-counting efficiency.

## Critical Implementation Details

### Immediate Persistence on SK PUT
When remaining, actual, nominal capacity, or efficiency is set via SK PUT, it
persists immediately to NVS (in addition to the hourly
safety-net persistence) to ensure manual changes are never lost. See
[CHANGELOG.md](CHANGELOG.md) - 2025-11-30 and 2026-09-04 entries.

### GPIO34 Emergency Shutdown
A low signal on GPIO34 warns that the supply voltage will be cut shortly
(~500ms). The shared `Esp32ShutdownMonitor` stops WiFi and calls
`ecu_common::ShutdownCoordinator::sample()` in a tight loop; once both battery
monitors save successfully, the ESP32 enters deep sleep. This is now the
primary persistence path — the periodic `maybe_persist()` safety net only runs
hourly. See
[SHUTDOWN_PLAN.md](SHUTDOWN_PLAN.md) for the full design.

### Efficiency Compensation
- Charge efficiency (current > 0): Accounts for charging losses
- Discharge efficiency (current < 0): Accounts for discharge losses
- Both default to 100%, configurable 0-100%
- Applied during integration in [AmpHourCalculator::integrate_current()](../all-ecu-workspace/boat.ecu-common/include/battery/ah_calculator.h)

### SensESP Connection Pattern
Chain SensESP components using `connect_to()`:
```cpp
sensor->connect_to(new Transform)->connect_to(new SKOutput);
```

### Custom Transform Classes
Extend `FloatTransform` or `ValueConsumer<float>` for custom logic. Override `set()` method to receive values, emit via `this->emit(value)` or update `this->output_`.
