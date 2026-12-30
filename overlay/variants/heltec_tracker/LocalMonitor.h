#pragma once
#include <Arduino.h>

void localSensorValues(float values[4]);
void localMonitorBegin();
void trackerOtaCommand(const char* command, char* reply);
void trackerMqttCommand(const char* command, char* reply);
bool localMonitorCommand(char* command, char* reply);
void localMonitorLoop(uint32_t txAirMs, uint32_t rxAirMs);
#ifdef MESHTALK_TRACK_GATEWAY
#include <helpers/TrackProtocol.h>
const uint8_t* localTrackKey();
bool localTrackSubmit(const char* token, const track::Record* records, uint8_t count);
#endif
