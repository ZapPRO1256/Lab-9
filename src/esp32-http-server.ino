#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <WebServer.h>

// ------------------- TFT -------------------
#define TFT_DC 2
#define TFT_CS 15
Adafruit_ILI9341 tft = Adafruit_ILI9341(TFT_CS, TFT_DC);

// ------------------- Pins -------------------
#define POT_PIN 35
#define TRIG_PIN 27
#define ECHO_PIN 14

// ------------------- WiFi -------------------
const char* SSID = "Wokwi-GUEST";
const char* PASSWORD = "";

// ------------------- OpenAI API -------------------
const char* openaiApiKey = "b453666eb3d04c1fa7c608375d88f7fc"; 
String eco_score = "N/A";

// ------------------- Web Server -------------------
WebServer server(80);

// ------------------- Data Buffers -------------------
const int MAX_HISTORY = 10;
int speedHistory[MAX_HISTORY];
long distanceHistory[MAX_HISTORY];
int ecoHistory[MAX_HISTORY];
int dataIndex = 0;

// ------------------- Sensors -------------------
int getSpeed() {
  int potValue = analogRead(POT_PIN);
  return map(potValue, 0, 4095, 0, 180); // швидкість 0–180 км/год
}

long getDistance() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  long duration = pulseIn(ECHO_PIN, HIGH, 30000); // таймаут ~30мс
  long distance = duration * 0.034 / 2; // см
  return distance;
}

// ------------------- GPT Request -------------------
void requestEcoScore(int speed, long distance) {
  DynamicJsonDocument jsonDocument(2048);
  jsonDocument["model"] = "gpt-3.5-turbo";

  JsonArray messages = jsonDocument.createNestedArray("messages");

  JsonObject sys = messages.createNestedObject();
  sys["role"] = "system";
  sys["content"] = "You are an eco-driving assistant. Analyze driving data (speed, distance) and return eco_score 0..100 (only the number). RETURN ONLY ECO SCORE, for example: 40";

  JsonObject usr = messages.createNestedObject();
  usr["role"] = "user";
  usr["content"] = "Speed: " + String(speed) + " km/h\nDistance: " + String(distance) + " cm";

  HTTPClient http;
  String apiUrl = "https://artificialintelligence.openai.azure.com/openai/deployments/test/chat/completions?api-version=2023-05-15";
  http.begin(apiUrl);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("api-key", openaiApiKey);

  String body;
  serializeJson(jsonDocument, body);

  int httpCode = http.POST(body);
  if (httpCode == 200) {
    String response = http.getString();
    DynamicJsonDocument resDoc(8192);
    deserializeJson(resDoc, response);

    eco_score = resDoc["choices"][0]["message"]["content"].as<String>();
    eco_score.trim();

    Serial.println("eco_score: " + eco_score);
  } else {
    eco_score = "Failed:" + String(httpCode);
    Serial.println("HTTP error: " + String(httpCode));
  }
  http.end();
}

// ------------------- Web Server -------------------
void handleRoot() {
  String html = "<!DOCTYPE html><html><head><meta charset='utf-8'><title>Car Computer</title>"
                "<script src='https://cdn.jsdelivr.net/npm/chart.js'></script></head><body>"
                "<h2>Car Computer Data</h2>"
                "<canvas id='chart' width='400' height='200'></canvas>"
                "<script>"
                "const labels = [";
  for (int i = 0; i < MAX_HISTORY; i++) {
    html += "'" + String(i+1) + "'";
    if (i < MAX_HISTORY-1) html += ",";
  }
  html += "];";

  html += "const data = { labels: labels, datasets: ["
          "{ label: 'Speed (km/h)', borderColor: 'blue', fill:false, data:[";
  for (int i = 0; i < MAX_HISTORY; i++) {
    html += String(speedHistory[i]);
    if (i < MAX_HISTORY-1) html += ",";
  }
  html += "]},"
          "{ label: 'Distance (cm)', borderColor: 'orange', fill:false, data:[";
  for (int i = 0; i < MAX_HISTORY; i++) {
    html += String(distanceHistory[i]);
    if (i < MAX_HISTORY-1) html += ",";
  }
  html += "]},"
          "{ label: 'Eco Score', borderColor: 'green', fill:false, data:[";
  for (int i = 0; i < MAX_HISTORY; i++) {
    html += String(ecoHistory[i]);
    if (i < MAX_HISTORY-1) html += ",";
  }
  html += "]} ]};";

  html += "new Chart(document.getElementById('chart'), { type:'line', data:data });"
          "</script></body></html>";

  server.send(200, "text/html", html);
}

// ------------------- SETUP -------------------
void setup() {
  Serial.begin(115200);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  tft.begin();
  tft.setRotation(1);
  tft.fillScreen(ILI9341_BLACK);

  tft.setTextColor(ILI9341_GREEN);
  tft.setTextSize(2);
  tft.setCursor(0,0);
  tft.println("Connecting WiFi...");

  WiFi.begin(SSID, PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  tft.println("Connected!");

  server.on("/", handleRoot);
  server.begin();
  Serial.println("Web server started");
}

// ------------------- LOOP -------------------
unsigned long lastRequest = 0;

void loop() {
  int speed = getSpeed();
  long distance = getDistance();

  // refresh eco_score кожні 10 секунд
  if (millis() - lastRequest > 10000 && WiFi.status() == WL_CONNECTED) {
    requestEcoScore(speed, distance);
    lastRequest = millis();
  }

  // ---- Зберігаємо в історію ----
  speedHistory[dataIndex] = speed;
  distanceHistory[dataIndex] = distance;
  int ecoVal = eco_score.toInt();
  ecoHistory[dataIndex] = ecoVal > 0 ? ecoVal : 0;

  dataIndex = (dataIndex + 1) % MAX_HISTORY;

  // ---- TFT ----
  tft.fillScreen(ILI9341_BLACK);
  tft.setCursor(0,0);
  tft.setTextColor(ILI9341_WHITE); tft.setTextSize(2);
  tft.println("Car Computer");

  tft.setTextColor(ILI9341_CYAN);
  tft.println("Speed: " + String(speed) + " km/h");

  tft.setTextColor(ILI9341_YELLOW);
  tft.println("Distance: " + String(distance) + " cm");

  tft.setTextColor(ILI9341_GREEN);
  tft.println("Eco Score: " + eco_score);

  server.handleClient();
  delay(1000);
}
