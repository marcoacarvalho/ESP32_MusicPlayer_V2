/*
 * Copyright (C) 2026 Marco Carvalho
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "PowerManager.h"

namespace
{
    // Discharge curve anchor points (terminal millivolts -> percent),
    // piecewise linear. Terminal voltage under load sags slightly; the
    // exponential smoothing below absorbs most of that.
    constexpr uint16_t CURVE[][2] =
    {
        { 3300,   0 },
        { 3450,   5 },
        { 3550,  13 },
        { 3650,  28 },
        { 3750,  48 },
        { 3850,  68 },
        { 3950,  82 },
        { 4050,  92 },
        { 4150,  98 },
        { 4200, 100 }
    };

    constexpr size_t CURVE_SIZE = sizeof(CURVE) / sizeof(CURVE[0]);

    // Number of raw ADC reads averaged per sample and the exponential
    // moving average weight applied to each accepted sample.
    constexpr uint8_t ADC_OVERSAMPLE = 8;
    constexpr float EMA_ALPHA = 0.25f;

    // Floating-pin detection: the sense node is driven by a 100k/100k
    // divider (50k source impedance), so the internal ~45k pulls move a
    // real reading by only ~1.7 V, while an unwired pin swings nearly
    // rail-to-rail. Anything above this delta means nothing is wired.
    constexpr uint16_t FLOATING_DELTA_MV = 2400;

    int16_t voltageToPercent(uint32_t millivolts)
    {
        if (millivolts >= CURVE[CURVE_SIZE - 1][0])
            return CURVE[CURVE_SIZE - 1][1];

        if (millivolts <= CURVE[0][0])
            return CURVE[0][1];

        for (size_t i = 1; i < CURVE_SIZE; ++i)
        {
            if (millivolts < CURVE[i][0])
            {
                const uint32_t vLow = CURVE[i - 1][0];
                const uint32_t vHigh = CURVE[i][0];
                const uint16_t pLow = CURVE[i - 1][1];
                const uint16_t pHigh = CURVE[i][1];

                return pLow +
                       ((millivolts - vLow) * (pHigh - pLow)) /
                       (vHigh - vLow);
            }
        }

        return 0;
    }
}

bool PowerManager::begin()
{
    // Pulldown-biased so an unwired sense line reads as "no charger"
    // instead of floating randomly.
    pinMode(PIN_POWER_SENSE, INPUT_PULLDOWN);

    analogSetPinAttenuation(PIN_BATTERY_ADC, ADC_11db);

    _millivolts = 0;
    _percent = -1;
    _chargerPresent = false;
    _lastSampleAt = 0;
    _criticalStreak = 0;

    sample();

    return true;
}

void PowerManager::update()
{
    const uint32_t now = millis();

    if (now - _lastSampleAt < BATTERY_SAMPLE_INTERVAL_MS)
        return;

    _lastSampleAt = now;

    sample();
}

void PowerManager::sample()
{
    _chargerPresent = digitalRead(PIN_POWER_SENSE) == HIGH;

    // Detect an unwired sense pin before trusting any reading: a real
    // divider node barely moves under the internal pulls, a floating
    // pin follows them rail-to-rail.
    pinMode(PIN_BATTERY_ADC, INPUT_PULLDOWN);
    delayMicroseconds(200);
    const uint16_t pulledDown = analogReadMilliVolts(PIN_BATTERY_ADC);

    pinMode(PIN_BATTERY_ADC, INPUT_PULLUP);
    delayMicroseconds(200);
    const uint16_t pulledUp = analogReadMilliVolts(PIN_BATTERY_ADC);

    pinMode(PIN_BATTERY_ADC, INPUT);
    delayMicroseconds(200);

    if (pulledUp - pulledDown >= FLOATING_DELTA_MV)
    {
        // No battery divider wired: hide the gauge and never let the
        // critical path fire on noise.
        if (_percent >= 0)
            Serial.println("[Power] battery sense floating, gauge disabled");

        _percent = -1;
        _millivolts = 0;
        _criticalStreak = 0;

        return;
    }

    uint32_t reading = 0;

    for (uint8_t i = 0; i < ADC_OVERSAMPLE; ++i)
        reading += analogReadMilliVolts(PIN_BATTERY_ADC);

    // Pin-side millivolts scaled back up to the battery terminal.
    reading = reading * BATTERY_DIVIDER_RATIO / ADC_OVERSAMPLE;

    if (_percent < 0)
    {
        // First sample after boot seeds the filter directly so the
        // gauge is meaningful immediately.
        _millivolts = reading;
    }
    else
    {
        _millivolts = _millivolts * (1.0f - EMA_ALPHA) +
                      reading * EMA_ALPHA;
    }

    _percent = voltageToPercent(_millivolts);

    if (_percent < BATTERY_CRITICAL_PERCENT)
    {
        if (_criticalStreak < BATTERY_CRITICAL_SAMPLES)
            ++_criticalStreak;
    }
    else
    {
        _criticalStreak = 0;
    }
}

bool PowerManager::isCharging() const
{
    return _chargerPresent;
}

int16_t PowerManager::percent() const
{
    return _percent;
}

uint32_t PowerManager::millivolts() const
{
    return _millivolts;
}

bool PowerManager::isLow() const
{
    return _percent >= 0 && _percent < BATTERY_LOW_PERCENT;
}

bool PowerManager::isCritical() const
{
    return _criticalStreak >= BATTERY_CRITICAL_SAMPLES;
}
