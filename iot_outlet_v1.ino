// This example demonstrates the ESP RainMaker with a standard Switch device.
#include <Arduino.h>
#include "RMaker.h"
#include "WiFi.h"
#include "WiFiProv.h"
#include "AppInsights.h"

#define DEFAULT_POWER_MODE true  //state at initialization

unsigned long switch1_off_timer = 0;  // Timer to track 45 minutes
bool switch1_timer_active = true;    // Flag to ensure the timer runs only once

const char *service_name = "PROV_R";
const char *pop = "abcd1234";
const int num_switch = 3;
// GPIO for push button
#if CONFIG_IDF_TARGET_ESP32C3 || CONFIG_IDF_TARGET_ESP32C6
static int gpio_0 = 9;
static int gpio_switches[num_switch] = {2, 3, 10};
#else
// GPIO for virtual device
static int gpio_0 = 0;
static int gpio_switches[num_switch] = {18,19,23};
#endif

/* Variable for reading pin status*/
bool switch_state[num_switch] = {true, false, false};  // state at initialization

// The framework provides some standard device types like switch, lightbulb,
// fan, temperaturesensor.
static Switch *switches[num_switch] = {NULL, NULL, NULL};

// WARNING: sysProvEvent is called from a separate FreeRTOS task (thread)!
void sysProvEvent(arduino_event_t *sys_event) {
  switch (sys_event->event_id) {
    case ARDUINO_EVENT_PROV_START:
#if CONFIG_IDF_TARGET_ESP32S2
      Serial.printf("\nProvisioning Started with name \"%s\" and PoP \"%s\" on SoftAP\n", service_name, pop);
      WiFiProv.printQR(service_name, pop, "softap");
#else
      Serial.printf("\nProvisioning Started with name \"%s\" and PoP \"%s\" on BLE\n", service_name, pop);
      WiFiProv.printQR(service_name, pop, "ble");
#endif
      break;
    case ARDUINO_EVENT_PROV_INIT:         WiFiProv.disableAutoStop(10000); break;
    case ARDUINO_EVENT_PROV_CRED_SUCCESS: WiFiProv.endProvision(); break;
    default:                              ;
  }
}

void write_callback(Device *device, Param *param, const param_val_t val, void *priv_data, write_ctx_t *ctx) 
{
  const char *device_name = device->getDeviceName();
  const char *param_name = param->getParamName();

  for (int i = 0; i < num_switch; i++) 
  {
    if (strcmp(device_name, switches[i]->getDeviceName()) == 0) 
    {
        switch_state[i] = val.val.b;
        digitalWrite(gpio_switches[i], switch_state[i] ? HIGH : LOW);
        param->updateAndReport(val);
        break;
    }
  }

}

void setup() {
  Serial.begin(115200);
  pinMode(gpio_0, INPUT);
  Node systemR;
  systemR = RMaker.initNode("ESP RainMaker Node");

  for(int i=0; i<num_switch; i++)
  {
    pinMode(gpio_switches[i],OUTPUT);
    digitalWrite(gpio_switches[i], switch_state[i]);
      // Initialize switch device
      String name = "Switch " + String(i + 1);  //used string object to taccle dangling pointer issue
      switches[i] = new Switch(name.c_str(), &gpio_switches[i]);
    if (!switches[i]) {
      return;
    }
    
    // Standard switch device
    switches[i]->addCb(write_callback);

    // Add switch device to the node
    systemR.addDevice(*switches[i]);
  }
 

 switch1_off_timer = millis();  // Start the timer for switch1



  // This is optional

  //RMaker.enableOTA(OTA_USING_TOPICS);

  // If you want to enable scheduling, set time zone for your region using
  // setTimeZone(). The list of available values are provided here
  // https://rainmaker.espressif.com/docs/time-service.html
  //  RMaker.setTimeZone("Asia/Shanghai");
  //  Alternatively, enable the Timezone service and let the phone apps set the
  //  appropriate timezone
  RMaker.enableTZService();

  RMaker.enableSchedule();

  RMaker.enableScenes();
  // Enable ESP Insights. Insteads of using the default http transport, this function will
  // reuse the existing MQTT connection of Rainmaker, thereby saving memory space.
  initAppInsights();

  RMaker.enableSystemService(SYSTEM_SERV_FLAGS_ALL, 2, 2, 2);

#if CONFIG_IDF_TARGET_ESP32S2
  WiFiProv.initProvision(NETWORK_PROV_SCHEME_SOFTAP, NETWORK_PROV_SCHEME_HANDLER_NONE);
#else
  WiFiProv.initProvision(NETWORK_PROV_SCHEME_BLE, NETWORK_PROV_SCHEME_HANDLER_FREE_BTDM);
#endif

  RMaker.start();

  WiFi.onEvent(sysProvEvent);  // Will call sysProvEvent() from another thread.
#if CONFIG_IDF_TARGET_ESP32S2
  WiFiProv.beginProvision(NETWORK_PROV_SCHEME_SOFTAP, NETWORK_PROV_SCHEME_HANDLER_NONE, NETWORK_PROV_SECURITY_1, pop, service_name);
#else
  WiFiProv.beginProvision(NETWORK_PROV_SCHEME_BLE, NETWORK_PROV_SCHEME_HANDLER_FREE_BTDM, NETWORK_PROV_SECURITY_1, pop, service_name);
#endif
}

void loop() {
   
  // Check if 45 minutes have passed and the timer is active
   if (switch1_timer_active && millis() - switch1_off_timer >= 45 * 60 * 1000) {
    switch1_timer_active = false;  // Disable the timer
    switch_state[0] = false;       // Turn off switch1
    digitalWrite(gpio_switches[0], LOW);  // Update GPIO state
    Serial.println("Switch1 turned off after 45 minutes.");

    // Update and report the status to the app
      switches[0]->updateAndReportParam(ESP_RMAKER_DEF_POWER_NAME, switch_state[0]);
  }

  if (digitalRead(gpio_0) == LOW) {  // Push button pressed

    // Key debounce handling
    delay(100);
    int startTime = millis();
    while (digitalRead(gpio_0) == LOW) {
      delay(50);
    }
    int endTime = millis();

    if ((endTime - startTime) > 10000) {
      // If key pressed for more than 10secs, reset all
      Serial.printf("Reset to factory.\n");
      RMakerFactoryReset(2);
    } else if ((endTime - startTime) > 3000) {
      Serial.printf("Reset Wi-Fi.\n");
      // If key pressed for more than 3secs, but less than 10, reset Wi-Fi
      RMakerWiFiReset(2);
    } else {
      // Toggle device state
      for (int i = 0; i < num_switch; i++) {
        switch_state[i] = !switch_state[i];
        digitalWrite(gpio_switches[i], switch_state[i] ? HIGH : LOW);
      }
      Serial.printf("Toggled switch states.\n");
      // If you want to update and report each switch, you can do so here:
      for (int i = 0; i < num_switch; i++) {
        if (switches[i]) {
          switches[i]->updateAndReportParam(ESP_RMAKER_DEF_POWER_NAME, switch_state[i]);
        }
      }
    }
  }
  delay(100);
}
