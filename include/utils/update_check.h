#pragma once

#include <string>

namespace UpdateCheck {

enum class Status {
    Disabled,
    Idle,
    Checking,
    UpToDate,
    UpdateAvailable,
    Failed,
};

void Start();

std::string LatestVersion();

bool HasNewerRelease();

bool IsUpdateAvailable();

const char* BadgeText();

void AcknowledgeLatest();

Status GetStatus();

const char* ReleasesPageUrl();

}
