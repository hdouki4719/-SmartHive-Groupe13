// =====================================================================
//  SmartHive - Groupe 13 - ESP32 - version v4 (TLS + securite)
// =====================================================================
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include "DHT.h"
#include "HX711.h"
#include <ESP32Servo.h>
#include <time.h>
#include <math.h>
#include <string.h>

// ---------------------------------------------------------------------
// 1. IDENTIFIANTS (ne jamais ecrire le vrai mot de passe dans la version Git)
// ---------------------------------------------------------------------
#if __has_include("secrets.h")
  #include "secrets.h"            // definit WIFI_SSID, WIFI_PASSWORD, MQTT_USER, MQTT_PASSWORD
#else
  #define WIFI_SSID      "CirkitWifi"
  #define WIFI_PASSWORD  ""
  #define MQTT_USER      "esp32"
  #define MQTT_PASSWORD  "ESP32-27"
#endif

const char* ssid          = WIFI_SSID;
const char* password      = WIFI_PASSWORD;

// ---------------------------------------------------------------------
// 2. BROKER EMQX CLOUD SERVERLESS (TLS obligatoire)
// ---------------------------------------------------------------------
const char* mqtt_server   = "bbe7745d.ala.eu-central-1.emqxsl.com";   // nom exact (SNI)
const int   mqtt_port     = 8883;
const char* mqtt_user     = MQTT_USER;
const char* mqtt_password = MQTT_PASSWORD;

const char* topicMesures     = "groupe13/ruche/1/mesures";
const char* topicVentilateur = "groupe13/ruche/1/ventilateur";
const char* topicServo       = "groupe13/ruche/1/servo";
const char* topicAlerte      = "groupe13/ruche/1/alerte";

// Certificat CA public : DigiCert Global Root G2 (verifie, empreinte SHA-256 CB:3C:CB:B7...CB:5F)
const char* root_ca = R"EOF(
-----BEGIN CERTIFICATE-----
MIIDjjCCAnagAwIBAgIQAzrx5qcRqaC7KGSxHQn65TANBgkqhkiG9w0BAQsFADBh
MQswCQYDVQQGEwJVUzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3
d3cuZGlnaWNlcnQuY29tMSAwHgYDVQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBH
MjAeFw0xMzA4MDExMjAwMDBaFw0zODAxMTUxMjAwMDBaMGExCzAJBgNVBAYTAlVT
MRUwEwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3dy5kaWdpY2VydC5j
b20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IEcyMIIBIjANBgkqhkiG
9w0BAQEFAAOCAQ8AMIIBCgKCAQEAuzfNNNx7a8myaJCtSnX/RrohCgiN9RlUyfuI
2/Ou8jqJkTx65qsGGmvPrC3oXgkkRLpimn7Wo6h+4FR1IAWsULecYxpsMNzaHxmx
1x7e/dfgy5SDN67sH0NO3Xss0r0upS/kqbitOtSZpLYl6ZtrAGCSYP9PIUkY92eQ
q2EGnI/yuum06ZIya7XzV+hdG82MHauVBJVJ8zUtluNJbd134/tJS7SsVQepj5Wz
tCO7TG1F8PapspUwtP1MVYwnSlcUfIKdzXOS0xZKBgyMUNGPHgm+F6HmIcr9g+UQ
vIOlCsRnKPZzFBQ9RnbDhxSJITRNrw9FDKZJobq7nMWxM4MphQIDAQABo0IwQDAP
BgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBhjAdBgNVHQ4EFgQUTiJUIBiV
5uNu5g/6+rkS7QYXjzkwDQYJKoZIhvcNAQELBQADggEBAGBnKJRvDkhj6zHd6mcY
1Yl9PMWLSn/pvtsrF9+wX3N3KjITOYFnQoQj8kVnNeyIv/iPsGEMNKSuIEyExtv4
NeF22d+mQrvHRAiGfzZ0JFrabA0UWTW98kndth/Jsw1HKj2ZL7tcu7XUIOGZX1NG
Fdtom/DzMNU+MeKNhJ7jitralj41E6Vf8PlwUHBHQRFXGU7Aj64GxJUTFy8bJZ91
8rGOmaFvE7FBcf6IKshPECBV1/MUReXgRPTqh5Uykw7+U0b6LJ3/iyK5S9kJRaTe
pLiaWN0bfVKfjllDiIGknibVb63dDcY3fe0Dkhvld1927jyNxF1WW6LZZm6zNTfl
MrY=
-----END CERTIFICATE-----
)EOF";

