# 🐝 SmartHive – Système intelligent de surveillance d'une ruche

**Groupe 13** · Projet universitaire IoT

![Projet](https://img.shields.io/badge/Projet-SmartHive-f2b84b)
![Domaine](https://img.shields.io/badge/Domaine-IoT-247ba0)
![Broker](https://img.shields.io/badge/Broker-EMQX_Cloud-5b8def)
![Sécurité](https://img.shields.io/badge/MQTT-TLS%208883-success)
![Statut](https://img.shields.io/badge/Statut-Projet%20terminé-success)

## 1. Présentation du projet

SmartHive est un système IoT de surveillance intelligente d'une ruche. Il permet de suivre à distance les paramètres essentiels de la ruche sans devoir l'ouvrir régulièrement : température, humidité et poids.

Le système utilise un ESP32 connecté au Wi-Fi, un capteur DHT22, une cellule de charge associée au module HX711 et des actionneurs (relais, ventilateur et servomoteur). Les données sont transmises par MQTT via **EMQX Cloud Serverless**, avec une connexion sécurisée par TLS. Node-RED assure le traitement des données, l'application des règles automatiques et la communication avec le tableau de bord.

## 2. Objectifs et fonctionnalités

- Mesurer la température et l'humidité à l'intérieur de la ruche.
- Mesurer le poids de la ruche et suivre son évolution.
- Transmettre périodiquement les mesures via MQTT.
- Détecter une diminution importante du poids et générer une alerte.
- Commander automatiquement la ventilation selon la température.
- Afficher les mesures et les alertes dans le tableau de bord.
- Sécuriser les échanges MQTT avec TLS et une authentification.

## 3. Architecture du système

```text
        [DHT22]                 [Cellule de charge]
   Température / Humidité              |
                                      [HX711]
          \                            /
           \                          /
                    [ESP32]
                       |
                 Wi-Fi + MQTT/TLS
                       |
                 [EMQX Cloud]
                       |
                   [Node-RED]
                  /          \
          Traitement        Commandes
          et alertes       MQTT retour
               |                |
        [Tableau de bord]      [ESP32]
                                  |
                         [Relais / Ventilateur]
                         [Servomoteur]
```

### Rôle des composants

| Élément | Rôle |
|---|---|
| ESP32 | Acquisition des mesures, connexion Wi-Fi et communication MQTT |
| DHT22 | Mesure de la température et de l'humidité |
| Cellule de charge + HX711 | Mesure du poids de la ruche |
| EMQX Cloud Serverless | Broker MQTT assurant l'échange des messages |
| TLS | Chiffrement de la communication et vérification du serveur |
| Node-RED | Traitement des mesures, règles automatiques et commandes |
| Relais | Commande électrique du ventilateur |
| Ventilateur | Ventilation de la ruche |
| Servomoteur | Commande mécanique selon la logique du projet |
| Tableau de bord | Visualisation des mesures, de leur évolution et des alertes |
| MQTTX | Vérification des connexions, publications et abonnements MQTT |

## 4. Technologies et logiciels

| Technologie / logiciel | Utilisation |
|---|---|
| ESP32 | Microcontrôleur du système |
| Arduino IDE | Programmation et téléversement du programme |
| DHT22 | Mesure de température et d'humidité |
| HX711 et cellule de charge | Mesure du poids |
| MQTT | Protocole de communication IoT |
| EMQX Cloud Serverless | Hébergement du broker MQTT |
| TLS | Sécurisation de la communication MQTT |
| MQTTX | Test et observation des échanges MQTT |
| Node-RED | Traitement, automatisation et intégration |
| Git / GitHub | Gestion des versions et partage du projet |

## 5. Communication MQTT

Les échanges entre l'ESP32, le broker EMQX et Node-RED utilisent les topics suivants :

| Topic | Utilisation |
|---|---|
| `groupe13/ruche/1/mesures` | Publication des mesures de température, humidité et poids |
| `groupe13/ruche/1/ventilateur` | Transmission de la commande du ventilateur (`ON` / `OFF`) |
| `groupe13/ruche/1/servo` | Transmission de l'angle du servomoteur (`90` / `0`) |
| `groupe13/ruche/1/alerte` | Transmission des alertes du système |

### Exemple de message JSON

```json
{
  "temp": 25.0,
  "hum": 60.0,
  "poids": 0.00
}
```

Les valeurs ci-dessus sont uniquement un exemple de format. Les mesures réelles dépendent des capteurs et de leur calibration. La fréquence de publication configurée pour les mesures est de **5 secondes**.

## 6. Règles de fonctionnement

| Condition détectée | Action |
|---|---|
| Température supérieure à 40 °C | Ventilateur activé (`ON`) et servomoteur à `90°` |
| Température inférieure à 38 °C | Ventilateur désactivé (`OFF`) et servomoteur à `0°` |
| Température comprise entre 38 °C et 40 °C | Conservation de l'état précédent |
| Diminution du poids supérieure à 0,5 kg en moins d'une heure | Déclenchement d'une alerte |

L'humidité est mesurée et transmise pour affichage et suivi. Aucune action automatique liée à l'humidité n'est définie dans les règles présentées ici.

## 7. Sécurité MQTT

La communication MQTT sécurisée repose sur **EMQX Cloud Serverless**.

### 7.1 Paramètres du broker

| Paramètre | Configuration |
|---|---|
| Broker | EMQX Cloud Serverless |
| Adresse | `bbe7745d.ala.eu-central-1.emqxsl.com` |
| Protocole | MQTT over TLS |
| Port | `8883` |
| Authentification | Nom d'utilisateur et mot de passe |
| Utilisateur ESP32 | `esp32` |

Les identifiants sont configurés dans l'environnement d'exécution et ne sont pas publiés dans ce dépôt.

### 7.2 Chiffrement TLS et certificat CA

Le client ESP32 utilise `WiFiClientSecure` pour établir une connexion TLS au broker. Le certificat CA correspondant à la chaîne de confiance du serveur est intégré au programme afin de permettre la vérification du certificat présenté par EMQX.

La configuration comprend :
- l'utilisation de `WiFiClientSecure` ;
- l'utilisation du port sécurisé `8883` ;
- la validation du certificat du serveur à l'aide du certificat CA ;
- l'authentification MQTT par nom d'utilisateur et mot de passe.

La vérification du certificat TLS doit rester activée. La fonction `setInsecure()` ne doit pas être utilisée dans la configuration finale, car elle désactive cette vérification.

### 7.3 Authentification et contrôle des accès

L'accès au broker est protégé par authentification. Les autorisations de publication et d'abonnement sont configurées selon le rôle des clients et les topics utilisés par le projet.

| Client | Opération | Topic concerné |
|---|---|---|
| ESP32 | Publish | `groupe13/ruche/1/mesures` |
| ESP32 | Subscribe | `groupe13/ruche/1/ventilateur` |
| ESP32 | Subscribe | `groupe13/ruche/1/servo` |
| Node-RED | Subscribe | `groupe13/ruche/1/mesures` |
| Node-RED | Publish | Topics de commande et d'alerte utilisés par le flow |

### 7.4 Bonnes pratiques de sécurité

- Ne jamais publier de mot de passe, token ou clé privée dans GitHub.
- Conserver les identifiants dans une configuration locale protégée ou un mécanisme de gestion des secrets.
- Utiliser des identifiants distincts pour les différents clients lorsque cela est possible.
- Limiter les droits de publication et d'abonnement aux topics nécessaires.
- Vérifier le certificat TLS du broker et ne pas désactiver sa validation.

## 8. Installation et configuration

### 8.1 Logiciels nécessaires

Installer les outils nécessaires au fonctionnement et aux tests du projet :

1. **Arduino IDE** : programmation de l'ESP32.
2. **MQTTX** : test des connexions et des messages MQTT.
3. **Node-RED** : traitement et automatisation des données.
4. **Git** : gestion des versions du code.
5. **Navigateur web** : accès à EMQX Cloud et au tableau de bord.

### 8.2 Bibliothèques Arduino

Le programme ESP32 utilise notamment les bibliothèques suivantes, selon les modules activés dans le code final :

- `WiFi.h` : connexion Wi-Fi ;
- `WiFiClientSecure.h` : connexion TLS ;
- `PubSubClient.h` : communication MQTT ;
- `DHT.h` : lecture du capteur DHT22 ;
- `HX711.h` : lecture du module de pesage ;
- `ESP32Servo.h` : commande du servomoteur.

### 8.3 Paramètres de connexion ESP32–EMQX

| Paramètre | Valeur |
|---|---|
| Host | `bbe7745d.ala.eu-central-1.emqxsl.com` |
| Port | `8883` |
| Transport | TLS |
| Username | `esp32` |
| Password | Configuré dans EMQX — ne pas publier |
| Certificat | Certificat CA correspondant au broker |

Renseigner les paramètres secrets dans le code ou le fichier de configuration local utilisé pour le déploiement, sans les ajouter au dépôt public.

### 8.4 Paramètres de connexion MQTTX

Pour tester le broker avec MQTTX, configurer une connexion avec les paramètres suivants :

| Champ | Valeur |
|---|---|
| Host | `bbe7745d.ala.eu-central-1.emqxsl.com` |
| Port | `8883` |
| Client ID | Identifiant MQTTX unique |
| Username | Identifiant autorisé dans EMQX |
| Password | Mot de passe configuré dans EMQX |
| SSL/TLS | Activé |
| CA Certificate | Certificat CA correspondant au broker |

Pour observer les messages publiés par l'ESP32, s'abonner au topic `groupe13/ruche/1/mesures` avec un client autorisé. Utiliser un Client ID différent de celui de l'ESP32.

### 8.5 Node-RED

Importer le flow Node-RED fourni dans le dossier `Node-RED/`, puis vérifier les paramètres du broker MQTT et les identifiants configurés localement. Le flow permet de traiter les mesures, d'appliquer les règles de fonctionnement et d'envoyer les commandes aux actionneurs.

## 9. Tests et validation

Les tests de validation du projet portent sur les éléments suivants :

| Test | Résultat attendu |
|---|---|
| Connexion MQTTX à EMQX en TLS sur le port 8883 | Connexion sécurisée établie |
| Authentification MQTT | Seuls les identifiants autorisés peuvent se connecter |
| Publication MQTTX | Le message de test est publié sur le topic choisi |
| Réception des mesures ESP32 | Les mesures sont visibles par un client abonné autorisé |
| Communication Node-RED–EMQX | Node-RED reçoit les mesures et publie les commandes |
| Commande du ventilateur | Le relais et le ventilateur réagissent aux seuils définis |
| Commande du servomoteur | Le servo adopte la position demandée |
| Détection de perte de poids | Une alerte est générée lorsque la règle est satisfaite |
| Tableau de bord | Les mesures et alertes sont affichées |
| Tests de sécurité | Les accès non autorisés sont refusés selon les permissions configurées |

Les captures d'écran, journaux de test et résultats de démonstration sont regroupés dans le dossier `Tests/`.

## 10. Structure du dépôt GitHub

La structure recommandée du dépôt est la suivante. Les noms de fichiers peuvent être adaptés aux fichiers réellement livrés :

```text
SmartHive-Groupe13/
├── README.md
├── Documentation/
│   └── Documentation_Generale_SmartHive_Groupe13.pdf
├── ESP32/
│   └── code_ESP32.ino
├── Node-RED/
│   └── flow_node_red.json
├── Hardware/
│   └── schema_cablage/
├── Tests/
│   ├── Captures_EMQX/
│   ├── Captures_MQTTX/
│   └── Logs/
└── Media/
    └── Video_Demonstration/
```

Ne pas ajouter de fichiers contenant des mots de passe, tokens, clés privées ou autres informations confidentielles.

## 11. Répartition des tâches – Groupe 13

| Membre | Responsabilité | Tâches principales |
|---|---|---|
| Loubna | Couche perception | DHT22, cellule de charge, HX711 et acquisition des mesures |
| Asma | Passerelle IoT | ESP32, Wi-Fi, MQTT, topics et format JSON |
| Chaimae | Traitement | Node-RED, règles automatiques et stockage |
| Malak | Actionneurs | Relais, ventilateur, servomoteur et câblage |
| Amina | Application | Tableau de bord, mesures, historique et alertes |
| Hajar | Sécurité et validation | Sécurité MQTT, tests globaux, vidéo de démonstration, Git et documentation |

## 12. Conclusion

SmartHive met en œuvre une solution IoT de surveillance d'une ruche combinant acquisition de mesures, communication MQTT sécurisée, traitement des données et commande d'actionneurs. L'utilisation d'EMQX Cloud avec TLS permet de protéger les échanges entre les clients et le broker. Le système vise à faciliter le suivi de l'état de la ruche et à signaler certaines situations nécessitant une attention particulière.

## 13. Membres du groupe

**Groupe 13 :** Loubna, Asma, Chaimae, Malak, Amina et Hajar.

Projet réalisé dans le cadre d'un travail universitaire en IoT.

---

*SmartHive – Groupe 13 | README final du projet.*

