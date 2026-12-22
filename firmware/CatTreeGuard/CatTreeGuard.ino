// Cat Tree Guard - Arduino UNO R4 WiFi + Modulino nodes.
// Detects cat motion/vibration near an artificial tree, fires a fan+strobe+chirp
// burst, logs each detection, and serves a JSON API for the web UI.
// Serial Monitor: 115200 baud.
#include <Arduino_Modulino.h>
#include <WiFiS3.h>
#include "secrets.h"  // copy secrets.h.example -> secrets.h

const int FAN_PIN = 7;               // relay / N-MOSFET module input
const unsigned long BURST_MS = 2500;
const unsigned long COOLDOWN_MS = 6000;
const float TUG_G = 0.35f;           // change in acceleration (g) that counts as a tug
const int MIN_CM = 15, MAX_CM = 95;

enum Mode { FULL = 0, SILENT = 1, NIGHT = 2 };
const char* MODE_NAMES[] = {"full", "silent", "night"};

ModulinoDistance distance;
ModulinoMovement movement;
ModulinoKnob knob;
ModulinoButtons buttons;
ModulinoPixels pixels;
ModulinoBuzzer buzzer;
WiFiServer server(80);

struct Event { unsigned long id; unsigned long t; char kind[8]; int value; };
const int LOG_SIZE = 30;
Event logBuf[LOG_SIZE];
unsigned long eventCount = 0;

bool armed = true;
Mode mode = FULL;
int thresholdCm = 50;
int distanceCm = -1;
float vibration = 0;
bool bursting = false;
unsigned long burstStart = 0, lastBurstEnd = 0;
float lastMag = 1.0f;
int lastKnob = 0;

void logEvent(const char* kind, int value) {
  Event& e = logBuf[eventCount % LOG_SIZE];
  e.id = ++eventCount;
  e.t = millis();
  strncpy(e.kind, kind, sizeof(e.kind) - 1);
  e.kind[sizeof(e.kind) - 1] = 0;
  e.value = value;
}

void startBurst(const char* why, int value) {
  logEvent(why, value);
  bursting = true;
  burstStart = millis();
  if (mode != SILENT) digitalWrite(FAN_PIN, HIGH);
  if (mode == FULL) buzzer.tone(2400, 300);
}

void updateBurst() {
  if (!bursting) return;
  unsigned long dt = millis() - burstStart;
  if (mode != NIGHT) {
    bool on = (dt / 100) % 2 == 0;
    for (int i = 0; i < 8; i++) pixels.set(i, on ? ModulinoColor(255, 255, 255) : ModulinoColor(0, 0, 0), 20);
    pixels.show();
  }
  if (dt >= BURST_MS) {
    bursting = false;
    lastBurstEnd = millis();
    digitalWrite(FAN_PIN, LOW);
    for (int i = 0; i < 8; i++) pixels.clear(i);
    pixels.show();
  }
}

void readSensors() {
  if (distance.available()) distanceCm = (int)(distance.get() / 10.0f);  // sensor reports mm
  if (movement.update()) {
    float mag = sqrtf(sq(movement.getX()) + sq(movement.getY()) + sq(movement.getZ()));
    vibration = fabsf(mag - lastMag);
    lastMag = mag;
  }
}

void handleInputs() {
  int k = knob.get();
  if (k != lastKnob) {  // only follow the knob when it actually turns
    lastKnob = k;
    thresholdCm = constrain(k, MIN_CM, MAX_CM);
  }
  if (buttons.update()) {
    if (buttons.isPressed('A')) { armed = !armed; logEvent(armed ? "arm" : "disarm", 0); }
    if (buttons.isPressed('B')) startBurst("test", 0);
    if (buttons.isPressed('C')) { mode = (Mode)((mode + 1) % 3); logEvent(MODE_NAMES[mode], 0); }
  }
}

void detect() {
  if (bursting || !armed || millis() - lastBurstEnd < COOLDOWN_MS) return;
  if (distanceCm > 0 && distanceCm < thresholdCm) startBurst("motion", distanceCm);
  else if (vibration > TUG_G) startBurst("tug", (int)(vibration * 100));
}

void sendJson(WiFiClient& c, const String& body) {
  c.println("HTTP/1.1 200 OK");
  c.println("Content-Type: application/json");
  c.println("Access-Control-Allow-Origin: *");
  c.println("Connection: close");
  c.print("Content-Length: ");
  c.println(body.length());
  c.println();
  c.print(body);
}

