#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <HX711.h>
#include <ESP32Servo.h>

// ==========================================
// 1. CONFIGURATION RÉSEAU & MQTT
// ==========================================
constexpr char WIFI_SSID[]     = "CirkitWifi";
constexpr char WIFI_PASS[]     = "";
constexpr char MQTT_SERVER[]   = "broker.hivemq.com";
constexpr int  MQTT_PORT       = 1883;

constexpr char TOPIC_MESURES[] = "groupe13/ruche/1/mesures";
constexpr char TOPIC_VENTIL[]  = "groupe13/ruche/1/ventilateur";
constexpr char TOPIC_SERVO[]   = "groupe13/ruche/1/servo";
constexpr char TOPIC_ALERTE[]  = "groupe13/ruche/1/alerte";

WiFiClient espClient;
PubSubClient mqttClient(espClient);

// ==========================================
// 2. BROCHES MATÉRIELLES
// ==========================================
constexpr uint8_t PIN_DHT    = 15;
constexpr uint8_t PIN_DT     = 16;
constexpr uint8_t PIN_SCK    = 17;
constexpr uint8_t PIN_RELAIS = 12; // Active LOW : LOW = ON, HIGH = OFF
constexpr uint8_t PIN_SERVO  = 13;
constexpr uint8_t PIN_LED    = 14;

DHT dht(PIN_DHT, DHT22);
HX711 scale;
Servo monServo;

// ==========================================
// 3. SEUILS & CONSTANTES MÉTIER
// ==========================================
constexpr float TEMP_REF_MIN   = 20.0f;
constexpr float TEMP_REF_MAX   = 35.0f;
constexpr float HUM_REF_MAX    = 62.0f;
constexpr float POIDS_REF_KG   = 2.0f;
constexpr float POIDS_MAX_KG   = 5.0f;

constexpr float SEUIL_TEMP_ON  = 40.0f; // > 40°C : Ventilateur ON, Servo 90°
constexpr float SEUIL_TEMP_OFF = 38.0f; // < 38°C : Ventilateur OFF, Servo 0°
constexpr float SEUIL_BAISSE_KG = 0.5f;

constexpr float SCALE_FACTOR   = 429000.0f; // 429 counts/g -> kg

constexpr unsigned long INTERVALLE_MESURE_MS = 5000UL;
constexpr unsigned long FENETRE_1H_MS        = 3600000UL;
constexpr unsigned long INTERVALLE_LED_MS    = 500UL;
constexpr int MAX_HISTORIQUE                 = 720; // 1 mesure / 5s sur 1h

// ==========================================
// 4. VARIABLES D'ÉTAT & HISTORIQUE
// ==========================================
struct MesurePoids {
  unsigned long timestamp;
  float poids;
};

MesurePoids historiquePoids[MAX_HISTORIQUE];
int nbHistorique = 0;
bool alertePoidsActive = false;

unsigned long prevMillisMesure = 0;
unsigned long prevMillisLED    = 0;
bool etatLED = LOW;

// ==========================================
// 5. FONCTIONS UTILITAIRES & ACTIONNEURS
// ==========================================
const char* getEtatTemp(float t) {
  if (t < TEMP_REF_MIN)  return "Faible (<20C)";
  if (t <= TEMP_REF_MAX) return "Normal (20-35C)";
  if (t <= SEUIL_TEMP_ON) return "Eleve / Hysteresis (35-40C)";
  return "Critique (>40C)";
}

const char* getEtatHum(float h) {
  return (h <= HUM_REF_MAX) ? "Normal (<=62%)" : "Eleve (>62%)";
}

const char* getEtatPoids(float p) {
  if (alertePoidsActive) return "Alerte (-0.5kg/1h)";
  return (p < POIDS_REF_KG - SEUIL_BAISSE_KG) ? "Bas" : "Normal";
}

void commanderVentilateur(bool allumer) {
  digitalWrite(PIN_RELAIS, allumer ? LOW : HIGH);
  Serial.printf("   -> Ventilateur : %s\n", allumer ? "ON" : "OFF");
}

void commanderServo(int angle) {
  if (angle >= 0 && angle <= 90) {
    monServo.write(angle);
    Serial.printf("   -> Servo : %d degres\n", angle);
  } else {
    Serial.println("   -> Erreur : Angle Servo invalide (0-90)");
  }
}

// ==========================================
// 6. ANALYSE DU POIDS (FENÊTRE GLISSANTE 1H)
// ==========================================
void verifierBaissePoids(float poidsActuel, unsigned long maintenant) {
  // Nettoyage des mesures de plus d'1 heure
  int writeIdx = 0;
  for (int i = 0; i < nbHistorique; i++) {
    if (maintenant - historiquePoids[i].timestamp <= FENETRE_1H_MS) {
      historiquePoids[writeIdx++] = historiquePoids[i];
    }
  }
  nbHistorique = writeIdx;

  // Recherche du poids maximum sur la dernière heure
  float maxPoids1h = poidsActuel;
  for (int i = 0; i < nbHistorique; i++) {
    if (historiquePoids[i].poids > maxPoids1h) {
      maxPoids1h = historiquePoids[i].poids;
    }
  }

  float baisse = maxPoids1h - poidsActuel;

  if (baisse > SEUIL_BAISSE_KG) {
    if (!alertePoidsActive) {
      char alerteMsg[100];
      snprintf(alerteMsg, sizeof(alerteMsg), "Alerte poids : baisse de %.2f kg en moins d'1h", baisse);
      Serial.printf("   -> %s\n", alerteMsg);

      if (mqttClient.connected() && mqttClient.publish(TOPIC_ALERTE, alerteMsg)) {
        Serial.printf("MQTT Alerte publiee [%s]\n", TOPIC_ALERTE);
      }
    }
    alertePoidsActive = true;
  } else if (poidsActuel >= maxPoids1h - 0.05f) {
    alertePoidsActive = false;
  }

  // Ajout de la nouvelle mesure
  if (nbHistorique >= MAX_HISTORIQUE) {
    memmove(&historiquePoids[0], &historiquePoids[1], (MAX_HISTORIQUE - 1) * sizeof(MesurePoids));
    nbHistorique = MAX_HISTORIQUE - 1;
  }
  historiquePoids[nbHistorique++] = {maintenant, poidsActuel};
}

