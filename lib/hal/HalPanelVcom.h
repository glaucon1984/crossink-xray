#pragma once

#include <cstdint>

#if FREEINK_DEVICE_METALIO_EINK4_PLUS && !defined(SIMULATOR)
#include <BoardConfig.h>  // FREEINK_DRIVER_SQUID
#endif

// Panel VCOM, on the one board that sets it in software: the Metalio E-Ink 4
// Plus, whose TPS65185 takes the value at every panel power-on. The right value
// is printed on each panel's label. The vendor's factory stores it in the
// Bluetooth audio chip, where it survives a reflash; a reader made before the
// factory began doing that has no record. On other boards nothing is compiled
// in and every call reports "unsupported".
namespace HalPanelVcom {

#if FREEINK_DEVICE_METALIO_EINK4_PLUS && !defined(SIMULATOR)
inline constexpr bool SUPPORTED = true;
#else
inline constexpr bool SUPPORTED = false;
#endif

// Magnitudes in millivolts: 1200 means -1.2 V.
inline constexpr uint16_t DEFAULT_MV = 1200;
inline constexpr uint16_t MIN_MV = 1000;
inline constexpr uint16_t MAX_MV = 3000;

// True where the panel driver has a VCOM of its own: the SQUID driver measures
// the panel once, stores the result and uses it from then on (Settings >
// System > Advanced > Calibrate Display Voltage measures again). setMv(0) then
// leaves the choice to the driver. With the EPDiy driver there is no such
// value: the driver's default is DEFAULT_MV and 0 is out of range.
#if FREEINK_DEVICE_METALIO_EINK4_PLUS && !defined(SIMULATOR) && FREEINK_DRIVER_SQUID
inline constexpr bool DRIVER_CALIBRATES = true;
#else
inline constexpr bool DRIVER_CALIBRATES = false;
#endif
// What to pass to setMv() when the reader has no value of its own to ask for.
inline constexpr uint16_t DRIVER_CHOICE_MV = DRIVER_CALIBRATES ? 0 : DEFAULT_MV;

// The value the panel supply uses from the next frame. False if unsupported or
// out of range.
bool setMv(uint16_t mv);
uint16_t currentMv();
// What the driver uses when the reader asks for nothing: its stored calibration
// where DRIVER_CALIBRATES (DEFAULT_MV until it has one), else DEFAULT_MV.
uint16_t driverMv();

enum class RecordState : uint8_t {
  Idle,      // no read has run
  Reading,   // the background read is running
  Found,     // the chip holds a valid record
  NoRecord,  // the chip answered, without a valid record
  NoAnswer,  // the chip did not answer
};

// Starts a one-shot background task that asks the Bluetooth audio chip for the
// factory's record (read only, up to about 5 s). No-op while one is running.
// False if unsupported or the task could not be created.
bool startRecordRead();
// The state of the last read; with Found, *mv is the record's value.
RecordState recordState(uint16_t* mv = nullptr);

}  // namespace HalPanelVcom
