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

#ifndef BUTTONMANAGER_H
#define BUTTONMANAGER_H

#include <Arduino.h>

#include "Globals.h"

class ButtonManager
{
public:
    struct Event
    {
        ButtonId button;
        ButtonEvent type;
    };

    ButtonManager();

    void begin();

    void update();

    bool getEvent(Event& event);

private:
    struct ButtonState
    {
        uint8_t pin;

        bool stableState;
        bool lastReading;

        bool longPressSent;
        bool repeatSent;

        uint32_t lastDebounceTime;
        uint32_t pressedTime;
        uint32_t lastRepeatTime;
    };

    static constexpr uint8_t EVENT_QUEUE_SIZE = 16;

    void processButton(ButtonState& button, ButtonId id);

    void pushEvent(ButtonId button, ButtonEvent type);

    bool popEvent(Event& event);

    ButtonState _buttons[static_cast<uint8_t>(ButtonId::Count)];

    Event _events[EVENT_QUEUE_SIZE];

    uint8_t _head;
    uint8_t _tail;
};

#endif // BUTTONMANAGER_H