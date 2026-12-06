// Local time and {{template}} text, shared by the clock, text, custom and
// notification screens.
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <time.h>

#include <vector>

namespace timeutil {
bool valid();                  // the clock has been set over the network
bool local(struct tm &t);      // false until valid
int minuteOfDay();             // -1 until valid
int weekday();                 // 0 = Sunday, -1 until valid
String format(const char *strftimeFmt);
// Is `nowMin` inside the daily window from..to (wrapping past midnight)?
bool inWindow(int nowMin, int from, int to);
}  // namespace timeutil

namespace tmpl {
// Replaces {{path}} with the value at that path in data, e.g. {{main.temp}}
// or {{list[0].name}}. {{path:1}} rounds a number to 1 decimal place.
// Built-ins: {{time}} 14:05, {{time12}} 2:05 PM, {{date}} Fri 5 Dec,
// {{day}} Friday, {{seconds}} 07.
String expand(const String &tpl, JsonVariantConst data);
JsonVariantConst lookup(JsonVariantConst root, const String &path);
String valueText(JsonVariantConst v, int decimals = -1);
// The data paths a template uses (built-ins excluded).
void paths(const String &tpl, std::vector<String> &out);
// Adds a path to an ArduinoJson filter so parsing keeps only what's needed.
void addToFilter(JsonDocument &filter, const String &path);
}  // namespace tmpl
