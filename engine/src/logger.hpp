#pragma once
// VERO Engine v0.6.0 — Thread-Safe Ring-Buffer Logger + File Sink

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

namespace vero {

enum class LogLevel : int {
    Trace = 0,
    Info  = 1,
    Warn  = 2,
    Error = 3
};

struct LogEntry {
    LogLevel    level = LogLevel::Info;
    std::string timestamp;
    std::string category;
    std::string message;
};

class Logger {
public:
    static Logger& instance() {
        static Logger inst;
        return inst;
    }

    void initFileSink(const std::string& path = "vero_engine.log") {
        std::lock_guard<std::mutex> lock(mtx_);
        if (file_.is_open()) file_.close();
        filePath_ = path;
        file_.open(path, std::ios::out | std::ios::trunc);
    }

    void setMaxEntries(size_t n) {
        std::lock_guard<std::mutex> lock(mtx_);
        maxEntries_ = n > 16 ? n : 16;
        while (ring_.size() > maxEntries_) ring_.pop_front();
    }

    void setMinLevel(LogLevel lvl) {
        std::lock_guard<std::mutex> lock(mtx_);
        minLevel_ = lvl;
    }

    void log(LogLevel level, const std::string& category, const std::string& msg) {
        std::lock_guard<std::mutex> lock(mtx_);
        if (static_cast<int>(level) < static_cast<int>(minLevel_)) return;

        LogEntry e;
        e.level     = level;
        e.timestamp = nowString();
        e.category  = category.empty() ? "VERO" : category;
        e.message   = msg;

        ring_.push_back(e);
        if (ring_.size() > maxEntries_) ring_.pop_front();

        const char* lvlStr = levelTag(level);
        std::string line = "[" + e.timestamp + "][" + lvlStr + "][" + e.category + "] " + e.message;

        if (level == LogLevel::Error) {
            std::fprintf(stderr, "%s\n", line.c_str());
            std::fflush(stderr);
        } else {
            std::fprintf(stdout, "%s\n", line.c_str());
            std::fflush(stdout);
        }

        if (file_.is_open()) {
            file_ << line << "\n";
            file_.flush();
        }
    }

    void logf(LogLevel level, const char* category, const char* fmt, ...) {
        char buf[2048];
        va_list args;
        va_start(args, fmt);
        std::vsnprintf(buf, sizeof(buf), fmt, args);
        va_end(args);
        log(level, category ? category : "VERO", buf);
    }

    std::vector<LogEntry> getEntries(size_t maxCount = 256) const {
        std::lock_guard<std::mutex> lock(mtx_);
        std::vector<LogEntry> out;
        if (ring_.empty()) return out;
        size_t start = ring_.size() > maxCount ? ring_.size() - maxCount : 0;
        out.reserve(ring_.size() - start);
        for (size_t i = start; i < ring_.size(); ++i) out.push_back(ring_[i]);
        return out;
    }

    void clear() {
        std::lock_guard<std::mutex> lock(mtx_);
        ring_.clear();
    }

    static const char* levelTag(LogLevel l) {
        switch (l) {
            case LogLevel::Trace: return "TRACE";
            case LogLevel::Info:  return "INFO";
            case LogLevel::Warn:  return "WARN";
            case LogLevel::Error: return "ERROR";
        }
        return "INFO";
    }

private:
    Logger() = default;
    ~Logger() {
        if (file_.is_open()) file_.close();
    }

    static std::string nowString() {
        using namespace std::chrono;
        auto now = system_clock::now();
        auto t = system_clock::to_time_t(now);
        auto ms = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
        std::tm tmBuf{};
#ifdef _WIN32
        localtime_s(&tmBuf, &t);
#else
        localtime_r(&t, &tmBuf);
#endif
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d.%03d",
                      tmBuf.tm_hour, tmBuf.tm_min, tmBuf.tm_sec, static_cast<int>(ms.count()));
        return std::string(buf);
    }

    mutable std::mutex mtx_;
    std::deque<LogEntry> ring_;
    size_t maxEntries_ = 1024;
    LogLevel minLevel_ = LogLevel::Info;
    std::string filePath_;
    std::ofstream file_;
};

#define VERO_LOG_INFO(cat, ...)  ::vero::Logger::instance().logf(::vero::LogLevel::Info,  cat, __VA_ARGS__)
#define VERO_LOG_WARN(cat, ...)  ::vero::Logger::instance().logf(::vero::LogLevel::Warn,  cat, __VA_ARGS__)
#define VERO_LOG_ERROR(cat, ...) ::vero::Logger::instance().logf(::vero::LogLevel::Error, cat, __VA_ARGS__)

} // namespace vero
