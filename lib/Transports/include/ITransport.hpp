#pragma once
#include <Arduino.h>
#include <map>
#include <vector>
#include "DevicePayload.hpp"


//  ITransport — интерфейс транспорта
//  Каждый транспорт реализует send(payload)


class ITransport {
public:
    // Отправить payload. Возвращает true если успешно.
    virtual bool send(const DevicePayload& payload) = 0;

    // Доступен ли транспорт прямо сейчас?
    virtual bool isAvailable() const = 0;

    // Строковый идентификатор ("wifi", "lora", "lorawan", "mqtt")
    virtual const String& name() const = 0;

    virtual ~ITransport() = default;
};

