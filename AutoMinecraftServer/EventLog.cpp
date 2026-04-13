#include "EventLog.h"

#include <Windows.h>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <winbase.h>

namespace Log
{
    HANDLE Handle = nullptr;

    namespace Private
    {
        std::string_view ToString(Event event)
        {
            switch (event)
            {
                case Event::Success:    return "Success";
                case Event::Info:       return "Info";
                case Event::Warning:    return "Warning";
                case Event::Error:      return "Error";
                default:                return "Unknown";
            }
        }        
    }

    void Initialize(bool standalone)
    {
        if (Handle != nullptr)
        {
            return;
        }

        if (!standalone)
        {
            Handle = RegisterEventSource(nullptr, "Auto Minecraft Server");
            if (Handle == nullptr)
            {
                std::abort(); // PANIC !
            }
        }
    }

    void Shutdown()
    {
        if (Handle == nullptr)
        {
            return;
        }

        DeregisterEventSource(Handle);
        Handle = nullptr;
    }

    void Log(Event event, std::string const& message)
    {
        // Log to console
        std::cout << "[" << Private::ToString(event) << "] " << message << "\n";

        // ReportEvent only if Handle exists 
        if (Handle != nullptr)
        {
            LPCSTR buffer = message.data();
            ReportEvent(Handle, static_cast<WORD>(event), 0, 0, nullptr, 1, 0, &buffer, nullptr);
        }
    }
}