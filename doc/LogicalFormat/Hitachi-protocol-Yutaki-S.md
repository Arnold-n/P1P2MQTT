## Hitachi Yutaki S (split air-to-water heat pump), H-link protocol

#### System

| | |
|---|---|
| Heat pump | Hitachi Yutaki S, split air-to-water |
| Outdoor unit | RAS-4WHNPE (R410A, 3N~ 400 V, manufactured 2022) |
| Cloud gateway | Hitachi Hi-Kumo (Overkiz), used as reference for the values below |
| Firmware | P1P2Monitor v0.9.53 (Hitachi), P1P2MQTT-bridge, `HITACHI_MODEL 1` |

This system uses packets with source address `0x19`, `0x23`, `0x29` and `0x49`. It does **not** use the `21/41/89` packets that are seen on ducted units and on the Yutaki S Combi. Other Yutaki S models may differ. If you have one, please compare before trusting the values.

#### Packet format

```
[src] 00 [length] [payload ...] [XOR]
```

- `length` is the total number of bytes, including the XOR byte.
- XOR is calculated over all bytes except the first one and the XOR byte itself.
- In the tables below "payload" is the `payloadIndex` used in the source code, so payload 0 is the 4th byte of the packet.
- `19 00 09`, `29 00 09`, `49 00 09` are short packets without measurements (poll/acknowledge).

#### `19 00 xx`: register list

These packets do not have fixed byte positions. They contain (register, value) pairs, and normally only for registers that changed:

```
19 00 LL 01 01 01 00 (reg val) (reg val) ... XOR
19 00 1C 01 01 01 00 FF v00 v01 v02 ... v12 XOR      full dump, registers 0x00 - 0x12
```

Example: `19 00 0A 01 01 01 00 05 2A 24` means register `05` = `0x2A` = 42 °C, and `24` is the XOR byte.

| Register | Name | Unit |
|---|---|---|
| 0x05 | Tgas, gas pipe temperature | °C |
| 0x07 | Tliq, liquid pipe temperature | °C |
| other | not identified | |

Earlier versions decoded fixed positions of the `19 00 0A` packet only: payload 5 as Tgas (in reality the value of whichever register changed) and payload 6 as Tliq (in reality the XOR byte).

#### `23 00 1C`: outdoor unit

| Payload | Name | Unit |
|---|---|---|
| 6 | Ta, outdoor temperature | °C, signed |
| 8 | Te, evaporator gas temperature | °C, signed |
| 10 | Td, discharge gas temperature | °C |
| 12 | Pd, discharge pressure | 0.1 MPa (= bar) |
| 14 | Freq, inverter frequency (0 = compressor off) | Hz |
| 15 | Curr, compressor current | A |
| 16 | Evo, outdoor expansion valve | % |

#### `49 00 23`: settings

| Payload | Name | Unit |
|---|---|---|
| 8 | Tset, fixed water setpoint. Bit 7 is set for a short time when a change is requested | °C |

#### `49 00 30`: indoor unit

| Payload | Name | Unit |
|---|---|---|
| 5, bit 6 | Defrost active | |
| 6 | Water pump running (not 0) | |
| 7 | Twi, water inlet temperature | °C |
| 8 | Two, water outlet temperature | °C |
| 11 | TwoHP, heat pump water outlet temperature | °C |
| 16 | TaAv, average outdoor temperature | °C, signed |
| 18 | Water flow | 0.1 m³/h |
| 19 | Tset_Effective, water setpoint in use, after weather compensation (OTC) | °C |
| 20 | Evi, indoor expansion valve | % |
| 22, bit 1 | Thermo-on | |
| 30 | HPWP, water pump speed | % |

#### Validation against the Hi-Kumo cloud (Overkiz)

The same heat pump is connected to the Hi-Kumo cloud. Its Overkiz values were recorded in Home Assistant next to the bus packets, and compared over periods of 1 to 4 days. The cloud is polled and lags behind the bus, which explains most of the remaining differences for fast changing values.

| Value | Mean absolute difference |
|---|---|
| Two / Twi / TwoHP | 0.2 / 0.1 / 0.3 °C |
| Ta / TaAv | 0.1 / 0.01 °C |
| Te / Td | 0.4 / 1 °C |
| Tgas | 0.3 °C (4.5 °C with the old decoding) |
| Tliq | 0.1 °C (13 °C with the old decoding) |
| Tset_Effective | 0.01 °C |
| Flow | 0.1 m³/h |
| Freq / Curr | 1.9 Hz / 0.15 A |
| Evi / Evo / HPWP | 0.2 / 0.6 / 0.2 % |
| Compressor, water pump, thermo-on | same state about 99 % of the time |
| Defrost | all 24 defrosts reported by the cloud in 4 days were seen on the bus |

Pd could not be compared, because the cloud does not provide it for this unit.

#### Not found on the bus (yet)

Points of the weather compensation curve, water pressure, ECO offset, and alarm code (no alarm occurred during the recordings).

#### Home Assistant dashboard

An example view that uses only P1P2MQTT entities and built-in cards is available in [Hitachi-Yutaki-S.yaml](../dashboards/Hitachi-Yutaki-S.yaml).

![Home Assistant dashboard for Hitachi Yutaki S](../images/home-assistant-hitachi-yutaki-s.png)
