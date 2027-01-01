//
//  SmartSwitchKey.cpp
//  OpenKey
//
//  Created by Tuyen on 8/13/19.
//  Copyright © 2019 Tuyen Mai. All rights reserved.
//

#include "SmartSwitchKey.h"
#include <map>
#include <iostream>
#include <memory.h>

namespace {

unsigned char toLowerAsciiChar(char ch) {
    unsigned char raw = static_cast<unsigned char>(ch);
    if (raw >= 'A' && raw <= 'Z') {
        return static_cast<unsigned char>(raw - 'A' + 'a');
    }
    return raw;
}

struct AppIdLess {
    bool operator()(const string& lhs, const string& rhs) const {
        size_t len = lhs.size() < rhs.size() ? lhs.size() : rhs.size();
        for (size_t i = 0; i < len; ++i) {
            unsigned char cl = toLowerAsciiChar(lhs[i]);
            unsigned char cr = toLowerAsciiChar(rhs[i]);
            if (cl != cr) {
                return cl < cr;
            }
        }
        return lhs.size() < rhs.size();
    }
};

bool isSameAppId(const string& lhs, const string& rhs) {
    if (lhs.size() != rhs.size()) {
        return false;
    }
    for (size_t i = 0; i < lhs.size(); ++i) {
        if (toLowerAsciiChar(lhs[i]) != toLowerAsciiChar(rhs[i])) {
            return false;
        }
    }
    return true;
}

}

static map<string, Int8, AppIdLess> smartSwitchApps;
static bool hasCachedApp = false;
static string cachedAppId;
static Int8 cachedStatus = 0;

void initSmartSwitchKey(const Byte* pData, const int& size) {
    smartSwitchApps.clear();
    hasCachedApp = false;
    cachedAppId.clear();
    cachedStatus = 0;
    if (pData == NULL) return;
    Uint16 count = 0;
    Uint32 cursor = 0;
    if (size >= 2) {
        memcpy(&count, pData + cursor, 2);
        cursor += 2;
    }
    Uint8 bundleIdSize;
    Uint8 value;
    for (int i = 0; i < count; i++) {
        bundleIdSize = pData[cursor++];
        string bundleId((char*)pData + cursor, bundleIdSize);
        cursor += bundleIdSize;
        value = pData[cursor++];
        auto it = smartSwitchApps.find(bundleId);
        if (it != smartSwitchApps.end()) {
            it->second = static_cast<Int8>(value);
        } else {
            smartSwitchApps[bundleId] = static_cast<Int8>(value);
        }
    }
}

void getSmartSwitchKeySaveData(vector<Byte>& outData) {
    outData.clear();
    Uint16 count = (Uint16)smartSwitchApps.size();
    outData.push_back((Byte)count);
    outData.push_back((Byte)(count >> 8));

    for (auto it = smartSwitchApps.begin(); it != smartSwitchApps.end(); ++it) {
        outData.push_back((Byte)it->first.length());
        for (size_t j = 0; j < it->first.length(); j++) {
            outData.push_back(it->first[j]);
        }
        outData.push_back(it->second);
    }
}

int findAppInputMethodStatus(const string& bundleId) {
    if (hasCachedApp && isSameAppId(cachedAppId, bundleId)) {
        return static_cast<unsigned char>(cachedStatus);
    }
    auto it = smartSwitchApps.find(bundleId);
    if (it != smartSwitchApps.end()) {
        hasCachedApp = true;
        cachedAppId = it->first;
        cachedStatus = it->second;
        return static_cast<unsigned char>(it->second);
    }
    return -1;
}

int getAppInputMethodStatus(const string& bundleId, const int& currentInputMethod) {
    int found = findAppInputMethodStatus(bundleId);
    if (found != -1) {
        return found;
    }
    Int8 status = static_cast<Int8>(currentInputMethod);
    smartSwitchApps[bundleId] = status;
    hasCachedApp = true;
    cachedAppId = bundleId;
    cachedStatus = status;
    return -1;
}

void setAppInputMethodStatus(const string& bundleId, const int& language) {
    Int8 status = static_cast<Int8>(language);
    auto it = smartSwitchApps.find(bundleId);
    if (it != smartSwitchApps.end()) {
        it->second = status;
        hasCachedApp = true;
        cachedAppId = it->first;
        cachedStatus = status;
        return;
    }
    smartSwitchApps[bundleId] = status;
    hasCachedApp = true;
    cachedAppId = bundleId;
    cachedStatus = status;
}

void getAllSmartSwitchApps(map<string, Int8>& outApps) {
    outApps.clear();
    for (const auto& entry : smartSwitchApps) {
        outApps[entry.first] = entry.second;
    }
}

void setSmartSwitchApps(const map<string, Int8>& apps) {
    smartSwitchApps.clear();
    for (const auto& entry : apps) {
        auto it = smartSwitchApps.find(entry.first);
        if (it != smartSwitchApps.end()) {
            it->second = entry.second;
        } else {
            smartSwitchApps[entry.first] = entry.second;
        }
    }
    hasCachedApp = false;
    cachedAppId.clear();
    cachedStatus = 0;
}

bool removeAppInputMethodStatus(const string& bundleId) {
    auto it = smartSwitchApps.find(bundleId);
    if (it == smartSwitchApps.end()) {
        return false;
    }
    if (hasCachedApp && isSameAppId(cachedAppId, it->first)) {
        hasCachedApp = false;
        cachedAppId.clear();
        cachedStatus = 0;
    }
    smartSwitchApps.erase(it);
    return true;
}
