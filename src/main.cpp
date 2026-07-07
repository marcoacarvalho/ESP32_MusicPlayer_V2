#include <Arduino.h>
#include "MusicPlayer.h"

MusicPlayer player;

void setup()
{
    Serial.begin(115200);
    delay(1000);

    Serial.println("START");

    player.begin();

    Serial.println("READY");

    Serial.print("PSRAM: ");
    Serial.println(psramFound());
}

void loop()
{
    player.update();
}