# Guía de Demostración — Cliente MQTT TLS en ESP32-S3

## 1. Resumen de lo implementado

A partir del fork `Edwar-Forero/iot-mqtt-tls` se implementó y probó de extremo a extremo el sistema IoT seguro descrito en el taller, integrado con el broker **EMQX 5.6 sobre TLS (puerto `8883`)** alojado en Azure (`mqtt-edwar.mooo.com.chickenkiller.com`, VM `20.226.12.12`) y con almacenamiento OTA en **AWS S3 (`us-east-2`)**.

### Qué se configuró y adaptó
- **Credenciales fuera del código fuente:** variables inyectadas en tiempo de compilación desde `.env` (local) y **GitHub Secrets** (CI/CD), usando `scripts/build_with_env.py` y `scripts/add_env_defines.py`.
- **Tópicos alineados con la ACL de EMQX (`acl.conf`):**
  - Publicación de telemetría: `univ/edificio1/piso2/ESP32-7C4FADBB4AFC/sensor_temp_lab1/out`
  - Suscripción de alertas/comandos: `univ/edificio1/piso2/ESP32-7C4FADBB4AFC/sensor_temp_lab1/in`
  - Canal de actualizaciones OTA: `flota/esp32-s3/ota` (habilitado en `acl.conf` dentro de la VM).
