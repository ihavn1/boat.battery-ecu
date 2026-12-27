# GPIO34 shutdown i boat.battery-ecu

Battery bruger den fælles shutdown-implementering i `boat.ecu-common`:

- `ecu_common::ShutdownCoordinator` håndterer debounce, persistence-resultat
  og dyb søvn.
- `Esp32ShutdownMonitor` håndterer GPIO34 (FALLING), FreeRTOS-task og WiFi-stop.
- Fælles ESP32-adapters leverer clock og deep sleep.
- `BatteryShutdownPersistence` er lokal, fordi den skal forsøge at gemme både
  house- og starterbatteriet, også hvis det første save fejler.
- Eksisterende periodisk og PUT-baseret lagring er uændret.

GPIO34 er aktiv-lav, konfigureret som `INPUT` uden intern pull-up og drevet af
en ekstern spændingsdeler. Debounce er fortsat 0 ms.

Verifikation:

- `python -m platformio test -e native` → 125/125 tests bestået.
- `python -m platformio test -e native` i `boat.ecu-common` → 3/3 common-tests bestået.
- `platformio run -e az-delivery-devkit-v4` → firmware build lykkedes.
