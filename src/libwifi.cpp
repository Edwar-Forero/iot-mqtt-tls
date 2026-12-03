#include <WiFiClient.h>
#include <WiFi.h>
#include <libwifi.h>
// #include <libdisplay.h> // OLED comentada (no se usa en libwifi)
#include <libstorage.h>
#include <Arduino.h>


/**
 * Verifica si el dispositivo está conectado al WiFi.
 * Si no está conectado intenta reconectar a la red.
 * Si está conectado, intenta conectarse a MQTT si aún 
 * no se tiene conexión.
 */
void checkWiFi() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi connection lost. Reconnecting...");
    WiFi.reconnect();
    
    // Wait for reconnection
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
      delay(500);
      Serial.print(".");
      attempts++;
    }
    
    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("\nWiFi reconnected");
    } else {
      Serial.println("\nWiFi reconnection failed");
    }
  }
}

/**
 * Imprime en consola la cantidad de redes WiFi disponibles y
 * sus nombres.
 */
void listWiFiNetworks() {
  Serial.println("Scanning for WiFi networks...");
  int n = WiFi.scanNetworks();
  
  if (n == 0) {
    Serial.println("No networks found");
  } else {
    Serial.print(n);
    Serial.println(" networks found");
    
    for (int i = 0; i < n; ++i) {
      // Print SSID and RSSI for each network found
      Serial.print(i + 1);
      Serial.print(": ");
      Serial.print(WiFi.SSID(i));
      Serial.print(" (");
      Serial.print(WiFi.RSSI(i));
      Serial.println("dBm)");
    }
  }
  
  // Delete the scan result to free memory
  WiFi.scanDelete();
}

/**
 * Adquiere la dirección MAC del dispositivo y la retorna en formato de cadena.
 */
String getHostname() {
  uint8_t mac[6];
  char macStr[18];
  WiFi.macAddress(mac);
  snprintf(macStr, sizeof(macStr), "%02X:%02X:%02X:%02X:%02X:%02X", 
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return String(macStr);
}

/**
 * Inicia el servicio de WiFi e intenta conectarse a la red WiFi específicada en las constantes.
 */
/**
 * Espera a que la conexion se establezca. Devuelve si lo consiguio.
 */
static bool esperarConexion() {
  int intentos = 0;
  while (WiFi.status() != WL_CONNECTED && intentos < 20) {
    delay(500);
    Serial.print(".");
    intentos++;
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi connected");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
    return true;
  }
  Serial.println("\nWiFi connection failed");
  return false;
}

bool startWiFi(const char* hostname) {
  if (hostname && strlen(hostname) > 0) {
    WiFi.setHostname(hostname);
  }

  String s, p;
  if (loadWiFiCredentials(s, p)) {
    Serial.println("Using stored WiFi credentials from NVS");
    WiFi.begin(s.c_str(), p.c_str());
    if (esperarConexion()) return true;
    // Las credenciales guardadas pueden haber envejecido: la red cambio de
    // nombre o de clave. Sin esta reserva el dispositivo se queda sin red y
    // la unica salida es el boton de reinicio de fabrica.
    Serial.println("Las credenciales guardadas no conectaron; se prueban las del firmware");
    WiFi.disconnect();
    delay(100);
  } else {
    Serial.println("Using built-in WiFi credentials (secrets.cpp)");
  }

  WiFi.begin(ssid, password);
  if (!esperarConexion()) return false;

  // Las del firmware funcionaron. Guardarlas evita repetir en cada arranque
  // los diez segundos que se pierden probando unas credenciales caducadas.
  if (loadWiFiCredentials(s, p) && s != String(ssid)) {
    Serial.println("Se guardan las credenciales del firmware para el proximo arranque");
    saveWiFiCredentials(String(ssid), String(password));
  }
  return true;
}

bool hasStoredWiFi() {
  return hasWiFiCredentials();
}

bool saveWiFi(const String &s, const String &pwd) {
  return saveWiFiCredentials(s, pwd);
}

bool clearStoredWiFi() {
  return clearWiFiCredentials();
}

void factoryReset() {
  Serial.println("Factory reset: clearing WiFi credentials and restarting...");
  clearWiFiCredentials();
  WiFi.disconnect(true, true);
  delay(500);
  ESP.restart();
}
