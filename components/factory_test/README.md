# Factory test

Calibrates the power monitor against the factory jig's reference load.
The button only switches the relay outside ARMED and MEASURE.

## Normal LEDs

OFF releases Improv and hands the LEDs and button back to their own automations.
Each LED keeps its last state until its next event.

| LED  | Normal behaviour |
|------|------------------|
| Blue | On while Wi-Fi is connected, off otherwise. During Improv setup: on while awaiting a button press, 500 ms flash once authorised, 100 ms flash while provisioning. |
| Red  | Follows the relay. |
