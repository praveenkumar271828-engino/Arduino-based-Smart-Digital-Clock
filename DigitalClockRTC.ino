#include <MD_Parola.h>
#include <MD_MAX72XX.h>
#include <SPI.h>
#include <Wire.h>
#include <RTClib.h>
#include <Adafruit_SHT31.h>
#include <avr/wdt.h>

#define HARDWARE_TYPE MD_MAX72XX::FC16_HW
#define MAX_DEVICES 8

#define DATA_PIN 11
#define CLK_PIN 13
#define CS_PIN 10

#define BUZZER_PIN 2

bool chimeActive = false;
bool buzzerOn = false;

int beepsRemaining = 0;

unsigned long buzzerTimer = 0;

unsigned long beepOnTime = 200;
unsigned long beepGapTime = 800;

int lastChimeHour = -1;
bool midnightDone = false;

float roomTemp = 0;
float roomHum = 0;

unsigned long lastSensorRead = 0;

uint8_t currentBrightness = 255;

MD_Parola P = MD_Parola(HARDWARE_TYPE, DATA_PIN, CLK_PIN, CS_PIN, MAX_DEVICES);

RTC_DS3231 rtc;
Adafruit_SHT31 sht31 = Adafruit_SHT31();

char scrollMsg[100];
char timeStr[15];

const char *days[] =
{
  "SUN","MON","TUE","WED",
  "THU","FRI","SAT"
};

const char *months[] =
{
  "January","February","March","April",
  "May","June","July","August",
  "September","October","November","December"
};

void startHourChime()
{
  beepsRemaining = 2;

  beepOnTime = 130;
  beepGapTime = 220;

  chimeActive = true;
  buzzerOn = false;
}

void startMidnightChime()
{
  beepsRemaining = 3;

  beepOnTime = 200;
  beepGapTime = 500;

  chimeActive = true;
  buzzerOn = false;
}


void startStartupChime()
{
  beepsRemaining = 1;

  beepOnTime = 150;
  beepGapTime = 0;

  chimeActive = true;
  buzzerOn = false;
}

void updateBuzzer()
{
  if (!chimeActive) return;

  unsigned long nowMs = millis();

  if (!buzzerOn)
  {
    if (nowMs - buzzerTimer >= beepGapTime)
    {
      digitalWrite(BUZZER_PIN, HIGH);

      buzzerOn = true;
      buzzerTimer = nowMs;
    }
  }
  else
  {
    if (nowMs - buzzerTimer >= beepOnTime)
    {
      digitalWrite(BUZZER_PIN, LOW);

      buzzerOn = false;
      buzzerTimer = nowMs;

      beepsRemaining--;

      if (beepsRemaining <= 0)
      {
        chimeActive = false;
      }
    }
  }
}

void updateBrightness(DateTime now)
{
  uint8_t newBrightness;

  if (now.hour() >= 7 && now.hour() < 9)
  {
    newBrightness = 3;   // Morning
  }
  else if (now.hour() >= 9 && now.hour() < 17)
  {
    newBrightness = 6;  // Day
  }
  else if (now.hour() >= 17 && now.hour() < 19)
  {
    newBrightness = 4;   // Evening
  }
  else if (now.hour() >= 19 && now.hour() < 21)
  {
    newBrightness = 2;   // Late evening
  }
  else
  {
    newBrightness = 1;   // Night
  }

  if (newBrightness != currentBrightness)
  {
    P.setIntensity(newBrightness);
    currentBrightness = newBrightness;
  }
}

void setup()
{
  wdt_disable();
  wdt_enable(WDTO_8S);

  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  Wire.begin();

  if (!rtc.begin())
 {
   while (1)
   {
     digitalWrite(BUZZER_PIN, HIGH);
     delay(100);
     digitalWrite(BUZZER_PIN, LOW);
     delay(900);
   }
 }
  
  if (!sht31.begin(0x44))
 {
   while (1)
   {
     digitalWrite(BUZZER_PIN, HIGH);
     delay(100);
     digitalWrite(BUZZER_PIN, LOW);
     delay(100);

     digitalWrite(BUZZER_PIN, HIGH);
     delay(100);
     digitalWrite(BUZZER_PIN, LOW);
     delay(1000);
   }
 }

  P.begin(2);

  P.setZone(0, 4, 7);   // Left display (scrolling info)
  P.setZone(1, 0, 3);   // Right display (clock)

  P.setIntensity(5);
  P.displayClear();

  roomTemp = sht31.readTemperature();
  roomHum  = sht31.readHumidity();
  
  startStartupChime();
  //rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
}

void loop()
{
  wdt_reset();

  static uint32_t lastClockUpdate = 0;

  DateTime now = rtc.now();

  updateBrightness(now);

  if (millis() - lastSensorRead >= 30000UL)
 {
   lastSensorRead = millis();

   float t = sht31.readTemperature();
   float h = sht31.readHumidity();

   if (!isnan(t) && !isnan(h))
   {
     roomTemp = t;
     roomHum = h;
   }
 }

  // Update clock every second
  if (millis() - lastClockUpdate >= 1000)
  {
    lastClockUpdate = millis();

    int hour12 = now.hour() % 12;
    if (hour12 == 0) hour12 = 12;

    bool blink = (now.second() % 2);

    snprintf(timeStr, sizeof(timeStr),
            "%02d%c%02d",
            hour12,
            blink ? ':' : ' ',
            now.minute());

    P.displayZoneText(
      1,
      timeStr,
      PA_CENTER,
      0,
      0,
      PA_PRINT,
      PA_NO_EFFECT);
  }

  // Update scrolling text when previous scroll finishes
  if (P.getZoneStatus(0))
  {
    int temp = roomTemp;
    int hum  = roomHum;

    snprintf(scrollMsg, sizeof(scrollMsg),
            "Temp-%dc Humidity-%d%%  %02d-%s-%04d %s %02d",
            temp,
            hum,
            now.day(),
            months[now.month() - 1],
            now.year(),
            days[now.dayOfTheWeek()],
            now.day());

    P.displayZoneText(
      0,
      scrollMsg,
      PA_CENTER,
      115,
      15000,
      PA_SCROLL_LEFT,
      PA_SCROLL_LEFT);

    P.displayReset(0);
  }

  P.displayAnimate();

  // Daytime hourly chime
if (now.minute() == 0 &&
    now.second() == 0 &&
    now.hour() >= 7 &&
    now.hour() <= 21 &&
    lastChimeHour != now.hour())
{
  startHourChime();
  lastChimeHour = now.hour();
}

if (now.minute() != 0)
{
  lastChimeHour = -1;
}

// Midnight chime
if (now.hour() == 0 &&
    now.minute() == 0 &&
    now.second() == 0 &&
    !midnightDone)
{
  startMidnightChime();
  midnightDone = true;
}

if (now.hour() != 0 || now.minute() != 0)
{
  midnightDone = false;
}

updateBuzzer();

}