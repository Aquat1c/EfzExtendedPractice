#pragma once
#include <string>

namespace Mission::StateDump {

bool Available();

bool Capture(std::string& outB64, std::string& outErr);

bool Restore(const std::string& b64, std::string& outErr);

}
