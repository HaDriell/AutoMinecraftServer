#pragma once

#include <cstdint>
#include <string>

namespace Log
{
    enum class Event : uint16_t
    {
        Success = 0x0000,
        Error   = 0x0001,
        Info    = 0x0004,
        Warning = 0x0002,
    };

    void Initialize(bool standalone);
    void Shutdown();

    void Log(Event event, std::string const& message);

    inline void Success(std::string const& message)    { Log(Event::Success, message); }
    inline void Info(std::string const& message)       { Log(Event::Info, message); }
    inline void Warning(std::string const& message)    { Log(Event::Warning, message); }
    inline void Error(std::string const& message)      { Log(Event::Error, message); }
}