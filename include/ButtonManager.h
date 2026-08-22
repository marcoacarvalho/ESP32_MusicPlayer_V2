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