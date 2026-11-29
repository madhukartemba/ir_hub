#pragma once

#include "LedEngine.h"
#include "AlexaConnector.h"
#include "MQTTConnector.h"
#include "Button.h"
#include "Haptics.h"
#include "DeviceManager.h"
#include "Display.h"
#include "IRCode.h"
#include "IRManager.h"
#include "Log.h"
#include "OtaUpdater.h"
#include "Router.h"
#include "Speaker.h"
#include "WiFiManagerLib.h"
#include "preferences.h"

extern Button button;
extern Router router;
extern Speaker speaker;
extern Haptics haptics;
extern PixelEngine ledRing;
extern Display display;
extern IRManager irManager;
extern DeviceManager deviceManager;
extern AlexaConnector alexaConnector;
extern MQTTConnector mqttConnector;
extern WiFiManagerLib wifiManager;
extern OtaUpdater otaUpdater;

/// Record a device's new ON/OFF state (persisted across reboots) and mirror it
/// to MQTT and Alexa. Call after an IR command changes what a device is doing.
void syncDeviceState(const Device& device, bool state);
