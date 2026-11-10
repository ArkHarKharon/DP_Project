#include "HttpTransport.hpp"
#include "WiFiManager.hpp"
#include "AppConfig.hpp"
#include <WiFiClient.h>
#include <WiFiClientSecure.h>

HttpTransport& HttpTransport::instance() {
    static HttpTransport inst;
    return inst;
}

bool HttpTransport::isAvailable() const {
    return WiFiManager::instance().isConnected() &&
           !AppConfig::instance().integrations.servers.empty();
}

bool HttpTransport::send(const DevicePayload& payload) {
    if (!isAvailable()) return false;

    String json = payload.toJSONString();
    bool anyOk = false;

    for (const auto& srv : AppConfig::instance().integrations.servers) {
        String url = srv.url;
        bool isHttps = url.startsWith("https://");

        // Парсим URL
        int protocolEnd = url.indexOf("://");
        if (protocolEnd == -1) {
            Serial.println("[HttpTransport] Неверный URL");
            continue;
        }
        int start = protocolEnd + 3;
        int pathStart = url.indexOf('/', start);
        String hostPort = (pathStart == -1) ? url.substring(start) : url.substring(start, pathStart);
        String host;
        uint16_t port;
        int colonPos = hostPort.indexOf(':');
        if (colonPos != -1) {
            host = hostPort.substring(0, colonPos);
            port = hostPort.substring(colonPos + 1).toInt();
        } else {
            host = hostPort;
            port = isHttps ? 443 : 80;
        }
        if (port == 0) port = isHttps ? 443 : 80;

        String path = "/api/v1/" + srv.token + "/telemetry";

        Serial.printf("[HttpTransport] host=%s, port=%u, path=%s\n", host.c_str(), port, path.c_str());
        Serial.printf("[HttpTransport] body=%s\n", json.c_str());

        // Формируем HTTP-запрос
        String request = "POST " + path + " HTTP/1.1\r\n";
        request += "Host: " + host + "\r\n";
        request += "Content-Type: application/json\r\n";
        request += "Content-Length: " + String(json.length()) + "\r\n";
        request += "Connection: close\r\n";
        request += "\r\n";
        request += json;

        // Подключаемся и отправляем
        bool success = false;
        _code = -1;

        if (isHttps) {
            WiFiClientSecure client;
            client.setInsecure();
            client.setTimeout(10000);
            if (client.connect(host.c_str(), port)) {
                client.print(request);
                // Читаем ответ
                unsigned long timeout = millis() + 5000;
                while (client.connected() && millis() < timeout) {
                    while (client.available()) {
                        String line = client.readStringUntil('\n');
                        // Ищем строку статуса
                        if (line.startsWith("HTTP/1.")) {
                            int codeStart = 9; // после "HTTP/1.1 "
                            int codeEnd = line.indexOf(' ', codeStart);
                            if (codeEnd == -1) codeEnd = line.length();
                            String codeStr = line.substring(codeStart, codeEnd);
                            _code = codeStr.toInt();
                            if (_code == 200 || _code == 201) success = true;
                            Serial.printf("[HttpTransport] HTTP код: %d\n", _code);
                        }
                        // Для отладки можно вывести весь ответ:
                        // Serial.println(line);
                    }
                    delay(10);
                }
                client.stop();
            } else {
                Serial.println("[HttpTransport] Не удалось подключиться по HTTPS");
            }
        } else {
            WiFiClient client;
            client.setTimeout(10000);
            if (client.connect(host.c_str(), port)) {
                client.print(request);
                unsigned long timeout = millis() + 5000;
                while (client.connected() && millis() < timeout) {
                    while (client.available()) {
                        String line = client.readStringUntil('\n');
                        if (line.startsWith("HTTP/1.")) {
                            int codeStart = 9;
                            int codeEnd = line.indexOf(' ', codeStart);
                            if (codeEnd == -1) codeEnd = line.length();
                            String codeStr = line.substring(codeStart, codeEnd);
                            _code = codeStr.toInt();
                            if (_code == 200 || _code == 201) success = true;
                            Serial.printf("[HttpTransport] HTTP код: %d\n", _code);
                        }
                        // Для отладки:
                        // Serial.println(line);
                    }
                    delay(10);
                }
                client.stop();
            } else {
                Serial.println("[HttpTransport] Не удалось подключиться по HTTP");
            }
        }

        if (success) {
            anyOk = true;
            Serial.println("[HttpTransport] Успешно");
        } else {
            Serial.printf("[HttpTransport] Ошибка: %s → %d\n", url.c_str(), _code);
        }
    }

    return anyOk;
}