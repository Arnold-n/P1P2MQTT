/* P1P2_Hitachi_model_1_2.h
 *
 * Copyright (c) 2019-2024 Arnold Niessen, arnold.niessen-at-gmail-dot-com - licensed under CC BY-NC-ND 4.0 with exceptions (see LICENSE.md)
 *
 * handles Hitachi packets for model 1 and 2
 *
 * version history
 * 20250505 v0.9.57 extract existing code from P1P2_ParameterConversion.h
 *
 */

byte src;
switch (packetSrc) {
  case 0x21 : src = 2; break; // indoor unit info
  case 0x89 : src = 8; break; // IU and OU system info
  case 0x8A : src = 7; break; // ?
  case 0x41 : src = 4; break; // sender is Hitachi remote control or Airzone
  case 0x00 : src = 0; break; // pseudopacket, ATmega
  case 0x40 : src = 1; break; // pseudopacket, ESP
  case 0x79 : src = 5; break; // HiBox AHP-SMB-01 or ATW-TAG-02 ?
  case 0xFF : src = 6; break; // HiBox AHP-SMB-01 or ATW-TAG-02 ?
  default   : src = 9; break;
}
SRC(src); // set char in mqtt_key prefix

// For Hitachi ducted Unit. Interface is connected on the H-Link bus of the Indoor Unit <<==>> remote control.
// An Airzone system is also connected to the bus
// IU : RPI 4.0 FSN4E (Ducted Unit)
// OU : RAS 4 HVCNC1E (Micro DRV IVX confort)
// Remote control : PC-ARFP1E
// year of fabrication : 2017
// Airzone system easyzone with Hitachi RPI interface generation 2 (to be checked)
//
// ============================================================================
// H-Link protocol as observed on a Hitachi Yutaki S-Combi (monobloc, DHW tank).
// Cross-decode cross-checked against forumconstruire.com topic 409341 (Yutaki S Combi)

//
// IU, OU and the wired remote all sit on a single H-link bus (terminals 1-2) and the
// bridge passively sees all traffic in both directions:
//   src 0x21 = remote polls (F1..F5, they carry the setpoints entered on the remote),
//   src 0x89 = IU answers (E1..E5), src 0x41 = another device on the bus (payload[1]=0x02) mirroring E1.
//
// Frame format (differs from model 3: no length byte, no long IDs):
//   [src][dst][type][payload...][xor]
//   dst  : 0x00 data, 0x1F discovery, 0x06 ack (ack packets are just "xx 06", no checksum)
//   type : 0x29 data poll/answer, 0x17 short IU info, 0x0A query
//   payload[0..2] : 01 <rc id> 01 (rc id 0x00 = main remote), payload[3] : 0xFF, payload[4] : sub-type
//   xor  : XOR of all bytes except the first one
//
// Bus cycle (~9 s period):
//   21 00 29 01 00 01 FF F1..F5 <37B payload> <xor>   remote polls, one per sub-type F1..F5
//   89 00 29 01 01 01 00 E1..E5 <37B payload> <xor>   IU answers, one per sub-type E1..E5
//   41 00 29 01 02 01 FF E1  <37B payload> <xor>      2nd device mirrors the remote
//   89 00 17 01 01 01 00 E1  <19B payload> <xor>      IU short info
//
// Setpoints (sent by the remote in its F-polls, echoed by 41-E1 and IU 89-17) - read-only monitoring:
//   21 00 29 .. F2 p6  : DHW setpoint (raw deg C) -> 89-17 p10 (DHWTempSetpoint)
//   21 00 29 .. F3 p10 : Zone2Setpoint, zone 2 ROOM setpoint (raw deg C) -> 41-E1 p15
//   21 00 29 .. F2 p16 : packed ECO offset temps: high nibble = circuit 1, low nibble = circuit 2 (0x33 = 3/3)
//   21 00 29 .. F5 p5  : DHW demand mode: bit5 = ECO (0x01 standard / 0x21 ECO); no IU-side mirror seen
//   41 00 29 .. E1 p8  : status bits: bit4 = circuit 1 run (0x37 on / 0x27 off), bit5 = circuit 2 run (0x37 on / 0x17 off),
//                        bit2 = DHW tank run (0x37 on / 0x33 off), bit0 = circuit 1 comfort (0 = ECO), bit1 = circuit 2 comfort (0 = ECO)
//   21 00 29 .. F1 p19 / F3 p31 : circuit water flow temps - do not match the remote display; not decoded
//
// IU-reported values (src 0x89):
//   89 00 17 E1 p6  : circuit 1 water temp; 89-17 E1 p8 : circuit 2 water temp; 89-17 E1 p10 : DHWTempSetpoint (reported by the HP)
//   89 00 17 E1 p5  : status byte, bit7 = DHW boost (0x6C off / 0xEC on)
//   89 00 17 E1 p13 : status byte, bit5 = defrost (0x0E in normal operation, 0x2E while defrosting)
//   89 00 29 E2 p5  : status = 0x40 + operation state:
//                     0x44=Heat Demand-OFF (off), 0x45=Heat Thermo-OFF (standby), 0x46=Heat Thermo-ON (heating), 0x48=DHW-ON (DHW heating)
//   89 00 29 E2 p6/p7 : indoor/outdoor expansion valve %; p8 : compressor freq Hz; p9 : stop cause (0=running, 1=thermo-off); p10 : current x0.1 A
//   89 00 29 E2 p13 : circuit 2 mixing valve position % (echoed at 41-E1 p37)
//   89 00 29 E2 p14/p15 : water inlet/outlet temp; p18 : DWHTankLowerTemp (capteur inferieur); p20..p26 : OU/heat-exchanger/gas/liquid/outdoor/discharge/evaporator temps; p29/p31 : circuit 1 target water temp
//   89 00 29 E2 p27 : WATER PRESSURE x0.02 bar
//   89 00 29 E3 p7  : WaterFlow = HPWF, raw/50 = m3/h (0x00 when stopped); published as m3/h for HA
//   89 00 29 E3 p8  : water pump speed %
//   89 00 29 E3 p10 : rolling consumed-energy counter kWh (unwrapped to a cumulative total; ~1/COP the rate of p11 (produced/consumed))
//   89 00 29 E3 p11 : rolling produced-energy counter kWh (unwrapped to a cumulative total
//   89 00 29 E3 p23 : Zone2RoomTemp, zone 2 room temp raw deg C (also at 21-F3 p14 / 41-E1 p19)
//   89 00 29 E3 p26 : DWHTankUpperTemp (capteur superieur, S Combi only); p29 : duplicate of E2 p15 water outlet temp (not circuit 1); p32 : mirrors circuit 1 water temp
//   89 00 29 E3 p28 : GasPressure, live gas pressure, raw byte = bar = 0.1 MPa, published in MPa (E2 p28 holds the last running value, not published)
// ============================================================================
//

