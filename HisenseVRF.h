#pragma once

#ifdef HISENSE_VRF
// Hisense VRF uses the H-series signalling code with its own H-NET control.
#if !defined(H_SERIES) || defined(E_SERIES) || defined(F_SERIES) || defined(MHI_SERIES) || defined(T_SERIES) || defined(M_SERIES) || defined(S_SERIES) || defined(F1F2_SERIES) || defined(W_SERIES)
#error HISENSE_VRF requires H_SERIES only
#endif
#if defined(__AVR__) && (!defined(__AVR_ATmega328P__) || F_CPU != 8000000L)
#error HISENSE_VRF AVR target must be an ATmega328P at 8 MHz
#endif
#define HISENSE_VRF_NAME "Hisense VRF"
#define HISENSE_FRAME_CAPACITY 144
#define HISENSE_RX_RING_CAPACITY 160
#endif
