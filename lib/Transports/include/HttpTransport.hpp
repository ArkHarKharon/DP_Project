#pragma once
#include "ITransport.hpp"

class HttpTransport : public ITransport {
private:
    int _code = -1;

public:
    static HttpTransport& instance();
    bool send(const DevicePayload& payload) override;
    bool isAvailable() const override;
    const String& name() const override { static String n = "wifi"; return n; }
    int getCode() const { return _code; };
};