WiFiClientSecure espClient;
PubSubClient client(espClient);

// ---------------------------------------------------------------------
// 3. BROCHES
// ---------------------------------------------------------------------
#define DHTPIN 15
#define DHTTYPE DHT22
DHT dht(DHTPIN, DHTTYPE);

#define DT_PIN 16
#define SCK_PIN 17
HX711 scale;

#define RELAIS_PIN 12    // Ventilateur, Active LOW : LOW = ON, HIGH = OFF
#define SERVO_PIN  13
#define LED_PIN    14    // LED d'alerte poids

Servo monServo;

// ---------------------------------------------------------------------
// 4. SEUILS OFFICIELS (Fiche commune Groupe 13) - INCHANGES
// ---------------------------------------------------------------------
const float TEMP_REF_MIN  = 20.0;
const float TEMP_REF_MAX  = 35.0;
const float HUM_REF_MAX   = 62.0;
const float POIDS_REF_KG  = 2.0;
const float POIDS_MAX_KG  = 5.0;

const float SEUIL_TEMP_ON  = 40.0;   // > 40 C : ventilateur ON + servo 90
const float SEUIL_TEMP_OFF = 38.0;   // < 38 C : ventilateur OFF + servo 0

const float SEUIL_BAISSE_KG = 0.5;
const unsigned long FENETRE_1H_MS = 3600000UL;
const int MAX_HISTORIQUE = 720;

const unsigned long INTERVALLE_MESURE_MS = 5000UL;
unsigned long previousMillisMesure = 0;

const float SCALE_FACTOR = 429000.0;

// ---------------------------------------------------------------------
// 5. PARAMETRES DE SECURITE
// ---------------------------------------------------------------------
const float DHT_TEMP_MIN = -40.0, DHT_TEMP_MAX = 80.0;    // plage physique du DHT22
const float DHT_HUM_MIN  = 0.0,   DHT_HUM_MAX  = 100.0;
const unsigned int TAILLE_MAX_COMMANDE = 8;

// true : une commande distante qui contredit la regle locale est refusee
const bool REFUSER_COMMANDES_CONTRADICTOIRES = true;

const unsigned long DELAI_RECO_WIFI_MS = 10000UL;
const unsigned long DELAI_RECO_MQTT_MS = 5000UL;
const unsigned long DELAI_MAX_ATTENTE_HEURE_MS = 20000UL;  // attente NTP max avant d'essayer TLS quand meme
unsigned long dernierEssaiWifi = 0, dernierEssaiMqtt = 0, wifiConnecteDepuis = 0;
bool wifiEtaitConnecte = false, mqttEtaitConnecte = false, avertiHeure = false;

// ---------------------------------------------------------------------
// 6. ETAT
// ---------------------------------------------------------------------
struct MesurePoids { unsigned long timestamp; float poids; };
MesurePoids historiquePoids[MAX_HISTORIQUE];
int nbHistorique = 0;
bool alertePoidsActive = false;

bool  ventilateurOn = false;
int   servoAngle    = 0;
bool  tempConnue    = false;
float derniereTemp  = 0.0;

unsigned long previousMillisLED = 0;
const unsigned long intervalLED = 500;
bool etatLED = LOW;

// ---------------------------------------------------------------------
// 7. ETATS LISIBLES
// ---------------------------------------------------------------------
const char* etatTemp(float t) {
  if (t < TEMP_REF_MIN) return "Faible";
  if (t <= TEMP_REF_MAX) return "Normal";
  if (t <= SEUIL_TEMP_ON) return "Eleve";
  return "Critique";
}
const char* etatHum(float h) { return (h <= HUM_REF_MAX) ? "Normal" : "Eleve"; }
const char* etatPoids(float p) {
  if (alertePoidsActive) return "Alerte";
  if (p < POIDS_REF_KG - SEUIL_BAISSE_KG) return "Bas";
  return "Normal";
}

bool heureValide() { return time(nullptr) > 1700000000; }

// ---------------------------------------------------------------------
// 8. ACTIONNEURS
// ---------------------------------------------------------------------
void appliquerVentilateur(bool on) {
  digitalWrite(RELAIS_PIN, on ? LOW : HIGH);
  ventilateurOn = on;
}
void appliquerServo(int angle) {
  monServo.write(angle);
  servoAngle = angle;
}
// Regle locale : fonctionne SANS Wi-Fi ni MQTT
void appliquerRegleLocale(float temp) {
  if (temp > SEUIL_TEMP_ON) {
    appliquerVentilateur(true);  appliquerServo(90);
    Serial.println("Regle locale : Ventilateur ON - Servo 90");
  } else if (temp < SEUIL_TEMP_OFF) {
    appliquerVentilateur(false); appliquerServo(0);
    Serial.println("Regle locale : Ventilateur OFF - Servo 0");
  }
  // entre 38 et 40 C : etat conserve
}

