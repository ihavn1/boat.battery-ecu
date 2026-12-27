# ESP32 Battery Monitor (SensESP-based) - SOLID Architecture

ESP32-based battery monitoring system for marine vessels, measuring voltage, current, power, temperature, and tracking amp-hours (Ah) for house (200Ah) and starter (110Ah) batteries. Integrates with Signal K server for marine data distribution with remote configuration via Signal K PUT requests.

The battery model, amp-hour calculator, monitor, sensor/storage interfaces,
NVS adapter, and SensESP telemetry/PUT pipeline are shared from
`../all-ecu-workspace/boat.ecu-common/include/battery`. This project retains
its house/starter definitions, INA226 instances, and battery-specific NVS
prefixes (`house` and `start`); its thin compatibility headers preserve
existing include names.

## Architecture Overview

This project follows **SOLID principles** for maintainability, testability, and extensibility:

### Domain Layer (Pure Business Logic)
- **Battery** (`../all-ecu-workspace/boat.ecu-common/include/battery/battery.h`) - Shared core battery domain model
- **AmpHourCalculator** (`../all-ecu-workspace/boat.ecu-common/include/battery/ah_calculator.h`) - Shared Ah integration logic
- **BatteryConfig** (`../all-ecu-workspace/boat.ecu-common/include/battery/battery_config.h`) - Shared battery configuration

### Orchestration Layer (Application Services)
- **BatteryMonitor** (`../all-ecu-workspace/boat.ecu-common/include/battery/battery_monitor.h`) - Shared sensor reading, integration, and persistence
- **TemperatureMonitor** (`include/temperature_monitor.h`) - Temperature sensor orchestration with calibration
- **ShutdownCoordinator** (`../all-ecu-workspace/boat.ecu-common/include/ecu_shutdown_coordinator.h`) - Debounces a GPIO34 low signal, persists both batteries, then requests deep sleep

### Infrastructure Layer (Interfaces & Implementations)
- **ISensor** (`../all-ecu-workspace/boat.ecu-common/include/battery/sensors/i_sensor.h`) - Shared sensor abstraction (voltage/current/power)
- **ITemperatureSensor** (`include/sensors/i_temperature_sensor.h`) - Temperature sensor abstraction
- **IStorageProvider** (`../all-ecu-workspace/boat.ecu-common/include/battery/storage/i_storage_provider.h`) - Shared persistence abstraction
- **INA226Sensor** (`../all-ecu-workspace/boat.ecu-common/include/battery/sensors/ina226_sensor.h`) - Shared INA226 adapter
- **NVSStorageProvider** (`../all-ecu-workspace/boat.ecu-common/include/battery/storage/nvs_storage_provider.h`) - Shared ESP32 NVS adapter
- **BatteryShutdownPersistence** (`include/battery_shutdown_persistence.h`) - Saves both battery monitors, attempting both saves before reporting failure
- **IClock / ISleepController** (`../all-ecu-workspace/boat.ecu-common/include/ecu_shutdown_interfaces.h`) - Shared shutdown clock and deep-sleep interfaces
- **Esp32ShutdownMonitor** (`../all-ecu-workspace/boat.ecu-common/include/esp32_shutdown_monitor.h`) - Shared ISR + FreeRTOS task watching GPIO34
- **ESP32 clock/sleep adapters** (`../all-ecu-workspace/boat.ecu-common/include/esp32_shutdown_adapters.h`) - Shared hardware implementations

### Factory Layer (Object Creation)
- **BatteryFactory** (`include/battery_factory.h`) - Creates Battery instances from configuration
- **SensorFactory** (`include/sensor_factory.h`) - Creates sensor instances (INA226, etc.)

## Hardware

- **MCU**: AZ-Delivery ESP32 Dev Kit C V4
- **Current/Voltage Sensors**: 2x INA226 (I2C addresses 0x40 house, 0x41 starter)
- **Temperature Sensors**: Dallas OneWire (GPIO 25)

## Key Dependencies

- SensESP 3.1.1 (Signal K integration)
- INA226 library 0.6.5
- OneWire 3.0.2
- Preferences 2.0.0 (NVS storage)

## Data Flow

```
INA226 Hardware → ISensor → BatteryMonitor → Battery (domain)
                                  ↓              ↓
                           IStorageProvider   AmpHourCalculator
                                  ↓              ↓
                                 NVS        SOC Calculation
                                              ↓
                                        Signal K Output
```

