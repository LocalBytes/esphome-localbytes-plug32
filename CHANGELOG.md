## Unreleased

### Added
- Temperature Overheat Protection: 
  - If the plugs temperature exceeds the Temperature Overheat Limit, the relay turns off.
  - The relay can't be turned back on until the temperature has stayed below the limit for 60 seconds.
- Development tooling:
  - Added `pyproject.toml` to pin ESPHome and yamllint.
  - Added justfile for `lint`, `build`, `run`, `logs` and `clean` recipes.
  - Added script to check order of keys, for consistency

### Changed
- Temperature readings now collected every 10 seconds (was 30), averaging 3 samples per reading.
- Split configuration into separate YAML files.

## [0.2.0](https://github.com/LocalBytes/esphome-localbytes-plug32/compare/v0.1.1...v0.2.0) (2026-12-04)

### Added
- Factory Reset / Resets Required: Ensure factory reset will trigger on 7 cycles.
- Power On State: Users can now change the plug's default power state, without recompiling.
- Button Control: Optionally allow the toggling of the relay when the button is pressed.
  Previously, pressing the button would always cause a toggle, this allows you to disable that behaviour.

### Changed
- Patched `hlw8032` component now starts from ESPHome's `dev` branch, bringing in upstream frame parser fix (a 0x5A byte in the data no longer restarts a frame), its 50 mA current floor and its power factor clamp.
  - Current, apparent power and power factor are only published when the chip refreshes its current register (about every 2 s).
    The power register refreshes far more often, so pairing it with an older current reading gave power factors of 1.5 to 2.7 when a load switched or changed.
  - A power overflow in the state register is read from its own bit, as the datasheet describes, so other state values no longer zero a valid power reading.
  - A state register overflow logs a one-line warning once per run, with the details at debug whenever the register changes, and a `Cleared:` line when it ends.
- Voltage Divider is limited to 1.5 to 2.5 (was 1.0 to 4.0).
- Web page groups now match Home Assistant's device page (Sensor and Control, Configuration, Diagnostic), using each entity's category instead of custom groups.

### Removed
- `hlw8032` options `power_factor_tolerance` and `min_current`. Replaced by upstream clamp and 50 mA floor.

## [0.1.1](https://github.com/LocalBytes/esphome-localbytes-plug32/compare/v0.1.0...v0.1.1) (2026-11-25)

### Added
- Patched `hlw8032` component.
  - Adds power_factor_tolerance (default 5%): Adds a tolerance for rounding power factors above one.  
    PF>1 on the chip is often the result of either noise, or a desync.
    As the HLW has free-running channels, the frame is not an atomic snapshot, and a pure resistive load may show above 1 for a few frames.  
  - Adds min_current (default 50 mA): Current is only reported when power / voltage exceeds it.
    This is similar to the cse7766 component, so the noise floor isn't published as a current with no load.
  
### Removed
- Patched `cse7766` component.
  - Production plug better with the default hlw8032.

- Patched `wifi` component.
  - Calibration did not trigger, removed for now to revisit later.

## [0.1.0](https://github.com/LocalBytes/esphome-localbytes-plug32/releases/tag/v0.1.0) (2026-09-15)
 
Initial Public Release.

### Added:
- Custom `cse7766` component
  - Despite the plug using the `hlw8032` IC, the cse7766's methodology was easier to adjust to add multipliers.
  - Added voltage, current and power multipliers, editable at runtime.
  - Can be used to calibrate the readings against a meter you trust.

- Custom `wifi` component
  - Added an `on_scan_complete` automation that runs when a Wi-Fi scan finishes.
  - Allows the plug to use the result to trigger automatic calibration, by adjusting the multipliers