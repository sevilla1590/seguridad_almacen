// ========================================================
//  SISTEMA IoT - ESP32 + MQ2 + DHT22 + LED + LCD + MQTT
//  Proyecto: Monitoreo de Temperatura y Gas con Alertas
// ========================================================

#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <LiquidCrystal_I2C.h>
#include <ArduinoJson.h>

// ========================================================
//  CONFIGURACIÓN WiFi & MQTT
// ========================================================
const char *ssid = "Wokwi-GUEST";
const char *password = "";

const char *mqtt_server = "192.168.1.60"; // Cambiar por la IP de tu VPS / Broker MQTT
const int mqtt_port = 1883;

// Tópicos MQTT
const char *topic_datos = "casa/laboratorio/datos";
const char *topic_temp = "casa/laboratorio/temperatura";
const char *topic_gas = "casa/laboratorio/gas";
const char *topic_led = "casa/laboratorio/actuador/led";

// ========================================================
//  CONFIGURACIÓN DE SENSORES Y ACTUADORES
// ========================================================
#define DHTPIN 15
#define DHTTYPE DHT22
#define MQ2_PIN 34 // ADC (Sensor MQ2)
#define LED_PIN 26

DHT dht(DHTPIN, DHTTYPE);
LiquidCrystal_I2C lcd(0x27, 16, 2);

WiFiClient espClient;
PubSubClient client(espClient);

// ========================================================
//  VARIABLES GLOBALES
// ========================================================
unsigned long lastPublishTime = 0;
const long publishInterval = 5000; // Intervalo de envío MQTT/LCD (5 segundos)

float temperatura = 0.0;
int gasLevel = 0;
bool fugaGas = false;
bool alertaTemp = false;
bool estadoLedManual = false;

// ========================================================
//  PROTOTIPOS DE FUNCIONES
// ========================================================
void conectarWiFi();
void conectarMQTT();
void callback(char *topic, byte *payload, unsigned int length);
void publicarDatos();
void actualizarLCD();
void evaluarEstado();

// ========================================================
//  SETUP
// ========================================================
void setup()
{
  Serial.begin(115200);
  Serial.println("\n========================================");
  Serial.println("   SISTEMA IoT - Seguridad en Almacen");
  Serial.println("========================================\n");

  // Configurar Pines
  dht.begin();
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  // Inicializar Pantalla LCD
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Iniciando...");

  // Conexiones de Red
  conectarWiFi();

  // Configurar Cliente MQTT
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
  conectarMQTT();

  lcd.clear();
  lcd.print("Sistema OK");
  lcd.setCursor(0, 1);
  lcd.print("Monitoreando...");
  delay(2000);
  lcd.clear();
}

// ========================================================
//  LOOP PRINCIPAL
// ========================================================
void loop()
{
  if (WiFi.status() != WL_CONNECTED)
  {
    conectarWiFi();
  }
  if (!client.connected())
  {
    conectarMQTT();
  }
  client.loop();

  // --- LECTURA INSTANTÁNEA (En tiempo real sin retardo) ---
  gasLevel = analogRead(MQ2_PIN);
  evaluarEstado(); // Encendido inmediato del LED si supera 1500

  // --- TAREAS PERIÓDICAS (Cada 5 segundos) ---
  unsigned long currentMillis = millis();
  if (currentMillis - lastPublishTime >= publishInterval)
  {
    lastPublishTime = currentMillis;

    // Leer Temperatura
    temperatura = dht.readTemperature();
    if (isnan(temperatura))
    {
      Serial.println("❌ Error de lectura en DHT22");
      temperatura = 0.0;
    }

    // Actualizar Pantalla y Enviar MQTT
    actualizarLCD();
    publicarDatos();
  }
}

// ========================================================
//  EVALUACIÓN DE ESTADO EN TIEMPO REAL
// ========================================================
void evaluarEstado()
{
  fugaGas = (gasLevel > 1500);
  alertaTemp = (temperatura > 37.0);

  // El LED se enciende AL INSTANTE por seguridad local, o si se activa por MQTT
  if (fugaGas || alertaTemp || estadoLedManual)
  {
    digitalWrite(LED_PIN, HIGH);
  }
  else
  {
    digitalWrite(LED_PIN, LOW);
  }
}

