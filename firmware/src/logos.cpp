#include "logos.h"

#include <LittleFS.h>
#include <vector>

namespace logos {

struct Entry {
    char code[4];
    uint32_t offset;
    uint16_t length;
};

static std::vector<Entry> index_;
static const char *PATH = "/logos.bin";

bool begin() {
    // Format on first use, so images can be stored even before logos are.
    if (!LittleFS.begin(true)) {
        Serial.println("logos: LittleFS mount failed");
        return false;
    }
    File f = LittleFS.open(PATH, "r");
    if (!f) {
        Serial.println("logos: /logos.bin missing (upload logos.bin in the web panel)");
        return false;
    }
    char magic[4];
    uint16_t n = 0;
    if (f.read((uint8_t *)magic, 4) != 4 || memcmp(magic, "SOKL", 4) != 0 ||
        f.read((uint8_t *)&n, 2) != 2) {
        Serial.println("logos: bad /logos.bin header");
        return false;
    }
    index_.resize(n);
    for (uint16_t i = 0; i < n; i++) {
        uint8_t raw[10];
        if (f.read(raw, 10) != 10) {
            index_.clear();
            return false;
        }
        memcpy(index_[i].code, raw, 4);
        memcpy(&index_[i].offset, raw + 4, 4);
        memcpy(&index_[i].length, raw + 8, 2);
    }
    Serial.printf("logos: %u available\n", (unsigned)n);
    return true;
}

size_t count() { return index_.size(); }

bool load(const String &code, uint8_t &w, uint8_t &h, uint16_t *pixels, size_t maxPixels) {
    if (code.length() == 0 || code.length() > 4 || index_.empty()) return false;
    char key[4] = {0, 0, 0, 0};
    memcpy(key, code.c_str(), code.length());

    // The index is sorted by code.
    size_t lo = 0, hi = index_.size();
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        int c = memcmp(index_[mid].code, key, 4);
        if (c == 0) {
            File f = LittleFS.open(PATH, "r");
            if (!f || !f.seek(index_[mid].offset)) return false;
            uint8_t size[2];
            if (f.read(size, 2) != 2) return false;
            w = size[0];
            h = size[1];
            size_t n = (size_t)w * h;
            if (n > maxPixels) return false;
            return f.read((uint8_t *)pixels, n * 2) == n * 2;
        }
        if (c < 0) lo = mid + 1;
        else hi = mid;
    }
    return false;
}

}  // namespace logos
