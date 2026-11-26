// 12 hours of station pressure in 120 slots of 6 minutes (1 slot = 1 pixel of the chart).
// Plain C++ (no Arduino), tested on the PC in test/host/test_pressure.cpp.
//
// Two kinds of values:
//  - sensor: 30-second readings; each slot keeps the median of its readings.
//  - model: Open-Meteo's hourly values, interpolated onto the slots. They only fill
//    slots without a sensor value, and are replaced by sensor values as they come.
// Times are Unix seconds. Values are kept in tenths of hPa (0 = empty): 240 B + 15 B.
#pragma once
#include <stdint.h>

// "YYYY-MM-DDTHH:MM" local time (Open-Meteo with timezone=auto) -> Unix seconds,
// given the location's offset east of UTC. Returns 0 if it can't be parsed.
uint32_t isoLocalToUnix(const char *s, long utcOffset);

class PressureHistory {
 public:
  static const uint8_t N = 120;
  static const uint32_t SLOT = 360;  // seconds

  void clear();
  // One sensor reading.
  void addSensor(uint32_t t, float hPa);
  // Model points (ascending times), linearly interpolated onto every slot between them.
  // Writes only slots that are empty or hold model values. `offset` is added to each value.
  void setModel(const uint32_t *t, const float *hPa, uint8_t n, float offset);

  // Newest value (including the slot still collecting sensor readings).
  bool latest(float &hPa, uint32_t *t = nullptr, bool *fromSensor = nullptr) const;
  // Change over the last `minutes` (newest minus the value that long before). Needs both.
  bool change(uint16_t minutes, float &dhPa) const;
  // The 120 slots ending at the slot of `now`, oldest first. Empty slots are 0.
  // Returns the number of filled slots.
  uint8_t series(uint32_t now, float out[N]) const;

 private:
  uint16_t val_[N] = {};
  uint8_t model_[(N + 7) / 8] = {};
  uint32_t head_ = 0;       // newest slot number (t / SLOT); 0 = nothing stored yet
  // Sensor readings of the slot being collected.
  uint32_t pendSlot_ = 0;
  uint16_t pend_[12];
  uint8_t pendN_ = 0;

  bool isModel(uint32_t k) const { return model_[(k % N) / 8] >> ((k % N) % 8) & 1; }
  void setModelBit(uint32_t k, bool m);
  bool inRange(uint32_t k) const { return head_ && k <= head_ && k + N > head_; }
  void advance(uint32_t k);                 // make slot k the newest (clears skipped slots)
  void put(uint32_t k, uint16_t v, bool model);
  uint16_t get(uint32_t k) const;           // includes the pending median
  uint16_t pendingMedian() const;
  void flushPending();
};
