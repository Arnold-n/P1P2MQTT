# Hisense VRF

Build the matching firmware for both parts of the P1P2MQTT bridge with
PlatformIO. This profile targets the 8 MHz ATmega328P and ESP8266.

```sh
pio run -d examples/P1P2Monitor -e Hisense-VRF
pio run -d examples/P1P2MQTT-bridge -e Hisense-VRF
```

The AVR build produces `firmware.hex` and the ESP8266 build produces
`firmware.bin` under the corresponding `.pio/build/Hisense-VRF/` directory.
See [bridge setup](../examples/P1P2MQTT-bridge/README.md) for programming and MQTT
configuration.

## Supported installation

The current address map covers indoor units `01:02` through `01:07` and outdoor
unit `01:00`. The bridge transmits from `F7:A0`. Use a single bridge on the bus
with that source address. The monitor refuses further writes if it detects
another sender using the same address.

The original control sequence was tested on a Hi-Smart H installation with an
AVW-54HJFH outdoor unit and HYJM-S01H central controller. Other models and
address layouts need verification.

## MQTT

Home Assistant discovers six Climate entities and outdoor diagnostic sensors.
Indoor units use address based display names that can be customized in Home
Assistant. Discovery IDs and MQTT topics use the existing `hisense` prefix.

Publish a non-retained payload to `hisense/<chip-id>/<address>/set/<field>`
where the address is written without a colon, for example `0103`.

| Field | Payload |
| --- | --- |
| `temperature` | `17` to `23` °C in whole degrees |
| `mode` | `off`, `heat`, `cool`, `dry`, `fan_only` |
| `fan` | `low`, `medium`, `high` |
| `power` | `ON`, `OFF` |

The bridge publishes the reported unit state on `.../<address>/state`.
The monitor uses two `29/B3` requests for a write, then reads the unit state
with `29/B0` and a matching `49/BF` report. The monitor runs one transaction
at a time. While it verifies the state after a write, it can hold one further
command for the same unit.
