#include <WiFi.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <time.h>


// Hardware & Display Configuration
constexpr uint8_t SCREEN_WIDTH  = 128;
constexpr uint8_t SCREEN_HEIGHT = 64;
constexpr uint8_t OLED_I2C_ADDR = 0x3C;

constexpr uint8_t PIN_BUZZER   = 18;
constexpr uint8_t PIN_BTN_MODE = 19;
constexpr uint8_t PIN_BTN_UP   = 17;
constexpr uint8_t PIN_BTN_DOWN = 16;


// Network & Timezone (Portugal - WET/WEST)
constexpr char WIFI_SSID[]     = "Wokwi-GUEST";
constexpr char WIFI_PASSWORD[] = "";
constexpr int  WIFI_CHANNEL    = 6;
constexpr char NTP_SERVER[]    = "pool.ntp.org";
constexpr char TIMEZONE_RULE[] = "WET0WEST,M3.5.0/1,M10.5.0";


// Timing & Audio Constants
constexpr unsigned long DEBOUNCE_MS        = 30;
constexpr unsigned long LONG_PRESS_MS      = 1000;
constexpr unsigned long ADJUST_REPEAT_MS   = 200;
constexpr unsigned long DISPLAY_REFRESH_MS = 50;   // 20 Hz UI refresh
constexpr unsigned long ALARM_TOGGLE_MS    = 1000; // 1 Hz tone/invert cadence

constexpr uint16_t TONE_FEEDBACK_HZ   = 1000;
constexpr uint16_t TONE_FEEDBACK_MS   = 100;
constexpr uint16_t TONE_ALARM_LOW_HZ  = 1000;
constexpr uint16_t TONE_ALARM_HIGH_HZ = 1500;


// Finite State Machine & Data Structures
enum class SystemState : uint8_t {
  CLOCK,
  SET_HOUR,
  SET_MINUTE,
  RINGING
};

struct AlarmConfig {
  uint8_t hour = 7;
  uint8_t minute = 0;
  int8_t  lastTriggeredMinute = -1;
};


// Global State
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

SystemState currentState = SystemState::CLOCK;
AlarmConfig alarmConfig;

bool isDisplayOn  = true;
bool wasDisplayOn = true;

// Mode button debounce & press tracking
bool          modeBtnLastRaw          = HIGH;
bool          modeBtnStableState      = HIGH;
bool          longPressHandled        = false;
unsigned long modeBtnLastDebounceTime = 0;
unsigned long modeBtnPressStartTime   = 0;

// Adjust buttons timing
unsigned long lastUpPressTime   = 0;
unsigned long lastDownPressTime = 0;

// Periodic task timers
unsigned long lastDisplayUpdateTime = 0;
unsigned long lastAlarmToggleTime   = 0;
bool          alarmToneHighState    = false;


// Function Prototypes
void handleModeButton(unsigned long now);
void onModeShortPress();
void handleAdjustButtons(unsigned long now);
void checkAlarmTrigger(const struct tm& timeInfo, bool isTimeValid, unsigned long now);
void updateAlarmFeedback(unsigned long now);
void stopAlarm();
void updateDisplay(const struct tm& timeInfo, bool isTimeValid, unsigned long now);
void renderClockScreen(const struct tm& timeInfo, bool isTimeValid);
void renderConfigScreen();
void renderRingingScreen(const struct tm& timeInfo, bool isTimeValid);


// Setup
void setup() {
  Serial.begin(115200);

  pinMode(PIN_BTN_MODE, INPUT_PULLUP);
  pinMode(PIN_BTN_UP, INPUT_PULLUP);
  pinMode(PIN_BTN_DOWN, INPUT_PULLUP);
  pinMode(PIN_BUZZER, OUTPUT);

  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDR)) {
    Serial.println("[ERROR] SSD1306 OLED initialization failed.");
    while (true) {
      delay(1000);
    }
  }

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(10, 28);
  display.println("Connecting Wi-Fi...");
  display.display();

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD, WIFI_CHANNEL);
  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
  }

  configTime(0, 0, NTP_SERVER);
  setenv("TZ", TIMEZONE_RULE, 1);
  tzset();
}


