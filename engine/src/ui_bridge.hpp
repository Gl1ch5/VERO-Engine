#pragma once
#include <deque>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace vero {

struct UiBridgeEvent {
    uint64_t seq = 0;
    std::string name;
    std::string payloadJson;
};

// Architectural HTML/CSS/JS In-Game UI Overlay Bridge.
// Connects QuickJS-ng scripts <-> local HTTP/SSE/WebSocket endpoint (127.0.0.1:7777/ui/events)
// and optional Windows WebView2 transparent overlay host.
class UiBridge {
public:
    static constexpr size_t MAX_HISTORY = 128;
    std::mutex mtx;
    std::deque<UiBridgeEvent> engineToUi;
    std::deque<UiBridgeEvent> uiToEngine;
    uint64_t nextSeq = 1;
    std::string htmlEntryPath;

    void pushEngineEvent(const std::string& name, const std::string& payloadJson) {
        std::lock_guard<std::mutex> lk(mtx);
        engineToUi.push_back({nextSeq++, name, payloadJson});
        while (engineToUi.size() > MAX_HISTORY) engineToUi.pop_front();
    }

    void pushUiAction(const std::string& name, const std::string& payloadJson) {
        std::lock_guard<std::mutex> lk(mtx);
        uiToEngine.push_back({nextSeq++, name, payloadJson});
        while (uiToEngine.size() > MAX_HISTORY) uiToEngine.pop_front();
    }

    std::string pollEngineEventsJson(uint64_t sinceSeq) {
        std::lock_guard<std::mutex> lk(mtx);
        std::ostringstream o;
        o << "{\"events\":[";
        bool first = true;
        for (const auto& ev : engineToUi) {
            if (ev.seq <= sinceSeq) continue;
            if (!first) o << ",";
            first = false;
            o << "{\"seq\":" << ev.seq << ",\"name\":\"" << ev.name
              << "\",\"payload\":" << (ev.payloadJson.empty() ? "{}" : ev.payloadJson) << "}";
        }
        o << "]}";
        return o.str();
    }

    std::vector<UiBridgeEvent> drainUiActions() {
        std::lock_guard<std::mutex> lk(mtx);
        std::vector<UiBridgeEvent> out(uiToEngine.begin(), uiToEngine.end());
        uiToEngine.clear();
        return out;
    }
};

} // namespace vero