// ---------------------------------------------------------------------
// 9. ALERTE POIDS (logique d'origine conservee)
// ---------------------------------------------------------------------
void verifierBaissePoids(float poidsActuel, unsigned long maintenant) {
  int writeIdx = 0;
  for (int i = 0; i < nbHistorique; i++) {
    if (maintenant - historiquePoids[i].timestamp <= FENETRE_1H_MS) {
      historiquePoids[writeIdx++] = historiquePoids[i];
    }
  }
  nbHistorique = writeIdx;

  float maxPoids1h = poidsActuel;
  for (int i = 0; i < nbHistorique; i++) {
    if (historiquePoids[i].poids > maxPoids1h) maxPoids1h = historiquePoids[i].poids;
  }
  float baisse = maxPoids1h - poidsActuel;

  if (baisse > SEUIL_BAISSE_KG) {
    if (!alertePoidsActive) {
      Serial.print("ALERTE POIDS : baisse de ");
      Serial.print(baisse, 2);
      Serial.println(" kg !");
      char alerteMsg[120];
      snprintf(alerteMsg, sizeof(alerteMsg),
               "Alerte poids : baisse de %.2f kg en moins d'une heure", baisse);
      if (client.connected()) {
        if (client.publish(topicAlerte, alerteMsg)) Serial.println("Alerte MQTT envoyee !");
        else Serial.println("Erreur publication alerte !");
      } else {
        Serial.println("(MQTT hors ligne : alerte signalee par la LED seulement)");
      }
    }
    alertePoidsActive = true;
  } else if (poidsActuel >= maxPoids1h - 0.05) {
    alertePoidsActive = false;
  }

  if (nbHistorique < MAX_HISTORIQUE) {
    historiquePoids[nbHistorique++] = {maintenant, poidsActuel};
  } else {
    for (int i = 1; i < MAX_HISTORIQUE; i++) historiquePoids[i - 1] = historiquePoids[i];
    historiquePoids[MAX_HISTORIQUE - 1] = {maintenant, poidsActuel};
  }
}

// ---------------------------------------------------------------------
// 10. COMMANDES MQTT (validation stricte)
// ---------------------------------------------------------------------
void refuserCommande(const char* topic, const char* raison) {
  Serial.print("COMMANDE REFUSEE [");
  Serial.print(topic);
  Serial.print("] : ");
  Serial.println(raison);
  Serial.println("========================");
}

void callback(char* topic, byte* payload, unsigned int length) {
  Serial.println();
  Serial.println("===== MESSAGE RECU =====");
  Serial.print("Topic : ");
  Serial.println(topic);

  if (length == 0 || length > TAILLE_MAX_COMMANDE) { refuserCommande(topic, "taille invalide"); return; }

  char msg[TAILLE_MAX_COMMANDE + 1];
  memcpy(msg, payload, length);
  msg[length] = '\0';

  int debut = 0, fin = (int)length - 1;
  while (debut <= fin && (msg[debut] == ' ' || msg[debut] == '\r' || msg[debut] == '\n' || msg[debut] == '\t')) debut++;
  while (fin >= debut && (msg[fin] == ' ' || msg[fin] == '\r' || msg[fin] == '\n' || msg[fin] == '\t')) fin--;
  if (debut > fin) { refuserCommande(topic, "message vide"); return; }
  msg[fin + 1] = '\0';
  const char* cmd = msg + debut;

  Serial.print("Message : ");
  Serial.println(cmd);

  if (strcmp(topic, topicVentilateur) == 0) {
    bool veutOn;
    if (strcmp(cmd, "ON") == 0)       veutOn = true;
    else if (strcmp(cmd, "OFF") == 0) veutOn = false;
    else { refuserCommande(topic, "valeur inconnue (ON ou OFF attendu)"); return; }

    if (REFUSER_COMMANDES_CONTRADICTOIRES && tempConnue) {
      if (veutOn && derniereTemp < SEUIL_TEMP_OFF)  { refuserCommande(topic, "ON refuse : temperature < 38 C"); return; }
      if (!veutOn && derniereTemp > SEUIL_TEMP_ON)  { refuserCommande(topic, "OFF refuse : temperature > 40 C"); return; }
    }
    appliquerVentilateur(veutOn);
    Serial.println(veutOn ? "Ventilateur ON" : "Ventilateur OFF");
  }
  else if (strcmp(topic, topicServo) == 0) {
    // Entier decimal strict : 1 ou 2 chiffres, sans signe, sans zero initial (sauf "0"), valeur 0 a 90
    size_t n = strlen(cmd);
    bool ok = (n >= 1 && n <= 2);
    for (size_t i = 0; ok && i < n; i++) if (cmd[i] < '0' || cmd[i] > '9') ok = false;
    if (ok && n == 2 && cmd[0] == '0') ok = false;
    int angle = ok ? atoi(cmd) : -1;
    if (!ok || angle < 0 || angle > 90) { refuserCommande(topic, "angle invalide (entier 0 a 90 attendu)"); return; }

    if (REFUSER_COMMANDES_CONTRADICTOIRES && tempConnue) {
      if (derniereTemp > SEUIL_TEMP_ON  && angle < 90) { refuserCommande(topic, "angle refuse : temperature > 40 C"); return; }
      if (derniereTemp < SEUIL_TEMP_OFF && angle > 0)  { refuserCommande(topic, "angle refuse : temperature < 38 C"); return; }
    }
    appliquerServo(angle);
    Serial.print("Angle Servo applique : ");
    Serial.println(angle);
  }
  else { refuserCommande(topic, "topic non autorise"); return; }

  Serial.println("========================");
}