// Main Loop (Non-Blocking)
void loop() {
  const unsigned long now = millis();

  struct tm timeInfo;
  const bool isTimeValid = getLocalTime(&timeInfo, 10);

  handleModeButton(now);
  handleAdjustButtons(now);
  checkAlarmTrigger(timeInfo, isTimeValid, now);
  updateAlarmFeedback(now);
  updateDisplay(timeInfo, isTimeValid, now);
}


// Input Handling
void handleModeButton(unsigned long now) {
  const bool rawReading = digitalRead(PIN_BTN_MODE);

  if (rawReading != modeBtnLastRaw) {
    modeBtnLastDebounceTime = now;
    modeBtnLastRaw = rawReading;
  }

  if ((now - modeBtnLastDebounceTime) < DEBOUNCE_MS) {
    return;
  }

  // Falling edge: Button pressed (Active LOW)
  if (rawReading == LOW && modeBtnStableState == HIGH) {
    modeBtnPressStartTime = now;
    longPressHandled = false;
  }

  // Long press detection: Toggle OLED power (disabled while alarm is ringing)
  if (rawReading == LOW && !longPressHandled && currentState != SystemState::RINGING) {
    if ((now - modeBtnPressStartTime) >= LONG_PRESS_MS) {
      isDisplayOn = !isDisplayOn;
      longPressHandled = true;
      tone(PIN_BUZZER, TONE_FEEDBACK_HZ, TONE_FEEDBACK_MS);
    }
  }

  // Rising edge: Button released
  if (rawReading == HIGH && modeBtnStableState == LOW) {
    if (!longPressHandled) {
      onModeShortPress();
    }
  }

  modeBtnStableState = rawReading;
}

void onModeShortPress() {
  if (currentState == SystemState::RINGING) {
    stopAlarm();
    return;
  }

  if (!isDisplayOn) {
    isDisplayOn = true;
    return;
  }

  switch (currentState) {
    case SystemState::CLOCK:
      currentState = SystemState::SET_HOUR;
      break;
    case SystemState::SET_HOUR:
      currentState = SystemState::SET_MINUTE;
      break;
    case SystemState::SET_MINUTE:
      currentState = SystemState::CLOCK;
      break;
    case SystemState::RINGING:
      break;
  }
}

void handleAdjustButtons(unsigned long now) {
  const bool inConfigMode = (currentState == SystemState::SET_HOUR ||
                             currentState == SystemState::SET_MINUTE);

  if (!inConfigMode || !isDisplayOn) {
    return;
  }

  if (digitalRead(PIN_BTN_UP) == LOW && (now - lastUpPressTime) >= ADJUST_REPEAT_MS) {
    if (currentState == SystemState::SET_HOUR) {
      alarmConfig.hour = (alarmConfig.hour + 1) % 24;
    } else {
      alarmConfig.minute = (alarmConfig.minute + 1) % 60;
    }
    lastUpPressTime = now;
  }

  if (digitalRead(PIN_BTN_DOWN) == LOW && (now - lastDownPressTime) >= ADJUST_REPEAT_MS) {
    if (currentState == SystemState::SET_HOUR) {
      alarmConfig.hour = (alarmConfig.hour + 23) % 24;
    } else {
      alarmConfig.minute = (alarmConfig.minute + 59) % 60;
    }
    lastDownPressTime = now;
  }
}


// Alarm Logic
void checkAlarmTrigger(const struct tm& timeInfo, bool isTimeValid, unsigned long now) {
  if (!isTimeValid) {
    return;
  }

  if (currentState == SystemState::CLOCK &&
      timeInfo.tm_hour == alarmConfig.hour &&
      timeInfo.tm_min == alarmConfig.minute &&
      alarmConfig.lastTriggeredMinute != alarmConfig.minute) {
    currentState = SystemState::RINGING;
    isDisplayOn = true;
    alarmConfig.lastTriggeredMinute = alarmConfig.minute;
    alarmToneHighState = false;
    lastAlarmToggleTime = now - ALARM_TOGGLE_MS; // Trigger audio immediately
  }

  if (timeInfo.tm_min != alarmConfig.minute) {
    alarmConfig.lastTriggeredMinute = -1;
  }
}