## Features

### Battery Monitoring
- ✅ Voltage, current, power measurement at 1Hz
- ✅ Amp-hour (Ah) integration with efficiency compensation
- ✅ State of Charge (SOC) calculation (sent to Signal K as 0-1 ratio)
- ✅ Battery health tracking (capacity degradation)
- ✅ Persistent state across reboots (NVS storage)
- ✅ Emergency persistence on power loss: a low signal on GPIO34 saves both
  batteries and enters deep sleep before the supply voltage is cut
- ✅ Hourly safety-net persistence (in addition to the GPIO34 path and
  immediate PUT-triggered saves)

### Remote Configuration (Signal K PUT)
- Set Ah value manually
- Configure charge/discharge efficiency (0-100%)
- Adjust current capacity (for battery degradation)
- All changes persist immediately to NVS

### Temperature Monitoring
- Dallas OneWire sensors with linear calibration
- Temperature range validation (normal/critically hot/cold)
- Per-battery temperature tracking

## Development

### Build & Deploy
```bash
# Build for ESP32
pio run -e az-delivery-devkit-v4

# Upload to device
pio run -e az-delivery-devkit-v4 --target upload

# Monitor serial output (115200 baud)
pio device monitor

# Clean build artifacts
pio run --target clean
```

### Testing
```bash
# Run all native tests (125 tests)
python -m platformio test -e native

# Run specific test suite
python -m platformio test -e native -f test_battery
```

### Test Coverage
- **Domain Layer**: Battery (23 tests), AmpHourCalculator (23 tests), BatteryConfig (11 tests)
- **Orchestration**: BatteryMonitor (9 tests), TemperatureMonitor (13 tests), ShutdownCoordinator (6 tests)
- **Infrastructure**: ISensor (10 tests), ITemperatureSensor (12 tests), IStorageProvider (15 tests)
- **Integration**: SOC calculation (11 tests), Signal K paths (26 tests), INA226 config (12 tests)
- **Native total**: 125 tests, 100% passing

## Signal K Integration

### Published Paths
- `electrical.batteries.house.voltage` - House battery voltage (V)
- `electrical.batteries.house.current` - House battery current (A, + out of battery, - into battery)
- `electrical.batteries.house.temperature` - House battery temperature (K)
- `electrical.batteries.house.capacity.nominal` - Nameplate energy capacity (J)
- `electrical.batteries.house.capacity.actual` - Current usable energy capacity (J)
- `electrical.batteries.house.capacity.remaining` - Remaining energy (J)
- `electrical.batteries.house.capacity.stateOfCharge` - House battery SOC (ratio 0-1)
- (Similar paths for `starter` battery)

Capacity values remain in the official Signal K unit, joules. The firmware
metadata identifies the equivalent amp-hour interpretation at the configured
12 V nominal voltage: `Ah = J / 43200`.

### Configuration Paths (PUT requests)
- `electrical.batteries.{house|starter}.capacity.remaining` - Set remaining energy (J)
- `electrical.batteries.{house|starter}.capacity.actual` - Set current usable energy capacity (J)
- `electrical.batteries.{house|starter}.capacity.nominal` - Set nameplate energy capacity (J)
- `electrical.batteries.{house|starter}.configuration.chargeEfficiency` - Custom charge efficiency (%)
- `electrical.batteries.{house|starter}.configuration.dischargeEfficiency` - Custom discharge efficiency (%)

All five parameters persist to NVS immediately when set via PUT.

See [NODE_RED_CONFIGURATION.md](NODE_RED_CONFIGURATION.md) for examples.

## Configuration

### Battery Parameters (main.cpp)
```cpp
static constexpr float HOUSE_BATTERY_CAPACITY_AH = 200.0f;
static constexpr float STARTER_BATTERY_CAPACITY_AH = 110.0f;
static constexpr unsigned int BATTERY_READ_INTERVAL_MS = 1000;
```

