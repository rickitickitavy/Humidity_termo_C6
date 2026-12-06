#pragma once

#include "RadioMode.h"

enum class RadioUiRequestStatus {
    Accepted = 0,
    AlreadyZigbee = 1,
    Busy = 2,
};

RadioUiRequestStatus radioUiRequestSwitchToZigbee();
RadioUiRequestStatus radioUiRequestPairZigbee();
TransportMode radioUiActiveTransport();
bool radioUiMqttConnected();