// ==========================================
// 7. GESTION WIFI & MQTT
// ==========================================
void connecterWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;

  Serial.print("\nConnexion Wi-Fi");
  WiFi.begin(WIFI_SSID, WIFI_PASS, 6);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.printf("\nWi-Fi connecte ! IP : %s\n", WiFi.localIP().toString().c_str());
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  char message[32];
  unsigned int copyLen = (length < sizeof(message) - 1) ? length : sizeof(message) - 1;
  memcpy(message, payload, copyLen);
  message[copyLen] = '\0';

  Serial.printf("\n[MQTT Recu] Topic: %s | Msg: %s\n", topic, message);

  if (strcmp(topic, TOPIC_VENTIL) == 0) {
    if (strcmp(message, "ON") == 0)       commanderVentilateur(true);
    else if (strcmp(message, "OFF") == 0) commanderVentilateur(false);
  } 
  else if (strcmp(topic, TOPIC_SERVO) == 0) {
    commanderServo(atoi(message));
  }
}

void connecterMQTT() {
  while (!mqttClient.connected()) {
    Serial.print("Connexion MQTT...");
    String clientId = "ESP32-SmartHive-G13-" + String(random(0, 9999));

    if (mqttClient.connect(clientId.c_str())) {
      Serial.println(" Connecte !");
      mqttClient.subscribe(TOPIC_VENTIL);
      mqttClient.subscribe(TOPIC_SERVO);
    } else {
      Serial.printf(" Echec (rc=%d), nouvel essai dans 2s...\n", mqttClient.state());
      delay(2000);
    }
  }
}

// ==========================================
// 8. SETUP & LOOP PRINCIPALE
// ==========================================
void setup() {
  Serial.begin(115200);

  // Initialisation actionneurs
  pinMode(PIN_RELAIS, OUTPUT);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_RELAIS, HIGH); // Ventilateur OFF
  digitalWrite(PIN_LED, LOW);     // LED OFF

  monServo.attach(PIN_SERVO);
  monServo.write(0);

  // Initialisation capteurs
  dht.begin();
  delay(2000); // Stabilisation DHT22

  scale.begin(PIN_DT, PIN_SCK);
  scale.set_scale(SCALE_FACTOR);
  scale.tare();

  // Initialisation réseau
  connecterWiFi();
  mqttClient.setServer(MQTT_SERVER, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);

  Serial.println("SmartHive Groupe 13 pret !");
}

void loop() {
  connecterWiFi();
  if (!mqttClient.connected()) connecterMQTT();
  mqttClient.loop();

  unsigned long maintenant = millis();

  // 1. Cycle de mesure et régulation (toutes les 5s)
  if (maintenant - prevMillisMesure >= INTERVALLE_MESURE_MS) {
    prevMillisMesure = maintenant;

    float hum  = dht.readHumidity();
    float temp = dht.readTemperature();

    if (isnan(hum) || isnan(temp)) {
      Serial.println("Erreur lecture DHT22");
    } else if (!scale.is_ready()) {
      Serial.println("Erreur : HX711 ne repond pas");
    } else {
      float poids = constrain(scale.get_units(5), 0.0f, POIDS_MAX_KG);
      verifierBaissePoids(poids, maintenant);

      Serial.printf("Temp: %.1f C (%s) | Hum: %.1f %% (%s) | Poids: %.2f kg (%s)\n",
                    temp, getEtatTemp(temp), hum, getEtatHum(hum), poids, getEtatPoids(poids));

      // Régulation thermique automatique
      if (temp > SEUIL_TEMP_ON) {
        commanderVentilateur(true);
        commanderServo(90);
      } else if (temp < SEUIL_TEMP_OFF) {
        commanderVentilateur(false);
        commanderServo(0);
      }

      // Envoi des données JSON
      char payloadJSON[128];
      snprintf(payloadJSON, sizeof(payloadJSON), "{\"temp\":%.1f,\"hum\":%.1f,\"poids\":%.2f}", temp, hum, poids);

      if (mqttClient.publish(TOPIC_MESURES, payloadJSON)) {
        Serial.printf("MQTT Publie [%s] : %s\n", TOPIC_MESURES, payloadJSON);
      } else {
        Serial.println("Erreur publication MQTT !");
      }
    }
  }

  // 2. Clignotement non-bloquant de la LED d'alerte
  if (alertePoidsActive) {
    if (maintenant - prevMillisLED >= INTERVALLE_LED_MS) {
      prevMillisLED = maintenant;
      etatLED = !etatLED;
      digitalWrite(PIN_LED, etatLED);
    }
  } else if (etatLED != LOW) {
    etatLED = LOW;
    digitalWrite(PIN_LED, LOW);
  }
}