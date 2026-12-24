#pragma once
// VERO Engine v0.6.0 — Crash Reporter (Win32 SEH + Signal Handler)

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace vero {

class CrashReporter {
public:
    static void install(const std::string& logPath = "vero_crash.log") {
        crashLogPath() = logPath;
        std::signal(SIGSEGV, onSignal);
        std::signal(SIGABRT, onSignal);
        std::signal(SIGFPE,  onSignal);
        std::signal(SIGILL,  onSignal);
#ifdef _WIN32
        SetUnhandledExceptionFilter(onWin32Exception);
#endif
    }

    static void writeReport(const char* reason, unsigned long code = 0, void* addr = nullptr) {
        std::ofstream f(crashLogPath(), std::ios::out | std::ios::app);
        if (!f.is_open()) return;
        std::time_t t = std::time(nullptr);
        f << "========================================\n";
        f << "VERO Engine v0.6.0 Crash Report\n";
        f << "Time   : " << std::ctime(&t);
        f << "Reason : " << (reason ? reason : "Unknown") << "\n";
        if (code != 0) f << "Code   : 0x" << std::hex << code << std::dec << "\n";
        if (addr != nullptr) f << "Address: " << addr << "\n";
        f << "========================================\n";
        f.flush();
    }

private:
    static std::string& crashLogPath() {
        static std::string p = "vero_crash.log";
        return p;
    }

    static void onSignal(int sig) {
        const char* name = "SIGNAL";
        switch (sig) {
            case SIGSEGV: name = "SIGSEGV (Segmentation Fault)"; break;
            case SIGABRT: name = "SIGABRT (Abort)"; break;
            case SIGFPE:  name = "SIGFPE (Floating Point Exception)"; break;
            case SIGILL:  name = "SIGILL (Illegal Instruction)"; break;
        }
        writeReport(name, static_cast<unsigned long>(sig), nullptr);
        std::fprintf(stderr, "[VERO CrashReporter] Fatal %s — report written to %s\n",
                     name, crashLogPath().c_str());
        std::fflush(stderr);
        std::_Exit(128 + sig);
    }

#ifdef _WIN32
    static LONG WINAPI onWin32Exception(EXCEPTION_POINTERS* ep) {
        unsigned long code = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0;
        void* addr = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionAddress : nullptr;
        writeReport("Win32 Structured Exception (SEH)", code, addr);
        std::fprintf(stderr, "[VERO CrashReporter] Win32 SEH 0x%08lX at %p — report written to %s\n",
                     code, addr, crashLogPath().c_str());
        std::fflush(stderr);
        return EXCEPTION_EXECUTE_HANDLER;
    }
#endif
};

} // namespace vero
