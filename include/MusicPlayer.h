#ifndef MUSICPLAYER_H
#define MUSICPLAYER_H

#include <Arduino.h>

#include "AudioPlayer.h"
#include "ButtonManager.h"
#include "DisplayManager.h"
#include "Globals.h"
#include "PlaylistManager.h"
#include "SettingsManager.h"

class MusicPlayer
{
public:
    MusicPlayer();

    bool begin();

    void update();

private:
    bool playTrack(uint16_t index);

    bool _nextTrackPending = false;

    void playNext();

    void playPrevious();

    void showTrackUnavailable();

    void handleButtons();

    void handleButtonEvent(const ButtonManager::Event& event);

    void syncDisplay();

    AudioPlayer _audio;
    PlaylistManager _playlists;
    DisplayManager _display;
    ButtonManager _buttons;
    SettingsManager _settings;

    uint16_t _currentTrack;
};

#endif // MUSICPLAYER_H