### Emergency Shutdown (main.cpp)
GPIO 34 is the shared, active-low power-fail shutdown input on all ECU projects.
It uses `INPUT` with no internal pull-up, an external voltage divider, and a
falling-edge interrupt.
```cpp
static constexpr uint8_t SHUTDOWN_PIN = 34;          // Active low, external voltage divider
static constexpr uint64_t SHUTDOWN_DEBOUNCE_MS = 0;  // Min. time SHUTDOWN_PIN must stay low
```
GPIO 34 uses plain `INPUT` (no internal pull-up) because the external voltage
divider defines both logic levels. The shutdown signal is active-low and
triggers on the falling edge.

### Sensor Configuration (sensor_factory.cpp)
- House battery: INA226 @ 0x40
- Starter battery: INA226 @ 0x41
- Shunt resistance: 0.0075Ω
- Current LSB: 0.250mA
- Averaging: 256 samples

### Temperature Sensors (main.cpp)
- GPIO pin: 25
- Read interval: 2000ms
- Linear calibration support via TemperatureMonitor

## SOLID Principles Applied

### Dependency Inversion
- All components depend on abstractions (ISensor, IStorageProvider, etc.)
- Hardware implementations are injected via factories
- Easy to mock for testing and swap implementations

### Single Responsibility
- Battery: Domain model (state + behavior)
- BatteryMonitor: Orchestration (coordinates infrastructure and domain)
- AmpHourCalculator: Pure calculation logic
- Each class has one reason to change

### Open/Closed
- Factory patterns allow adding new sensor types without modifying existing code
- New battery types can be added via BatteryFactory
- Extensible for INA219, INA3221, ACS712, etc.

### Liskov Substitution
- All ISensor implementations are interchangeable
- IStorageProvider can be swapped (NVS → EEPROM → File system)

### Interface Segregation
- Focused interfaces (ISensor, ITemperatureSensor, IStorageProvider)
- Clients only depend on methods they use

## Project Structure

```
include/
  battery.h                    # Compatibility include for shared Battery model
  battery_config.h             # Compatibility include for shared configuration
  battery_factory.h            # Battery creation factory
  battery_helper.h             # Compatibility include for shared SensESP setup
  battery_monitor.h            # Compatibility include for shared monitor
  temperature_monitor.h        # Temperature orchestration
  ah_calculator.h              # Compatibility include for shared Ah calculator
  shutdown_interfaces.h        # Compatibility aliases to shared interfaces
  battery_shutdown_persistence.h # Dual-battery persistence adapter
  shutdown_helper.h            # Shutdown wiring declaration
  sensors/
    i_sensor.h                 # Compatibility include for shared sensor interface
    i_temperature_sensor.h     # Temperature sensor interface
    ina226_sensor.h            # Compatibility include for shared INA226 adapter
  storage/
    i_storage_provider.h       # Compatibility include for shared storage interface
    nvs_storage_provider.h     # Compatibility include for shared NVS adapter
  sensor_factory.h             # Sensor creation factory

src/
  main.cpp                     # Application entry point
  sensor_factory.cpp           # Factory static members
  onewire_helper.cpp           # Temperature sensor setup
  shutdown_helper.cpp          # Wires shared coordinator, monitor, and adapters

test/
  test_battery/                # Battery domain tests (23)
  test_battery_monitor/        # BatteryMonitor tests (9)
  test_temperature_monitor/    # TemperatureMonitor tests (13)
  test_calculator/             # AmpHourCalculator tests (23)
  test_sensor_interface/       # ISensor tests (10)
  test_storage_interface/      # IStorageProvider tests (15)
  test_shutdown_coordinator/   # Shared coordinator + dual-save adapter tests (7)
  (... 125 native tests)
```

The implementations behind the compatibility headers and the generic
`setupBatterySensor()` pipeline are in
`../all-ecu-workspace/boat.ecu-common`.

## Contributing

When adding features:
1. Write tests first (TDD)
2. Follow SOLID principles
3. Use factories for object creation
4. Keep domain logic pure (no framework dependencies)
5. Document Signal K paths in NODE_RED_CONFIGURATION.md

## Documentation

- [CHANGELOG.md](CHANGELOG.md) - Version history and changes
- [NODE_RED_CONFIGURATION.md](NODE_RED_CONFIGURATION.md) - Signal K PUT request examples
- [MANUAL_TEST_PROCEDURES.md](MANUAL_TEST_PROCEDURES.md) - Manual test procedures
- [.github/copilot-instructions.md](.github/copilot-instructions.md) - AI assistant context

## License

MIT
