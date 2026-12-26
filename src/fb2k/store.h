#pragma once
#include "../core/settings.h"
namespace led6 {
// Solo thread principale.
const Settings& currentSettings();
void commitSettings(const Settings& s);
unsigned settingsRevision();
}