String statusJson() {
  String s = "{\"armed\":";
  s += armed ? "true" : "false";
  s += ",\"mode\":\""; s += MODE_NAMES[mode];
  s += "\",\"threshold_cm\":"; s += thresholdCm;
  s += ",\"distance_cm\":"; s += distanceCm;
  s += ",\"vibration\":"; s += String(vibration, 2);
  s += ",\"bursting\":"; s += bursting ? "true" : "false";
  s += ",\"uptime_ms\":"; s += millis();
  s += ",\"events\":[";
  unsigned long first = eventCount > LOG_SIZE ? eventCount - LOG_SIZE : 0;
  for (unsigned long i = first; i < eventCount; i++) {
    Event& e = logBuf[i % LOG_SIZE];
    if (i > first) s += ",";
    s += "{\"id\":"; s += e.id;
    s += ",\"t\":"; s += e.t;
    s += ",\"kind\":\""; s += e.kind;
    s += "\",\"value\":"; s += e.value; s += "}";
  }
  s += "]}";
  return s;
}

// Tiny page served over http:// that loads the full UI from GitHub Pages.
// An https page cannot call http://<arduino-ip>, but an http page can load https content.
void sendLoader(WiFiClient& c) {
  String body = F("<!doctype html><meta name=viewport content='width=device-width,initial-scale=1'>"
                  "<body style='font:16px sans-serif;background:#111;color:#eee'>Loading Cat Tree Guard...<script>"
                  "fetch('" UI_URL "').then(r=>r.text()).then(t=>{document.open();document.write(t);document.close();})"
                  ".catch(e=>document.body.textContent='Could not load UI: '+e);</script>");
  c.println("HTTP/1.1 200 OK");
  c.println("Content-Type: text/html");
  c.println("Connection: close");
  c.print("Content-Length: ");
  c.println(body.length());
  c.println();
  c.print(body);
}

String queryParam(const String& line, const char* key) {
  int i = line.indexOf(String(key) + "=");
  if (i < 0) return "";
  i += strlen(key) + 1;
  int e = line.indexOf('&', i);
  int sp = line.indexOf(' ', i);
  if (e < 0 || (sp >= 0 && sp < e)) e = sp;
  return line.substring(i, e);
}

void handleClient() {
  WiFiClient c = server.available();
  if (!c) return;
  unsigned long t0 = millis();
  while (!c.available() && millis() - t0 < 500) {}
  String line = c.readStringUntil('\n');
  while (c.available()) c.read();
  if (line.startsWith("OPTIONS")) {
    c.println("HTTP/1.1 204 No Content");
    c.println("Access-Control-Allow-Origin: *");
    c.println("Access-Control-Allow-Private-Network: true");
    c.println("Connection: close");
    c.println();
  } else if (line.indexOf("/api/arm") >= 0) {
    armed = queryParam(line, "on") == "1";
    logEvent(armed ? "arm" : "disarm", 0);
    sendJson(c, statusJson());
  } else if (line.indexOf("/api/mode") >= 0) {
    mode = (Mode)constrain(queryParam(line, "m").toInt(), 0, 2);
    logEvent(MODE_NAMES[mode], 0);
    sendJson(c, statusJson());
  } else if (line.indexOf("/api/threshold") >= 0) {
    thresholdCm = constrain(queryParam(line, "cm").toInt(), MIN_CM, MAX_CM);
    sendJson(c, statusJson());
  } else if (line.indexOf("/api/test") >= 0) {
    startBurst("test", 0);
    sendJson(c, statusJson());
  } else if (line.indexOf("/api/status") >= 0) {
    sendJson(c, statusJson());
  } else {
    sendLoader(c);
  }
  c.stop();
}

void setup() {
  Serial.begin(115200);
  pinMode(FAN_PIN, OUTPUT);
  digitalWrite(FAN_PIN, LOW);
  Modulino.begin();
  distance.begin();
  movement.begin();
  knob.begin();
  knob.set(thresholdCm);
  lastKnob = thresholdCm;
  buttons.begin();
  pixels.begin();
  buzzer.begin();

  Serial.print("Connecting to WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  server.begin();
  Serial.println();
  Serial.print("Open http://");
  Serial.println(WiFi.localIP());
  logEvent("boot", 0);
}

void loop() {
  readSensors();
  handleInputs();
  detect();
  updateBurst();
  handleClient();
}