HACONFIG;
switch (packetSrc) {
  // 0x89 : sender is certainly the indoor unit providing data from the system
  //        including data from the outdoor unit
  case 0x89: switch (packetType) {
    case 0x29: switch (payload[4])  { // payload[4] can be 0xE1..0xE5, currently decode only 0xE2
      case 0xE2:
# if HITACHI_MODEL == 1
        switch (payloadIndex) {
          case  5:                               CAT_MEASUREMENT;              CHECK(1); KEY("Status"); // = 0x40 + operation state
                if (pubHa) { HADEVICE_ENUM; HAECOMODE; HADEVICE_SELECT_OPTIONS("\"off\",\"cool demand-off\",\"cool thermo-off\",\"cool thermo-on\",\"heat demand-off\",\"heat thermo-off\",\"heat thermo-on\",\"dhw-off\",\"dhw-on\",\"swp-off\",\"swp-on\",\"alarm\",\"unknown\"", "'0':'unknown','64':'off','65':'cool demand-off','66':'cool thermo-off','67':'cool thermo-on','68':'heat demand-off','69':'heat thermo-off','70':'heat thermo-on','71':'dhw-off','72':'dhw-on','73':'swp-off','74':'swp-on','75':'alarm'"); PUB_CONFIG; } // 0x44=heat demand-off, 0x45=heat thermo-off, 0x46=heat thermo-on, 0x48=dhw-on
                                                    CHECK_ENTITY;                                                                 VALUE_u8;
          case  6:                               CAT_MEASUREMENT;              HAPERCENT;                                   KEY1_PUB_CONFIG_CHECK_ENTITY("OUExpansionValve");                          VALUE_u8;
          case  7:                               CAT_MEASUREMENT;              HAPERCENT;                                   KEY1_PUB_CONFIG_CHECK_ENTITY("IUExpansionValve");                          VALUE_u8;
          case  8:                               CAT_MEASUREMENT;              HAFREQ;                                      KEY1_PUB_CONFIG_CHECK_ENTITY("TargetCompressorFrequency");                 VALUE_u8;
          case  9:                               CAT_MEASUREMENT;              CHECK(1); KEY("StopCause"); // stop cause: 0 while running, 1 on thermo-off stop
                if (pubHa) { HADEVICE_ENUM; HAECOMODE; topicCharSpecific('P'); HACONFIGMESSAGE_ADD("\"val_tpl\":\"{%% set modes={'0':'none','1':'thermo-off'} %%}{{ modes[value] if (value) in modes.keys() else 'unknown' }}\",\"options\":[\"none\",\"thermo-off\",\"unknown\"],"); PUB_CONFIG; }
                                                    CHECK_ENTITY;                                                                 VALUE_u8;
          case 10:                               CAT_MEASUREMENT;              HACURRENT;                                   KEY1_PUB_CONFIG_CHECK_ENTITY("HeatpumpIntensity");                         VALUE_u8; // forum: courant absorbé (x0.1 A)
          case 13:                               CAT_MEASUREMENT;              HAPERCENT;                                   KEY1_PUB_CONFIG_CHECK_ENTITY("Circuit2MixingValve");                        VALUE_u8; // mixing valve position % (circuit 2 only); echoed at 41-E1 p37
          case 14:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("IUAirInletTemperature");                     VALUE_s8; // S-Combi: p14 = temp entree eau
          case 15:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("IUAirOutletTemperature");                    VALUE_s8; // S-Combi: p15 = temp sortie eau
          case 18:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("DWHTankLowerTemp");                          VALUE_s8; // Yutaki S-Combi: 0x35=53C capteur inferieur (TDHW)
          case 20:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("OUHeatExchangerTemperatureOutput");          VALUE_s8;
          case 21:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("IUGasPipeTemperature");                      VALUE_s8;
          case 22:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("IULiquidPipeTemperature");                   VALUE_s8;
          case 23:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("OutdoorAirTemperature");                     VALUE_s8;
          case 24:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("TempQ");                                     VALUE_s8;
          case 25:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("CompressorTemperature");                     VALUE_s8;
          case 26:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("TemperatureEvaporator");                     VALUE_s8;
          case 27:                               CAT_MEASUREMENT;              HAPRESSURE;     PRECISION(2);                KEY1_PUB_CONFIG_CHECK_ENTITY("WaterPressure");                             VALUE_F_L(payload[27] * 0.02f, 2); // p27 x0.02 bar
          case 28: return 0; // E2 p28 = stale running value; live gas pressure is E3 p28 - do not publish here
          case 29:                               CAT_SETTING;                  HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("TemperatureSetting");                        VALUE_s8;
          default  : UNKNOWN_BYTE;
        }
# elif HITACHI_MODEL == 2
        switch (payloadIndex) {
          case  7:                               CAT_MEASUREMENT;              HAPERCENT;                                   KEY1_PUB_CONFIG_CHECK_ENTITY("InsideRegulatorOpening");         VALUE_u8;
          case  8:                               CAT_MEASUREMENT;              HAPERCENT;                                   KEY1_PUB_CONFIG_CHECK_ENTITY("OutsideRegulatorOpening");        VALUE_u8;
          case  9:                               CAT_MEASUREMENT;              HAFREQ;                                      KEY1_PUB_CONFIG_CHECK_ENTITY("CompressorFrequency");            VALUE_u8;
          case 11:                               CAT_MEASUREMENT;              HACURRENT;                                   KEY1_PUB_CONFIG_CHECK_ENTITY("HeatpumpIntensity");              VALUE_u8;
          case 15:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("WaterINTemperature");             VALUE_s8;
          case 16:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("WaterOUTTemperature");            VALUE_s8;
          case 21:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("ExchangerOutputTemperature");     VALUE_s8;
          case 22:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("GasTemperature");                 VALUE_s8;
          case 23:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("LiquidTemperature");              VALUE_s8;
          case 24:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("ExternalSensorTemperature");      VALUE_s8;
          case 26:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("CompressorDischargeTemperature"); VALUE_s8;
          case 27:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("EvaporatorTemperature");          VALUE_s8;
          default  : UNKNOWN_BYTE;
        }
# else /* HITACHI_MODEL */
        UNKNOWN_BYTE; // unknown hitachiModel
# endif /* HITACHI_MODEL */
      case 0xE3: // Yutaki S-Combi: p26 = tank upper sensor; p29 = duplicate of E2 p15 (water outlet temp) - NOT circuit 1 water temp
                // p7 = HPWF water flow x50 m3/h (0x00 when stopped) - NOT the static pressure (true WPress is E2 p27)
                // p8 = water pump speed %
                // p10 = rolling consumed-energy counter kWh (0-255 mod 256), ~1/COP the rate of p11 (produced/consumed); unwrapped to a persistent cumulative total
                // p11 = rolling produced-energy counter kWh (0-255 mod 256); unwrapped to a persistent cumulative total for HA
                // p32 = mirrors the circuit 1 water temp carried by 89-17 E1 p6
                switch (payloadIndex) {
          case  7:                               CAT_MEASUREMENT;              HAFLOW_M3H; PRECISION(2);                    KEY1_PUB_CONFIG_CHECK_ENTITY("WaterFlow");                                 VALUE_F_L(payload[7] * 0.02f, 2); // HPWF m3/h = raw/50, published in m3/h (Daikin Flow stays L/min)
          case  8:                               CAT_MEASUREMENT;              HAPERCENT;                                   KEY1_PUB_CONFIG_CHECK_ENTITY("WaterPumpSpeed");                             VALUE_u8; // water pump speed % (S Combi only)
          case 10: { static HitachiEnergyCounterState stConsumed = {0, false, 0, 0xFFFFFFFF}; return hitachiEnergyCounter("EnergyConsumed", payload[10], packetSrc, packetDst, packetType, payloadIndex, payload, EE.hitachiEnergyConsumedKwh, stConsumed); } // rolling consumed-energy counter kWh, ~1/COP the rate of p11 (produced/consumed)
          case 11: { static HitachiEnergyCounterState stProduced = {0, false, 0, 0xFFFFFFFF}; return hitachiEnergyCounter("EnergyProduced", payload[11], packetSrc, packetDst, packetType, payloadIndex, payload, EE.hitachiEnergyProducedKwh, stProduced); } // = produced heat (LCD "Capacity Total")
          case 23:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("Zone2RoomTemp");                            VALUE_s8; // zone 2 room temp, raw deg C (also at 21-F3 p14 / 41-E1 p19)
          case 24: return 0; // E3 p24 = setpoint-change flag, not published
          case 26:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("DWHTankUpperTemp");                          VALUE_s8; // TopDHW
          case 28:                               CAT_MEASUREMENT;              HAPRESSURE_MPA;  PRECISION(1);                KEY1_PUB_CONFIG_CHECK_ENTITY("GasPressure");                               VALUE_u8div10; // p28 = live gas pressure, raw byte = bar = 0.1 MPa
          case 29: return 0; // E3 p29 == E2 p15 (water outlet temp); do not publish as Circuit1WaterTemp
          default: UNKNOWN_BYTE;
        }
      case 0xE1: return 0; // 89 00 29 E1 shares pti 0x15 with 89 00 17 E1 (decoded: Circuit2WaterTemp/DHWTempSetpoint); do not mark it seen
      default: UNKNOWN_BYTE; // unknown payload[4]
    }
    // type 1 of message has length 0x2D, the most interesting (jetblack system)
    case 0x2D:
                                                CAT_MEASUREMENT;
                switch (payloadIndex) {
/*
      case 0x06 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--06");                          VALUE_s8; // useless
*/
      case 0x07:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("IUAirInletTemperature");                     VALUE_s8;
      case 0x08:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("IUAirOutletTemperature");                    VALUE_s8;
      case 0x09:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("IULiquidPipeTemperature");                   VALUE_s8;
      case 0x0A:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("IURemoteSensorAirTemperature");              VALUE_s8;
      case 0x0B:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("OutdoorAirTemperature");                     VALUE_s8;
      case 0x0C:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("IUGasPipeTemperature");                      VALUE_s8;
      case 0x0D:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("OUHeatExchangerTemperature1");               VALUE_s8;
      case 0x0E:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("OUHeatExchangerTemperature2");               VALUE_s8;
      case 0x0F:                               CAT_TEMP;                     HATEMP0;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("CompressorTemperature");                     VALUE_s8;
      case 0x10:                               CAT_MEASUREMENT;                                                           KEY1_PUB_CONFIG_CHECK_ENTITY("HighPressure");                              VALUE_u8;
      case 0x11:                               CAT_MEASUREMENT;                                                           KEY1_PUB_CONFIG_CHECK_ENTITY("LowPressure_x10");                           VALUE_u8;
      case 0x12:                               CAT_MEASUREMENT;              HAFREQ;                                      KEY1_PUB_CONFIG_CHECK_ENTITY("TargetCompressorFrequency");                 VALUE_u8;
      case 0x13:                               CAT_MEASUREMENT;              HAFREQ;                                      KEY1_PUB_CONFIG_CHECK_ENTITY("CompressorFrequency");                       VALUE_u8;
      case 0x14:                               CAT_MEASUREMENT;              HAPERCENT;                                   KEY1_PUB_CONFIG_CHECK_ENTITY("IUExpansionValve");                          VALUE_u8;
      case 0x15:                               CAT_MEASUREMENT;              HAPERCENT;                                   KEY1_PUB_CONFIG_CHECK_ENTITY("OUExpansionValve");                          VALUE_u8;
/*
      case 0x16:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--16");                          VALUE_u8; // useless
      case 0x17:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--17");                          VALUE_u8; // useless
*/
      case 0x18:                               CAT_MEASUREMENT;              HACURRENT;                                   KEY1_PUB_CONFIG_CHECK_ENTITY("CompressorCurrent");                         VALUE_u8; // ?
/*
      case 0x19:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--19");                          VALUE_u8; // useless
      case 0x1A:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--1A");                          VALUE_u8; // useless
      case 0x1B:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--1B");                          VALUE_u8; // useless
      case 0x1C:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--1C");                          VALUE_u8; // useless
      case 0x1D:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--1D");                          VALUE_u8; // useless
      case 0x1E:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--1E");                          VALUE_u8; // useless
      case 0x1F:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--1F");                          VALUE_u8; // useless
      case 0x20:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--20");                          VALUE_u8; // useless
*/
      case 0x21: switch (bitNr) {
        case 8: bcnt = 9; BITBASIS;
        case 0:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-21-0");
        case 1:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-21-1-OUnitOn");
        case 2:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-21-2");
        case 3:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-21-3-CompressorOn");
        case 4:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-21-4");
        case 5:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-21-5");
        case 6:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-21-6");
        case 7:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-21-7-OUStarting");
        default: UNKNOWN_BIT;
      }
      case 0x22: switch (bitNr) {
        case 8: bcnt = 1; BITBASIS;
        case 0:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-22-0");
        case 1:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-22-1");
        case 2:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-22-2");
        case 3:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-22-3");
        case 4:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-22-4");
        case 5:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-22-5");
        case 6:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-22-6");
        case 7:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("892D-22-7");
        default: UNKNOWN_BIT;
      }
      case 0x23 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--23");                          VALUE_u8; // useless
      case 0x24 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--24");                          VALUE_u8; // useless
      case 0x25 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--25");                          VALUE_u8; // useless
      case 0x26 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--26");                          VALUE_u8; // useless
      case 0x27 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--27");                          VALUE_u8; // useless
      case 0x28 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-892D--28");                          VALUE_u8; // useless
      default  : UNKNOWN_BYTE;
    }
    case 0x17: switch (payload[4]) { // Yutaki S-Combi: 89 00 17 .. E1 carries circuit 1 water temp at p6, circuit 2 water temp at p8, DHWTempSetpoint at p10
      case 0xE1:
                switch (payloadIndex) {
        case  5:                               CAT_MEASUREMENT;              switch (bitNr) { // status byte: bit7 = DHW boost (0x6C off / 0xEC on)
          case 8: bcnt = 14; BITBASIS;
          case 7:                                                                                                         KEYBIT_PUB_CONFIG_PUB_ENTITY("DHWBoost");
          default: UNKNOWN_BIT;
        }
        case  6:                               CAT_TEMP;                     HATEMP0;                                       KEY1_PUB_CONFIG_CHECK_ENTITY("Circuit1WaterTemp");                         VALUE_s8; // E3 p32 mirrors it, E3 p29 is the outlet temp
        case  8:                               CAT_TEMP;                     HATEMP0;                                       KEY1_PUB_CONFIG_CHECK_ENTITY("Circuit2WaterTemp");                         VALUE_s8;
        case 10:                               CAT_TEMP;                     HATEMP0;                                       KEY1_PUB_CONFIG_CHECK_ENTITY("DHWTempSetpoint");                           VALUE_s8; // DHW temp reported by the HP itself (src 0x89 = IU); follows the remote DHW setpoint (21-F2 p6)
        case 13:                               CAT_MEASUREMENT;              switch (bitNr) { // status byte: 0x0E in normal operation, 0x2E while defrosting
          case 8: bcnt = 12; BITBASIS;
          case 5:                                                                                                         KEYBIT_PUB_CONFIG_PUB_ENTITY("Defrosting");
          default: UNKNOWN_BIT;
        }
        default: UNKNOWN_BYTE;
      }
      default: UNKNOWN_BYTE;
    }
  case 0x27: // type 2 of message
                                                CAT_MEASUREMENT;
                switch (payloadIndex) {
/*
      case 0x06 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--06");                          VALUE_u8; // useless
*/
      case 0x07: // 8 bit byte : 65 HEAT, 64 HEAT STOP, 33 VENTIL, 67 DEFROST
                  switch (bitNr) {
        case 8: bcnt = 2; BITBASIS;
        case 0:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-07-0-OUnitOn");
        case 1:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-07-1-DEFROST");
        case 2:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-07-2");
        case 3:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-07-3");
        case 4:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-07-4");
        case 5:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-07-5-VentilMode");
        case 6:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-07-6-HeatMode");
        case 7:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-07-7");
        default: UNKNOWN_BIT;
      }
      case 0x08: switch (bitNr) {
        case 8: bcnt = 3; BITBASIS;
        case 0:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-08-0");
        case 1:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-08-1");
        case 2:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-08-2");
        case 3:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-08-3");
        case 4:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-08-4");
        case 5:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-08-5");
        case 6:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-08-6");
        case 7:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-08-7");
        default: UNKNOWN_BIT;
      }
      case 0x09:                               CAT_TEMP;                     HATEMP1;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("TemperatureSetpoint");                       VALUE_u8;
/*
      case 0x0A :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("8927--0A-clock");                            VALUE_u8; // 8 bit byte : 129 / 193 each 30s
      case 0x0B :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--0B");                          VALUE_u8; // useless
      case 0x0C :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--0C");                          VALUE_u8; // useless
      case 0x0D :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--0D");                          VALUE_u8; // useless
      case 0x0E :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--0E");                          VALUE_u8; // useless
      case 0x0F :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--0F");                          VALUE_u8; // useless
      case 0x10 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--10");                          VALUE_u8; // useless
      case 0x11 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--11");                          VALUE_u8; // useless
      case 0x12 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--12");                          VALUE_u8; // useless
      case 0x13 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--13");                          VALUE_u8; // useless
      case 0x14 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--14");                          VALUE_u8; // useless
      case 0x15 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--15");                          VALUE_u8; // useless
*/
      case 0x16:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("8927--16-unsure");                           VALUE_u8; // ?
/*
      case 0x17 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--17");                          VALUE_u8; // useless
      case 0x18 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--18");                          VALUE_u8; // useless
      case 0x19 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--19");                          VALUE_u8; // useless
      case 0x1A :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--1A");                          VALUE_u8; // useless
      case 0x1B :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-8927--1B");                          VALUE_u8; // useless
*/
      case 0x1C: switch (bitNr) {
        case 8: bcnt = 4; BITBASIS;
        case 0:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-1C-0");
        case 1:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-1C-1-PREHEAT");
        case 2:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-1C-2");
        case 3:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-1C-3");
        case 4:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-1C-4");
        case 5:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-1C-5");
        case 6:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-1C-6");
        case 7:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("8927-1C-7");
        default: UNKNOWN_BIT;
      }
      default  : UNKNOWN_BYTE;
    }
    default  : UNKNOWN_BYTE; // unknown packet type
  }
  // 0x21 : sender is certainly the indoor unit
  case 0x21: switch (packetType) {
    case 0x1C: switch (payloadIndex) { // new v0.9.51
      case   7 : switch (bitNr) {
        case   8 : bcnt = 10; BITBASIS;
        case   0 : HACONFIG;                                                                                                KEYBIT_PUB_CONFIG_PUB_ENTITY("Power_On");
        default: UNKNOWN_BIT;
      }
      case   8 : switch (bitNr) {
        case   8 : bcnt = 11; BITBASIS;
        case 1 ... 2 : HACONFIG;                                                                                            KEYBITS_PUB_CONFIG_PUB_ENTITY(1, 2, "Fanmode"); // 01 = high, 02 = medium, 03 = low
        default: UNKNOWN_BIT;
      }
      case    9 : HACONFIG;                                                                                                 KEY1_PUB_CONFIG_CHECK_ENTITY("Temperature");   VALUE_u8;
      default   : UNKNOWN_BYTE;
    }
    case 0x29: switch (payload[4])  { // payload[4] can be 0xF1..0xF5; F3 carries the zone 2 setpoint on Yutaki S-Combi (p10), F2 p6 = DHW setpoint (not decoded: pti 0x16 shared with 89 00 29 E2)
      case 0xF3:                               CAT_SETTING;
                switch (payloadIndex) {
        case 10:                               HACONFIG; CAT_TEMP;            HATEMP0;                                      KEY1_PUB_CONFIG_CHECK_ENTITY("Zone2Setpoint");                             VALUE_s8; // zone 2 ROOM setpoint, integer deg C on the bus; echoed at 41-E1 p15
        case  7: { // anti-legionella temperature setting written by the remote; manual config publish, no CHECK: pti 0x17 is shared with 89-29 E3 and the E-side seen bits must stay untouched
          static bool cfgAntiLeg = false; static byte lastAntiLeg = 0xFF;
          CAT_TEMP; HATEMP0; KEY("AntiLegionellaTemp"); HACONFIG;
          if (!cfgAntiLeg) { if (!publishHomeAssistantConfig(deviceSubName, haDevice, haEntity, haEntityCategory, haPrecision, haButtonDeviceClass, useSrc)) return 0; cfgAntiLeg = true; }
          if (payload[7] != lastAntiLeg) { lastAntiLeg = payload[7]; value_s8(packetSrc, packetType, payloadIndex, payload, mqtt_value); publishEntityByte(packetSrc, packetType, payloadIndex, payload, mqtt_value, 1); }
          return 0; }
        // F1 p19 / F3 p31 (circuit water flow temps) deliberately not decoded: they do not match the remote display.
        // 21 00 29 F3 and 89 00 29 E3 share pti 0x17; all other F3 bytes return 0 so the E-side bytes stay unseen:
        case 15: return 0; // F3 p15 = transient setpoint-change flag
        case 24: return 0; // F3 p24 = transient setpoint-change flag
        case 29: return 0; // F3 p29 = E3 p29 = outlet-temp duplicate
        default: return 0; // do not mark the shared pti 0x17 bytes as seen
      }
      case 0xF2: switch (payloadIndex) {
        case 16:          CAT_TEMP; HATEMP0;    switch (bitNr) { // packed ECO offset temps (deg C): bits 4..7 = circuit 1, bits 0..3 = circuit 2 (0x33 = 3/3)
          case 8: bcnt = 16; BITBASIS;
          case 4 ... 7 :                                                                                                  KEYBITS_PUB_CONFIG_PUB_ENTITY(4, 7, "Circuit1EcoOffset");
          case 0 ... 3 :                                                                                                  KEYBITS_PUB_CONFIG_PUB_ENTITY(0, 3, "Circuit2EcoOffset");
          default: UNKNOWN_BIT;
        }
        default: return 0; // other F2 bytes share pti 0x16 with 89-29 E2; do not mark them seen
      }
      case 0xF5: switch (payloadIndex) {
        case 5:           CAT_MEASUREMENT;     switch (bitNr) { // DHW demand mode byte: bit5 = ECO (0x01 standard / 0x21 ECO)
          case 8: bcnt = 15; BITBASIS;
          case 5:                                                                                                         KEYBIT_PUB_CONFIG_PUB_ENTITY("DHWEco");
          default: UNKNOWN_BIT;
        }
        default: return 0; // other F5 bytes share pti 0x19 with 89-29 E5; do not mark them seen
      }
      default: return 0; // F1/F2/F4: 21 00 29 Fx shares its pti with 89 00 29 Ex (same pti), so processing them would mark the E-side bytes as seen and block their HA config publish
    }
    // type 1 of message has length 0x12
    case 0x12:                                 CAT_SETTING;
                switch (payloadIndex) {
/*
      case 0x06 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-2112--06");                          VALUE_flag8;
*/
      case 0x07: // AC MODE 195 HEAT, 192 HEAT STOP, 160 VENTIL STOP, 163 VENTIL
                  switch (bitNr) {
        case 8: bcnt = 5; BITBASIS;
        case 0:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("ACMode0UnitOn");
        case 1:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("ACMode1UnitOn");
        case 2:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("ACMode2");
        case 3:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("ACMode3");
        case 4:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("ACMode4");
        case 5:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("ACMode5Ventil");
        case 6:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("ACMode6Heat");
        case 7:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("ACMode7");
        default: UNKNOWN_BIT;
      }
      case 0x08: // VENTILATION 8 bit byte : 8 LOW, 4 MED, 2 HIGH
                  switch (bitNr) {
        case 8: bcnt = 6; BITBASIS;
        case 1:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("VentilHighOn");
        case 2:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("VentilMedOn");
        case 3:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("VentilLowOn");
        default: UNKNOWN_BIT;
      }
      case 0x09:                               CAT_TEMP;                     HATEMP1;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("TemperatureSetpoint");                       VALUE_u8;
/*
      case 0x0A :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-2112--0A");                          VALUE_u8; // useless
*/
      case 0x0B:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-2112--0B");                          VALUE_u8; // ?
/*
      case 0x0C :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-2112--0C");                          VALUE_u8; // useless
      case 0x0D :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-2112--0D");                          VALUE_u8; // useless
*/
      default  : UNKNOWN_BYTE;
    }
    /*
    // type 2 of message has length 0x0B, no information found in these messages
    case 0x0B :                                CAT_SETTING;
                switch (payloadIndex) {
      case 0x06 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-210B--06");                          VALUE_u8; // ?
      case 0x06 :                                                                                                         KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-210B--06");                          VALUE_u8; // ?
      default   : UNKNOWN_BYTE;
    }
    */
    default  : UNKNOWN_BYTE; // return 0; // unknown packet type
  }
  // 0x41 : sender is Hitachi remote control or Airzone
  case 0x41: switch (packetType) {
    // type 1 of message has length 0x18
    case 0x18:                                 CAT_SETTING;
                switch (payloadIndex) {
      // ********************
      // ***** Here we process all data as they are useful to send a remote command
      // ********************
      case 0x00:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ00");                              VALUE_u8; // useless
      case 0x01:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ01");                              VALUE_u8; // useless
      case 0x02:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ02");                              VALUE_u8; // useless
      case 0x03:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ03");                              VALUE_u8; // useless
      case 0x04:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ04");                              VALUE_u8; // useless
      case 0x05:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ05");                              VALUE_u8; // useless
      case 0x06:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ06");                              VALUE_u8; // useless
      case 0x07: switch (bitNr) {
        case 8: bcnt = 7; BITBASIS;
        case 0:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("SetACMode0UnitOn");
        case 1:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("SetACMode1UnitOn");
        case 2:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("SetACMode2");
        case 3:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("SetACMode3");
        case 4:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("SetACMode4");
        case 5:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("SetACMode5Ventil");
        case 6:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("SetACMode6Heat");
        case 7:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("SetACMode7");
        default: UNKNOWN_BIT;
      }
      case 0x08: switch (bitNr) {
        case 8: bcnt = 8; BITBASIS;
        case 1:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("SetVentilHighOn");
        case 2:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("SetVentilMedOn");
        case 3:                                                                                                           KEYBIT_PUB_CONFIG_PUB_ENTITY("SetVentilLowOn");
        default: UNKNOWN_BIT;
      }
      case 0x09:                               CAT_TEMP;                     HATEMP1;                                     KEY1_PUB_CONFIG_CHECK_ENTITY("SetTemperatureSetpoint");                    VALUE_u8;
      case 0x0A:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ0A");                              VALUE_u8; // useless
      case 0x0B:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ0B");                              VALUE_u8; // useless
      case 0x0C:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ0C");                              VALUE_u8; // useless
      case 0x0D:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ0D");                              VALUE_u8; // useless
      case 0x0E:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ0E");                              VALUE_u8; // useless
      case 0x0F:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ0F");                              VALUE_u8; // useless
      case 0x10:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ10");                              VALUE_u8; // useless
      case 0x11:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ11");                              VALUE_u8; // useless
      case 0x12:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ12");                              VALUE_u8; // useless
      case 0x13:                                                                                                          KEY1_PUB_CONFIG_CHECK_ENTITY("Unknown-AZ13");                              VALUE_u8; // useless
      default: UNKNOWN_BYTE;
    }
    case 0x29: switch (payload[4])  { // payload[4] can be 0xE1..0xE5, seen E1 only; E1 mirrors the remote's setpoints (Yutaki S-Combi): p15 = zone 2 setpoint
      case 0xE1:                               CAT_SETTING;
                switch (payloadIndex) {
        case  8:                               CAT_MEASUREMENT;              switch (bitNr) { // status byte: bit4 = circuit 1 run, bit5 = circuit 2 run, bit2 = DHW tank run, bit0 = circuit 1 comfort (0 = ECO), bit1 = circuit 2 comfort (0 = ECO)
          case 8: bcnt = 13; BITBASIS;
          case 4:                                                                                                         KEYBIT_PUB_CONFIG_PUB_ENTITY("Circuit1On");
          case 5:                                                                                                         KEYBIT_PUB_CONFIG_PUB_ENTITY("Circuit2On");
          case 2:                                                                                                         KEYBIT_PUB_CONFIG_PUB_ENTITY("DHWOn");
          case 0:                                                                                                         KEYBIT_PUB_CONFIG_PUB_ENTITY_INV("Circuit1Eco");
          case 1:                                                                                                         KEYBIT_PUB_CONFIG_PUB_ENTITY_INV("Circuit2Eco");
          default: UNKNOWN_BIT;
        }
        case 11: return 0; // 41-E1 p11 = DHW setpoint echo, not published: the write path through it does not work
        case 15:                               HACONFIG; CAT_TEMP;            HATEMP1;                                      KEY1_DEL_CONFIG_CHECK_ENTITY("Zone2Setpoint");                             VALUE_s8; // echo on the 2nd bus device (own T/4 topic); HA entity comes from 21-F3 p10
        case 20: return 0; // 41-E1 p20 = setpoint-change flag, not published
        default: UNKNOWN_BYTE;
      }
      default  : return 0;
    }
    default: UNKNOWN_BYTE; // unknown packet type
  }
  // 0x8A : sender is ?
  case 0x8A: switch (packetType) {
    case 0x29: switch (payload[4])  { // payload[4] can be 0xF1..0xF5, seen F1 only, currently decode only 0xE2
      case 0xF1: UNKNOWN_BYTE;
      default  : return 0;
    }
    default: UNKNOWN_BYTE; // unknown packet type
  }
  // 0x79 : sender is ?
  // new in v0.9.55
  case 0x79: switch (packetType) {
    case 0x2E: UNKNOWN_BYTE;
    default  : return 0;
  }
  // 0xFF : sender is ?
  // new in v0.9.55
  case 0xFF: switch (packetType) {
    case 0x23: UNKNOWN_BYTE;
    default  : return 0;
  }
  // new in v0.9.45 / v0.9.55
  case 0x19: switch (packetType) {
    case 0x09: UNKNOWN_BYTE;
    case 0x0A: switch (payloadIndex) {
      case  5  : HACONFIG; CAT_TEMP;        HATEMP0;   KEY1_PUB_CONFIG_CHECK_ENTITY("Tgas");                         VALUE_u8; // Temperature_Gas
      case  6  : HACONFIG; CAT_TEMP;        HATEMP0;   KEY1_PUB_CONFIG_CHECK_ENTITY("Tliq");                         VALUE_u8; // Temperature_liquid // so this is not a checksum
      cefault  : UNKNOWN_BYTE;
    }
    case 0x10: UNKNOWN_BYTE;
    default: return 0;
  }
  case 0x23: switch (packetType) {
    case 0x0A: UNKNOWN_BYTE;
    case 0x1C: switch (payloadIndex) {
      case 14  : HACONFIG; CAT_MEASUREMENT; HAFREQ;    KEY1_PUB_CONFIG_CHECK_ENTITY("Freq");                         VALUE_u8; // Inverter_Operation_Frequency
      case  6  : HACONFIG; CAT_TEMP;        HATEMP0;   KEY1_PUB_CONFIG_CHECK_ENTITY("Ta");                           VALUE_s8; // Ambient_Temperature
      case  8  : HACONFIG; CAT_TEMP;        HATEMP0;   KEY1_PUB_CONFIG_CHECK_ENTITY("Te");                           VALUE_s8; // Evaporator_Gas_Temperature
      case 10  : HACONFIG; CAT_TEMP;        HATEMP0;   KEY1_PUB_CONFIG_CHECK_ENTITY("Td");                           VALUE_s8; // Discharge_Gas_Temperature
      case 12  : HACONFIG; CAT_MEASUREMENT; HAPRESSURE_MPA;KEY1_PUB_CONFIG_CHECK_ENTITY("Pd");                       VALUE_u8div10; // Discharge Pressure in MPa (div by 10)
      case 15  : HACONFIG; CAT_MEASUREMENT; HACURRENT; KEY1_PUB_CONFIG_CHECK_ENTITY("Curr");                         VALUE_u8; // Compressor_Current
      case 16  : HACONFIG; CAT_MEASUREMENT; HAPERCENT; KEY1_PUB_CONFIG_CHECK_ENTITY("Evo");                          VALUE_u8; // Output_Expansion_Valve_Open
      default  : UNKNOWN_BYTE;
    }
    default: return 0;
  }
  case 0x29: switch (packetType) {
    case 0x09: UNKNOWN_BYTE;
    default: return 0;
  }
  case 0x49: switch (packetType) {
    case 0x09: UNKNOWN_BYTE;
    case 0x23: switch (payloadIndex) {
      case  8  : HACONFIG; CAT_SETTING;     HATEMP0;   KEY1_PUB_CONFIG_CHECK_ENTITY("Tset");                         VALUE_u8; // Temperature_Target
      default  : UNKNOWN_BYTE;
    }
    case 0x30: switch (payloadIndex) {
      case  7 : HACONFIG; CAT_TEMP;        HATEMP0;    KEY1_PUB_CONFIG_CHECK_ENTITY("Twi");                          VALUE_s8; // Water_Inlet_Temperature
      case  8 : HACONFIG; CAT_TEMP;        HATEMP0;    KEY1_PUB_CONFIG_CHECK_ENTITY("Two");                          VALUE_s8; // Water_Outlet_Temperature
      case 11 : HACONFIG; CAT_TEMP;        HATEMP0;    KEY1_PUB_CONFIG_CHECK_ENTITY("TwoHP");                        VALUE_s8; // Water_Outlet_Heat_Pump_Temperature
      case 16 : HACONFIG; CAT_TEMP;        HATEMP0;    KEY1_PUB_CONFIG_CHECK_ENTITY("TaAv");                         VALUE_s8; // Ambient_Average_Temperature
      case 20 : HACONFIG; CAT_MEASUREMENT; HAPERCENT;  KEY1_PUB_CONFIG_CHECK_ENTITY("Evi");                          VALUE_u8; // Indoor_Expansion_Valve_Open
      case 30 : HACONFIG; CAT_MEASUREMENT; HAPERCENT;  KEY1_PUB_CONFIG_CHECK_ENTITY("HPWP");                         VALUE_u8; // Heat_Pump_Water_Pump_Speed
      default : UNKNOWN_BYTE;
    }
    default: return 0;
  }
  default: break; // do nothing
}