void updateAlarmFeedback(unsigned long now) {
  if (currentState != SystemState::RINGING) {
    return;
  }

  if ((now - lastAlarmToggleTime) >= ALARM_TOGGLE_MS) {
    alarmToneHighState = !alarmToneHighState;
    tone(PIN_BUZZER, alarmToneHighState ? TONE_ALARM_HIGH_HZ : TONE_ALARM_LOW_HZ);
    display.invertDisplay(alarmToneHighState);
    lastAlarmToggleTime = now;
  }
}

void stopAlarm() {
  noTone(PIN_BUZZER);
  display.invertDisplay(false);
  currentState = SystemState::CLOCK;
}


// OLED Rendering
void updateDisplay(const struct tm& timeInfo, bool isTimeValid, unsigned long now) {
  if ((now - lastDisplayUpdateTime) < DISPLAY_REFRESH_MS) {
    return;
  }
  lastDisplayUpdateTime = now;

  if (!isDisplayOn) {
    if (wasDisplayOn) {
      display.invertDisplay(false);
      display.clearDisplay();
      display.display();
      wasDisplayOn = false;
    }
    return;
  }

  wasDisplayOn = true;
  display.clearDisplay();
  display.drawRoundRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, 4, SSD1306_WHITE);

  switch (currentState) {
    case SystemState::RINGING:
      renderRingingScreen(timeInfo, isTimeValid);
      break;
    case SystemState::SET_HOUR:
    case SystemState::SET_MINUTE:
      renderConfigScreen();
      break;
    case SystemState::CLOCK:
      renderClockScreen(timeInfo, isTimeValid);
      break;
  }

  display.display();
}

void renderClockScreen(const struct tm& timeInfo, bool isTimeValid) {
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(28, 5);
  display.printf("Alarm: %02u:%02u", alarmConfig.hour, alarmConfig.minute);

  if (isTimeValid) {
    display.setTextSize(2);
    display.setCursor(16, 20);
    display.printf("%02d:%02d:%02d", timeInfo.tm_hour, timeInfo.tm_min, timeInfo.tm_sec);

    display.setTextSize(1);
    display.setCursor(34, 44);
    display.printf("%02d/%02d/%04d", timeInfo.tm_mday, timeInfo.tm_mon + 1, timeInfo.tm_year + 1900);
  } else {
    display.setTextSize(1);
    display.setCursor(22, 28);
    display.print("Syncing NTP...");
  }
}

void renderConfigScreen() {
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(37, 10);
  display.print("SET ALARM");

  display.setTextSize(2);
  display.setCursor(34, 30);

  if (currentState == SystemState::SET_HOUR) {
    display.setTextColor(SSD1306_BLACK, SSD1306_WHITE);
  }
  display.printf("%02u", alarmConfig.hour);
  display.setTextColor(SSD1306_WHITE);

  display.print(":");

  if (currentState == SystemState::SET_MINUTE) {
    display.setTextColor(SSD1306_BLACK, SSD1306_WHITE);
  }
  display.printf("%02u", alarmConfig.minute);
  display.setTextColor(SSD1306_WHITE);
}

void renderRingingScreen(const struct tm& timeInfo, bool isTimeValid) {
  display.setTextSize(2);
  display.setTextColor(SSD1306_WHITE);

  if (isTimeValid) {
    display.setCursor(16, 14);
    display.printf("%02d:%02d:%02d", timeInfo.tm_hour, timeInfo.tm_min, timeInfo.tm_sec);
  }

  display.setCursor(16, 40);
  display.print("WAKE UP!");
}