// ---------------------------------------------------------------------
// 11. CONNEXIONS NON BLOQUANTES (la regulation locale ne s'arrete jamais)
// ---------------------------------------------------------------------
void gererWifi(unsigned long maintenant) {
  if (WiFi.status() == WL_CONNECTED) {
    if (!wifiEtaitConnecte) {
      wifiEtaitConnecte = true;
      wifiConnecteDepuis = maintenant;
      Serial.println();
      Serial.print("Wi-Fi connecte. Adresse IP : ");
      Serial.println(WiFi.localIP());
      configTime(0, 0, "pool.ntp.org", "time.nist.gov");   // heure pour la validation TLS (en arriere-plan)
    }
    return;
  }
  if (wifiEtaitConnecte) {
    wifiEtaitConnecte = false;
    Serial.println("Wi-Fi PERDU : regulation locale toujours active.");
  }
  if (maintenant - dernierEssaiWifi >= DELAI_RECO_WIFI_MS) {
    dernierEssaiWifi = maintenant;
    Serial.println("Tentative de reconnexion Wi-Fi...");
    WiFi.disconnect();
    WiFi.begin(ssid, password, 6);
  }
}

void gererMqtt(unsigned long maintenant) {
  if (WiFi.status() != WL_CONNECTED) return;

  if (client.connected()) {
    mqttEtaitConnecte = true;
    client.loop();
    return;
  }
  if (mqttEtaitConnecte) {
    mqttEtaitConnecte = false;
    Serial.println("MQTT PERDU : regulation locale toujours active.");
  }
  if (maintenant - dernierEssaiMqtt < DELAI_RECO_MQTT_MS) return;

  // On laisse a l'heure NTP un delai raisonnable, sans jamais bloquer le programme
  if (!heureValide() && (maintenant - wifiConnecteDepuis) < DELAI_MAX_ATTENTE_HEURE_MS) return;
  if (!heureValide() && !avertiHeure) {
    avertiHeure = true;
    Serial.println("Attention : heure NTP non synchronisee, essai TLS quand meme.");
  }

  dernierEssaiMqtt = maintenant;
  char clientId[40];
  snprintf(clientId, sizeof(clientId), "esp32-sh13-%08lx", (unsigned long)esp_random());

  Serial.println("Connexion MQTT TLS a EMQX...");
  if (client.connect(clientId, mqtt_user, mqtt_password)) {
    Serial.println("MQTT TLS connecte avec succes !");
    bool sub1 = client.subscribe(topicVentilateur);
    bool sub2 = client.subscribe(topicServo);
    Serial.println((sub1 && sub2) ? "Abonnement aux topics reussi !" : "Erreur abonnement aux topics !");
    mqttEtaitConnecte = true;
  } else {
    Serial.print("Echec MQTT, code : ");
    Serial.println(client.state());   // -2 reseau/TLS, 4 mauvais identifiants, 5 non autorise
    char erreurTls[100];
    erreurTls[0] = '\0';
    espClient.lastError(erreurTls, sizeof(erreurTls));
    if (erreurTls[0] != '\0') { Serial.print("Detail TLS : "); Serial.println(erreurTls); }
  }
}

