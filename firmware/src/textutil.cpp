#include "textutil.h"

namespace timeutil {

bool valid() { return time(nullptr) > 1700000000; }

bool local(struct tm &t) {
    if (!valid()) return false;
    time_t now = time(nullptr);
    localtime_r(&now, &t);
    return true;
}

int minuteOfDay() {
    struct tm t;
    return local(t) ? t.tm_hour * 60 + t.tm_min : -1;
}

int weekday() {
    struct tm t;
    return local(t) ? t.tm_wday : -1;
}

String format(const char *fmt) {
    struct tm t;
    if (!local(t)) return "--:--";
    char buf[48];
    strftime(buf, sizeof buf, fmt, &t);
    return buf;
}

bool inWindow(int now, int from, int to) {
    if (from < 0 || to < 0 || from == to) return true;
    return from < to ? (now >= from && now < to) : (now >= from || now < to);
}

}  // namespace timeutil

namespace tmpl {

// Splits "list[0].main.temp" into list, #0, main, temp (indexes start with #).
static void tokens(const String &path, std::vector<String> &out) {
    String cur;
    for (size_t i = 0; i < path.length(); i++) {
        char c = path[i];
        if (c == '.' || c == '[' || c == ']') {
            if (cur.length()) out.push_back(cur);
            cur = "";
            if (c == '[') cur = "#";
            continue;
        }
        cur += c;
    }
    if (cur.length()) out.push_back(cur);
    // "data.0.x" means index 0 too.
    for (String &t : out) {
        bool digits = t.length() > 0;
        for (char c : t) digits &= isdigit(c) != 0;
        if (digits) t = "#" + t;
    }
}

JsonVariantConst lookup(JsonVariantConst v, const String &path) {
    std::vector<String> t;
    tokens(path, t);
    for (const String &k : t) {
        if (k.startsWith("#")) v = v[k.substring(1).toInt()];
        else v = v[k];
        if (v.isNull()) break;
    }
    return v;
}

String valueText(JsonVariantConst v, int decimals) {
    if (v.isNull()) return "-";
    if (v.is<bool>()) return v.as<bool>() ? "yes" : "no";
    if (v.is<long long>() && decimals < 0) return String((long)v.as<long long>());
    if (v.is<double>()) {
        double d = v.as<double>();
        if (decimals >= 0) return String(d, decimals);
        if (fabs(d - lround(d)) < 0.005) return String(lround(d));
        String s = String(d, 2);
        while (s.endsWith("0")) s.remove(s.length() - 1);
        return s;
    }
    if (v.is<const char *>()) return v.as<const char *>();
    String s;
    serializeJson(v, s);
    return s;
}

static String builtin(const String &name) {
    if (name == "time") return timeutil::format("%H:%M");
    if (name == "time12") {
        String s = timeutil::format("%I:%M %p");
        return s.startsWith("0") ? s.substring(1) : s;
    }
    if (name == "date") {
        String s = timeutil::format("%a %d %b");
        return s.length() > 4 && s[4] == '0' ? s.substring(0, 4) + s.substring(5) : s;
    }
    if (name == "day") return timeutil::format("%A");
    if (name == "seconds") return timeutil::format("%S");
    return String();
}

static bool isBuiltin(const String &n) {
    return n == "time" || n == "time12" || n == "date" || n == "day" || n == "seconds";
}

String expand(const String &tpl, JsonVariantConst data) {
    String out;
    int i = 0;
    while (true) {
        int a = tpl.indexOf("{{", i);
        if (a < 0) break;
        int b = tpl.indexOf("}}", a + 2);
        if (b < 0) break;
        out += tpl.substring(i, a);
        String expr = tpl.substring(a + 2, b);
        expr.trim();
        int decimals = -1;
        int colon = expr.lastIndexOf(':');
        if (colon > 0) {
            decimals = expr.substring(colon + 1).toInt();
            expr = expr.substring(0, colon);
        }
        if (isBuiltin(expr)) out += builtin(expr);
        else out += valueText(lookup(data, expr), decimals);
        i = b + 2;
    }
    out += tpl.substring(i);
    return out;
}

void paths(const String &tpl, std::vector<String> &out) {
    int i = 0;
    while (true) {
        int a = tpl.indexOf("{{", i);
        if (a < 0) return;
        int b = tpl.indexOf("}}", a + 2);
        if (b < 0) return;
        String expr = tpl.substring(a + 2, b);
        expr.trim();
        int colon = expr.lastIndexOf(':');
        if (colon > 0) expr = expr.substring(0, colon);
        if (expr.length() && !isBuiltin(expr)) out.push_back(expr);
        i = b + 2;
    }
}

// (Recursive because assigning to a JsonVariant writes through it rather than
// re-pointing it.)
static void addPath(JsonVariant v, const std::vector<String> &t, size_t i) {
    if (i == t.size()) {
        v.set(true);  // keep this whole value
        return;
    }
    if (v.is<bool>()) return;  // an ancestor is already kept whole
    const String &k = t[i];
    if (k.startsWith("#")) {
        // A filter array's first element applies to every element.
        JsonArray arr = v.is<JsonArray>() ? v.as<JsonArray>() : v.to<JsonArray>();
        if (arr.size() == 0) arr.add<JsonVariant>();
        addPath(arr[0], t, i + 1);
    } else {
        JsonObject o = v.is<JsonObject>() ? v.as<JsonObject>() : v.to<JsonObject>();
        JsonVariant child = o[k].isNull() ? o[k].to<JsonVariant>() : o[k].as<JsonVariant>();
        addPath(child, t, i + 1);
    }
}

void addToFilter(JsonDocument &filter, const String &path) {
    std::vector<String> t;
    tokens(path, t);
    if (t.empty()) return;
    if (filter.isNull()) {
        if (t[0].startsWith("#")) filter.to<JsonArray>();
        else filter.to<JsonObject>();
    }
    addPath(filter.as<JsonVariant>(), t, 0);
}

}  // namespace tmpl
