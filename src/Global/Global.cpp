#include "Global.h"

// Instantiate the global objects
Button button;
Haptics haptics;
Router router;
Speaker speaker;
PixelEngine ledRing;
Display display;
IRManager irManager;
DeviceManager deviceManager;
AlexaConnector alexaConnector(deviceManager, irManager);
MQTTConnector mqttConnector(deviceManager, irManager);
WiFiManagerLib wifiManager(display, ledRing, speaker);
OtaUpdater otaUpdater;

void syncDeviceState(const Device& device, bool state) {
    deviceManager.setDeviceState(device.uuid, state);
    mqttConnector.syncDeviceState(device.uuid, state);
    alexaConnector.syncDeviceState(device.uuid, state);
}