// ========================================================
//  RECEPCIÓN DE COMANDOS MQTT (CALLBACK)
// ========================================================
void callback(char *topic, byte *payload, unsigned int length)
{
  String mensaje = "";
  for (int i = 0; i < length; i++)
  {
    mensaje += (char)payload[i];
  }
  mensaje.trim();

  Serial.print("📩 Comando MQTT recibido [");
  Serial.print(topic);
  Serial.print("]: ");
  Serial.println(mensaje);

  if (String(topic) == topic_led)
  {
    if (mensaje == "1" || mensaje == "true" || mensaje == "ON")
    {
      estadoLedManual = true;
      Serial.println("💡 Control Manual LED: ACTIVADO");
    }
    else if (mensaje == "0" || mensaje == "false" || mensaje == "OFF")
    {
      estadoLedManual = false;
      Serial.println("💡 Control Manual LED: DESACTIVADO");
    }
    // Re-evaluar inmediatamente para reflejar el estado manual
    evaluarEstado();
  }
}

// ========================================================
//  PUBLICAR TELEMETRÍA (JSON UNIFICADO)
// ========================================================
void publicarDatos()
{
  StaticJsonDocument<200> doc;
  doc["temperatura"] = temperatura;
  doc["gas"] = gasLevel;
  doc["alerta"] = (fugaGas || alertaTemp) ? 1 : 0;
  doc["fuga_gas"] = fugaGas;
  doc["alerta_temp"] = alertaTemp;

  char buffer[200];
  serializeJson(doc, buffer);

  if (client.publish(topic_datos, buffer))
  {
    Serial.print("✅ JSON publicado: ");
    Serial.println(buffer);
  }
  else
  {
    Serial.println("❌ Error publicando JSON");
  }

  client.publish(topic_temp, String(temperatura, 1).c_str());
  client.publish(topic_gas, String(gasLevel).c_str());

  Serial.println("----------------------------------------");
}

// ========================================================
//  ACTUALIZACIÓN DE PANTALLA LCD
// ========================================================
void actualizarLCD()
{
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("T:");
  lcd.print(temperatura, 1);
  lcd.print((char)223);
  lcd.print("C ");

  lcd.setCursor(8, 0);
  lcd.print("G:");
  lcd.print(gasLevel);

  lcd.setCursor(0, 1);
  if (fugaGas && alertaTemp)
  {
    lcd.print("!! ALERTA TOTAL !!");
  }
  else if (fugaGas)
  {
    lcd.print("*** FUGA GAS ***");
  }
  else if (alertaTemp)
  {
    lcd.print("** TEMP ALTA **");
  }
  else
  {
    lcd.print("ESTADO: OK");
  }
}

// ========================================================
//  CONEXIÓN WiFi
// ========================================================
void conectarWiFi()
{
  Serial.print("📶 Conectando a WiFi: ");
  Serial.println(ssid);
  WiFi.begin(ssid, password);
  int intentos = 0;
  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    Serial.print(".");
    intentos++;
    if (intentos > 20)
    {
      Serial.println("\n❌ Fuga en conexión. Reiniciando...");
      ESP.restart();
    }
  }
  Serial.println("\n✅ WiFi Conectado");
  Serial.print("📡 IP: ");
  Serial.println(WiFi.localIP());
}

// ========================================================
//  CONEXIÓN Y SUSCRIPCIÓN MQTT
// ========================================================
void conectarMQTT()
{
  String clientID = "ESP32-Lab-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  while (!client.connected())
  {
    Serial.print("🔄 Conectando MQTT...");
    if (client.connect(clientID.c_str()))
    {
      Serial.println(" ✅ Conectado!");
      client.subscribe(topic_led);
      Serial.print("📡 Suscrito a: ");
      Serial.println(topic_led);
    }
    else
    {
      Serial.print(" ❌ Falló (rc=");
      Serial.print(client.state());
      Serial.println(") - Reintentando en 5s...");
      delay(5000);
    }
  }
}