- **TLS de doble autoridad (`ROOT_CA` combinado):** se concatenaron **ISRG Root X1** (Let's Encrypt, para el broker EMQX) y **Amazon Root CA 1** (para verificar HTTPS al descargar binarios OTA desde AWS S3).
- **Adaptación de hardware (conservando el código original comentado):**
  - **Sin pantalla OLED:** se dejó comentado el uso de `libdisplay` en `src/main.cpp` y `src/libwifi.cpp` (conservando `src/libdisplay.h` y `src/libdisplay.cpp` intactos), y las alertas activas se imprimen en el Monitor Serial (`[Alerta activa] ...`).
  - **Sensor capacitivo de humedad de suelo v2.0 (en lugar del SHT21):** se dejó comentado el código del SHT21 en `src/libiot.h` y `src/libiot.cpp`, y se lee el sensor capacitivo conectado al pin `GPIO 4` (`ADC1`, compatible con WiFi activo) junto con la temperatura interna del chip ESP32-S3 (`temperatureRead()`) para mantener el payload JSON `{"temperatura": ..., "humedad": ...}`.
- **Mejoras/correcciones aplicadas al firmware:**
  - `src/libota.cpp`: se agregó la validación `if (String(version) == currentVersion)` en `checkOTAUpdate()` para evitar descargas en bucle cuando el broker entrega el mensaje OTA retenido.
  - `src/libiot.cpp`: se agregó `alertTime = millis()` en `receivedCallback()` al recibir `"ALERT"`, garantizando que la alerta permanezca activa durante los 60 segundos configurados (`ALERT_DURATION`).
- **Pipeline CI/CD y OTA:** GitHub Actions (`IoT Firmware CI + OTA` y `Refrescar el aviso de OTA`) ejecuta pruebas unitarias (`native`), compila para `esp32-s3-devkitc-1`, sube el binario a un bucket S3 privado, firma la URL por 7 días y publica el aviso retenido con QoS 1 por MQTT TLS (probado hasta el release `v1.2.0`).

---

## 2. Paso a paso

### Paso 0 — Encender el broker EMQX en Azure (antes de empezar)
1. En el **Portal de Azure**, inicia la máquina virtual **`vm-mqtt`** (`20.226.12.12`).
2. *(Opcional)* Verifica por SSH que el contenedor `emqx_tls` esté `Up`:
   ```powershell
   ssh -i "C:\Users\edwar\Downloads\Mqqt\vm-mqtt_key.pem" azureuser@20.226.12.12
   ```
   Dentro de la VM:
   ```bash
   cd ~/mqtt-project && docker compose ps
   ```
   *(Debe mostrar `emqx_tls` en estado `Up` escuchando en `8883` y `18083`).*

---

### Paso 1 — Verificar conexiones físicas y abrir el Monitor Serial
Conexión del sensor capacitivo v2.0 al ESP32-S3:
- `VCC` → `3V3`
- `GND` → `GND`
- `AOUT` → `GPIO 4`
- Cable USB conectado al puerto UART/COM del PC (`COM5`).

Abre el Monitor Serial a `115200` baudios en una ventana de **PowerShell**:
```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" -m platformio device monitor -p COM5 -b 115200
```
*(También puedes usar el ícono del Monitor Serial en VS Code con PlatformIO).*

Presiona una vez el botón **RST** de la ESP32-S3 para mostrar el arranque completo:
- `Firmware Version: v1.2.0`
- Conexión a `Wifi-Blanco` usando las credenciales guardadas en NVS
- Sincronización horaria SNTP (`Ajustando el tiempo usando SNTP hecho!`)
- Conexión MQTT TLS al puerto `8883` (`Conectando... ✓ CONECTADO`)
- Suscripción a `.../in` y `flota/esp32-s3/ota` (`Ya tengo esta versión — OTA ignorado`)
- Lecturas del sensor y publicaciones cada 2 segundos.

---

### Paso 2 — Probar telemetría cifrada en tiempo real (`mosquitto_sub`)
En una **segunda ventana de PowerShell**, suscríbete al broker como usuario backend (`backend_univ`) usando TLS:
```powershell
& "C:\Program Files\mosquitto\mosquitto_sub.exe" -h mqtt-edwar.mooo.com.chickenkiller.com -p 8883 --cafile "C:\Program Files\Git\mingw64\etc\ssl\certs\ca-bundle.crt" -u backend_univ -P Backend123! -t "univ/edificio1/piso2/+/sensor_temp_lab1/out" -v
```
**Qué mostrar:** cada 2 segundos aparecen mensajes como:
```text
univ/edificio1/piso2/ESP32-7C4FADBB4AFC/sensor_temp_lab1/out {"temperatura": 47.3, "humedad": 0.0}
```
Toca la punta del sensor capacitivo o introdúcela hasta la línea en tierra húmeda/agua para mostrar cómo cambia `"humedad"` en tiempo real.

---

### Paso 3 — Probar envío y recepción de alertas (`mosquitto_pub`)
En una **tercera ventana de PowerShell**, envía una alerta al tópico `/in` del dispositivo:
```powershell
& "C:\Program Files\mosquitto\mosquitto_pub.exe" -h mqtt-edwar.mooo.com.chickenkiller.com -p 8883 --cafile "C:\Program Files\Git\mingw64\etc\ssl\certs\ca-bundle.crt" -u backend_univ -P Backend123! -t "univ/edificio1/piso2/ESP32-7C4FADBB4AFC/sensor_temp_lab1/in" -m "ALERT: Humedad critica detectada"
```
**Qué mostrar en el Monitor Serial (Paso 1):**
- Llega el callback (`*** CALLBACK MQTT DISPARADO ***`, `✓ Mensaje ALERT detectado`).
- Durante 60 segundos, junto a cada medición imprime:
  ```text
  [Alerta activa] ALERT: Humedad critica detectada
  ```

---

### Paso 4 — Demostrar seguridad de la ACL del broker (bloqueo de tópicos no autorizados)
Intenta publicar con `sensor_temp_lab1` en el canal de otro dispositivo distinto:
```powershell
& "C:\Program Files\mosquitto\mosquitto_pub.exe" -h mqtt-edwar.mooo.com.chickenkiller.com -p 8883 --cafile "C:\Program Files\Git\mingw64\etc\ssl\certs\ca-bundle.crt" -u sensor_temp_lab1 -P Sensor123! -t "univ/edificio1/piso2/otro-esp32/sensor_temp_lab2/out" -m "intento_no_autorizado"
```
**Qué mostrar:** en `mosquitto_sub` (escuchando `univ/edificio1/piso2/...`) o cambiando `-t "univ/edificio1/#"` en `mosquitto_sub`, ese mensaje **no** pasa porque `acl.conf` impide que un usuario publique en el tópico de otro.

---

### Paso 5 — Demostrar Factory Reset y Portal Cautivo (WiFi Provisioning + NVS)
1. En la ESP32-S3, mantén presionado el botón **BOOT (`GPIO 0`)**, presiona y suelta **RST**, y sigue sosteniendo **BOOT** durante **3+ segundos** hasta ver en el Monitor Serial:
   ```text
   Factory reset: clearing WiFi credentials and restarting...
   ```
2. Al reiniciar sin credenciales en NVS, la placa levantará el AP **`ESP32-Setup-bbad4f7c`** en **`192.168.4.1`**.
3. Conecta tu celular *(sin datos móviles)* o PC a la red WiFi `ESP32-Setup-bbad4f7c`, abre **`http://192.168.4.1`**, ingresa tu SSID (`Wifi-Blanco`) y contraseña, y pulsa **Guardar**.
4. La placa guardará las credenciales en NVS, se reiniciará y volverá a conectarse automáticamente al WiFi y al broker MQTT TLS.

---

### Paso 6 — Demostrar CI/CD y actualización OTA remota desde AWS S3
1. Muestra  en GitHub (`Edwar-Forero/iot-mqtt-tls`) la pestaña **Actions** con el workflow `IoT Firmware CI + OTA` en verde y el bucket privado en AWS S3 (`us-east-2`) con los binarios en `firmware/esp32-s3/`.
2. *(Para hacer un OTA en vivo durante la sustentación)*, deja el Monitor Serial abierto y ejecuta:
   ```powershell
   cd "c:\Users\edwar\Downloads\Cliente MQTTTLS en ESP32-S3\iot-mqtt-tls"
   git commit --allow-empty -m "chore: demo OTA en vivo"
   git push origin main
   git tag v1.2.1
   git push origin v1.2.1
   ```
   *(Cambia `v1.2.1` por `v1.2.2`, `v1.2.3`, etc. si vuelves a repetir la demo, nunca repitas un tag ya usado).*
3. **Qué mostrar en el Monitor Serial (~1–2 minutos después):**
   - Llega el JSON retenido por `flota/esp32-s3/ota` con la URL firmada de S3.
   - La placa descarga el binario por HTTPS verificando `Amazon Root CA 1`, muestra el progreso, guarda la nueva versión en NVS y se reinicia sola arrancando con `Firmware Version: v1.2.1`.

---

### Paso 7 — Al finalizar la demostración
Apaga (**Detener / Stop**) la máquina virtual **`vm-mqtt`** en el **Portal de Azure** para no consumir créditos de cómputo cuando no la estés usando.
