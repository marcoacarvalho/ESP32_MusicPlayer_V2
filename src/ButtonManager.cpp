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

#include "ButtonManager.h"

ButtonManager::ButtonManager()
    : _head(0),
      _tail(0)
{
    const uint8_t pins[] =
    {
        PIN_BTN_PLAY,
        PIN_BTN_NEXT,
        PIN_BTN_PREV,
        PIN_BTN_VOL_UP,
        PIN_BTN_VOL_DOWN
    };

    for (uint8_t i = 0; i < static_cast<uint8_t>(ButtonId::Count); ++i)
    {
        _buttons[i].pin = pins[i];
        _buttons[i].stableState = HIGH;
        _buttons[i].lastReading = HIGH;
        _buttons[i].longPressSent = false;
        _buttons[i].repeatSent = false;
        _buttons[i].lastDebounceTime = 0;
        _buttons[i].pressedTime = 0;
        _buttons[i].lastRepeatTime = 0;
    }
}

void ButtonManager::begin()
{
    for (uint8_t i = 0; i < static_cast<uint8_t>(ButtonId::Count); ++i)
    {
        pinMode(_buttons[i].pin, INPUT_PULLUP);
    }
}

void ButtonManager::update()
{
    for (uint8_t i = 0; i < static_cast<uint8_t>(ButtonId::Count); ++i)
    {
        processButton(_buttons[i], static_cast<ButtonId>(i));
    }
}

bool ButtonManager::getEvent(Event& event)
{
    return popEvent(event);
}

void ButtonManager::processButton(ButtonState& button, ButtonId id)
{
    const uint32_t now = millis();
    const bool reading = digitalRead(button.pin);

    // debounce edge detection
    if (reading != button.lastReading)
    {
        button.lastDebounceTime = now;
        button.lastReading = reading;
    }

    if ((now - button.lastDebounceTime) < BUTTON_DEBOUNCE_MS)
    {
        return;
    }

    // stable state change
    if (reading != button.stableState)
    {
        button.stableState = reading;

        if (reading == LOW)
        {
            button.pressedTime = now;
            button.lastRepeatTime = now;
            button.longPressSent = false;
            button.repeatSent = false;

            pushEvent(id, ButtonEvent::Press);
        }
        else
        {
            pushEvent(id, ButtonEvent::Release);

            // A hold that already produced long-press or repeat events
            // must not fire an extra click on release.
            if (!button.longPressSent && !button.repeatSent)
            {
                pushEvent(id, ButtonEvent::Click);
            }
        }
    }

    // held state logic
    if (button.stableState == LOW)
    {
        const uint32_t held = now - button.pressedTime;

        // long press (one-shot)
        if (!button.longPressSent && held >= BUTTON_LONG_PRESS_MS)
        {
            button.longPressSent = true;
            pushEvent(id, ButtonEvent::LongPress);
        }

        // repeat only for selected buttons (volume sweeping)
        const bool repeatable =
            id == ButtonId::VolumeUp ||
            id == ButtonId::VolumeDown;

        if (repeatable &&
            held >= BUTTON_REPEAT_DELAY_MS &&
            (now - button.lastRepeatTime) >= BUTTON_REPEAT_RATE_MS)
        {
            button.lastRepeatTime = now;
            button.repeatSent = true;
            pushEvent(id, ButtonEvent::Repeat);
        }
    }
}

void ButtonManager::pushEvent(ButtonId button, ButtonEvent type)
{
    const uint8_t next = (_head + 1) % EVENT_QUEUE_SIZE;

    // if full, overwrite oldest (prevents deadlock)
    if (next == _tail)
    {
        _tail = (_tail + 1) % EVENT_QUEUE_SIZE;
    }

    _events[_head].button = button;
    _events[_head].type = type;

    _head = next;
}

bool ButtonManager::popEvent(Event& event)
{
    if (_head == _tail)
    {
        return false;
    }

    event = _events[_tail];
    _tail = (_tail + 1) % EVENT_QUEUE_SIZE;

    return true;
}