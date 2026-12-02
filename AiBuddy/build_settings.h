// Build settings: from secrets.h when it exists (your own builds), otherwise
// these defaults. Nothing secret is built in: Wi-Fi is set up on Buddy's
// setup page, and the robot registers itself with the server on first boot
// (net.h).
#pragma once

#if __has_include("secrets.h")
#include "secrets.h"
#endif

#ifndef WIFI_SSID
#define WIFI_SSID ""
#endif
#ifndef WIFI_PASS
#define WIFI_PASS ""
#endif
// The server's address, without https://
#ifndef SERVER_HOST
#define SERVER_HOST "api.botacle.com"
#endif
// Where owners pair their robot and choose a plan.
#ifndef ACCOUNT_SITE
#define ACCOUNT_SITE "botacle.com"
#endif