// ---------------------------------------------------------------------
// 12. CYCLE DE MESURE (toutes les 5 s)
// ---------------------------------------------------------------------
void cycleMesure(unsigned long maintenant) {
  float hum  = dht.readHumidity();
  float temp = dht.readTemperature();

  bool dhtValide = !isnan(hum) && !isnan(temp) &&
                   temp >= DHT_TEMP_MIN && temp <= DHT_TEMP_MAX &&
                   hum  >= DHT_HUM_MIN  && hum  <= DHT_HUM_MAX;
  if (!dhtValide) {
    Serial.println("DHT22 : lecture invalide ou hors plage -> ignoree, etat des actionneurs conserve");
  } else {
    derniereTemp = temp;
    tempConnue = true;
    appliquerRegleLocale(temp);     // independante du reseau et du HX711
  }

  bool poidsValide = false;
  float poids = 0.0;
  if (scale.is_ready()) {
    poids = scale.get_units(5);
    if (isfinite(poids)) {
      if (poids < 0.0) poids = 0.0;
      poids = constrain(poids, 0.0, POIDS_MAX_KG);
      poidsValide = true;
      verifierBaissePoids(poids, maintenant);
    } else {
      Serial.println("HX711 : valeur invalide -> poids ignore");
    }
  } else {
    Serial.println("HX711 ne repond pas");
  }

  if (dhtValide && poidsValide) {
    Serial.print("Temperature : "); Serial.print(temp, 1); Serial.print(" C ("); Serial.print(etatTemp(temp)); Serial.print(")");
    Serial.print(" | Humidite : ");  Serial.print(hum, 1);  Serial.print(" % ("); Serial.print(etatHum(hum)); Serial.print(")");
    Serial.print(" | Poids : ");     Serial.print(poids, 2); Serial.print(" kg ("); Serial.print(etatPoids(poids)); Serial.println(")");

    if (client.connected()) {
      char message[150];
      snprintf(message, sizeof(message), "{\"temp\":%.1f,\"hum\":%.1f,\"poids\":%.2f}", temp, hum, poids);
      if (client.publish(topicMesures, message)) {
        Serial.print("MQTT publie sur "); Serial.print(topicMesures); Serial.print(" : "); Serial.println(message);
      } else {
        Serial.println("Erreur publication MQTT !");
      }
    } else {
      Serial.println("(hors ligne : mesure non envoyee, regulation locale active)");
    }
  }
}

// ---------------------------------------------------------------------
// 13. SETUP / LOOP
// ---------------------------------------------------------------------
void setup() {
  Serial.begin(115200);

  pinMode(RELAIS_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(RELAIS_PIN, HIGH);
  digitalWrite(LED_PIN, LOW);

  monServo.attach(SERVO_PIN);
  appliquerVentilateur(false);
  appliquerServo(0);

  dht.begin();
  delay(2000);

  scale.begin(DT_PIN, SCK_PIN);
  scale.set_scale(SCALE_FACTOR);
  scale.tare();

  if (strstr(mqtt_password, "REMPLACER") != NULL) {
    Serial.println("ATTENTION : mot de passe MQTT non renseigne (secrets.h ou constante MQTT_PASSWORD).");
  }

  espClient.setCACert(root_ca);          // verification du certificat serveur (pas de setInsecure)
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
  client.setKeepAlive(30);
  client.setSocketTimeout(10);

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password, 6);         // sans attente : la regulation locale demarre tout de suite
  dernierEssaiWifi = millis();

  Serial.println();
  Serial.println("================================");
  Serial.println("SmartHive Groupe 13 - MQTT TLS 8883");
  Serial.println("Capteurs et actionneurs prets");
  Serial.println("================================");
}

void loop() {
  unsigned long maintenant = millis();

  gererWifi(maintenant);
  gererMqtt(maintenant);

  if (maintenant - previousMillisMesure >= INTERVALLE_MESURE_MS) {
    previousMillisMesure = maintenant;
    cycleMesure(maintenant);
  }

  if (alertePoidsActive) {
    if (maintenant - previousMillisLED >= intervalLED) {
      previousMillisLED = maintenant;
      etatLED = !etatLED;
      digitalWrite(LED_PIN, etatLED);
    }
  } else {
    etatLED = LOW;
    digitalWrite(LED_PIN, LOW);
  }
}
