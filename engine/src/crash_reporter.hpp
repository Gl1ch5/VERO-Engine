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
        f << "VERO Engine v0.6.2 Crash Report\n";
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
        const char* msg = "[VERO CrashReporter] Fatal signal received\n";
        switch (sig) {
            case SIGSEGV: msg = "[VERO CrashReporter] Fatal SIGSEGV (Segmentation Fault)\n"; break;
            case SIGABRT: msg = "[VERO CrashReporter] Fatal SIGABRT (Abort)\n"; break;
            case SIGFPE:  msg = "[VERO CrashReporter] Fatal SIGFPE (Floating Point Exception)\n"; break;
            case SIGILL:  msg = "[VERO CrashReporter] Fatal SIGILL (Illegal Instruction)\n"; break;
        }
#ifdef _WIN32
        HANDLE hErr = GetStdHandle(STD_ERROR_HANDLE);
        if (hErr && hErr != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            DWORD len = 0; while (msg[len]) ++len;
            WriteFile(hErr, msg, len, &written, nullptr);
        }
#else
        size_t len = 0; while (msg[len]) ++len;
        (void)fwrite(msg, 1, len, stderr);
#endif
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
