#ifndef POWERMANAGER_H
#define POWERMANAGER_H

#include <Arduino.h>

#include "Globals.h"

// Battery and charger monitoring for the LX-LCBST power board. Samples
// the battery terminal voltage through an external resistor divider and
// a charger-present line, smooths both, and exposes percent/charging
// state plus low/critical flags for the player to act on.
class PowerManager
{
public:
    bool begin();

    // Call frequently; internally throttled to BATTERY_SAMPLE_INTERVAL_MS.
    void update();

    bool isCharging() const;

    // 0..100 once the first samples have settled, -1 before that.
    int16_t percent() const;

    uint32_t millivolts() const;

    bool isLow() const;

    // Only true after BATTERY_CRITICAL_SAMPLES consecutive readings below
    // the critical threshold, so transient load sags are ignored.
    bool isCritical() const;

private:
    void sample();

    uint32_t _millivolts = 0;
    int16_t _percent = -1;
    bool _chargerPresent = false;

    uint32_t _lastSampleAt = 0;
    uint8_t _criticalStreak = 0;
};

#endif // POWERMANAGER_H
