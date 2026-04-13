#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <system_error>
#include <thread>
#include <chrono>
#include <string_view>

#define NOMINMAX
#include <Windows.h>
#include <winsvc.h>

#include "EventLog.h"
#include "MinecraftServer.h"
#include "popl.hpp"

namespace Private
{
    bool GetExecutablePath(std::filesystem::path& path)
    {
        char exePath[MAX_PATH];
        if (GetModuleFileName(nullptr,  exePath, MAX_PATH))
        {
            path = exePath;
            return true;
        }

        return false;
    }

    bool GetServerDirectory(std::filesystem::path& path)
    {
        if (GetExecutablePath(path))
        {
            path = path.parent_path() / "Server";
            return true;
        }

        return false;
    }
}

namespace Service
{
    std::shared_ptr<popl::Option> Standalone;

    const std::string_view Name = "Auto Minecraft Server";
    SERVICE_STATUS Status;
    SERVICE_STATUS_HANDLE Handle = nullptr;
    std::unique_ptr<MinecraftServer> Server;

    void SendStatusUpdate()
    {
        if (!Standalone->is_set())
        {
            SetServiceStatus(Handle, &Status);
        }
    }

    void WINAPI ControlHandler(DWORD control)
    {
        switch (control)
        {
        case SERVICE_CONTROL_STOP:
            if (Status.dwCurrentState != SERVICE_RUNNING)
            {
                break;
            }
            
            Status.dwControlsAccepted = 0;
            Status.dwCurrentState = SERVICE_STOP_PENDING;
            SendStatusUpdate();

            Server->Stop();

            Status.dwCurrentState = SERVICE_STOP;
            SendStatusUpdate();
            break;
        }
    }

    void WINAPI Main(DWORD argc, char** argv)
    {
        if (!Standalone->is_set())
        {
            Handle = RegisterServiceCtrlHandler(Name.data(), ControlHandler);
            if (Handle == nullptr)
            {
                Log::Error("Main: Failed to RegisterServiceCtrlHandler");
                return;
            }
        }

        std::memset(&Status, 0, sizeof(SERVICE_STATUS));
        Status.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
        Status.dwControlsAccepted = 0;
        Status.dwCurrentState = SERVICE_START_PENDING;
        SendStatusUpdate();

        // TODO : Check perms on ServerDirectory

        // Initialize the Server
        std::filesystem::path serverDirectory;
        if (!Private::GetServerDirectory(serverDirectory))
        {
            Status.dwCurrentState = SERVICE_STOP;
            SendStatusUpdate();
            return;
        }
        Server = std::make_unique<MinecraftServer>(serverDirectory);
        //TODO : read a config file instead of hardcoding this
        Server->ExcludeFileFromUpdate("server.properties");
        Server->ExcludeFileFromUpdate("allowlist.json");
        Server->ExcludeFileFromUpdate("permissions.json");

        // Since Update & Start are likely lengthy functions we need to launch asynchronously
        std::thread serverThread([]() -> void 
        {
            Server->Update();
            Server->Start();

            Status.dwControlsAccepted |= SERVICE_ACCEPT_STOP;
            SendStatusUpdate();

            Server->WaitProcess();
        });

        Status.dwCurrentState = SERVICE_RUNNING;
        SendStatusUpdate();

        serverThread.join();

        //Cleanup the Server
        Server.reset();
    }

    void Install()
    {
        SC_HANDLE scm = OpenSCManager(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
        if (scm == nullptr)
        {
            Log::Error("Install: Failed to OpenSCManager");
            return;
        }

        std::filesystem::path exePath;
        if (!Private::GetExecutablePath(exePath))
        {
            Log::Error("Install: Failed to Private::GetExecutablePath");
            CloseServiceHandle(scm);
            return;
        }

        std::filesystem::path serverDirectory;
        if (!Private::GetServerDirectory(serverDirectory))
        {
            Log::Error("Install: Failed to Private::GetServerDirectory");
            CloseServiceHandle(scm);
            return;
        }

        if (!std::filesystem::exists(serverDirectory) && !std::filesystem::create_directories(serverDirectory))
        {
            Log::Error("Install: Failed to Create Server Directory");
            CloseServiceHandle(scm);
            return;
        }

        std::error_code error;
        std::filesystem::permissions(serverDirectory, std::filesystem::perms::all, std::filesystem::perm_options::replace, error);
        if (error)
        {
            Log::Error("Install: Failed to change Server Directory permissions");
            CloseServiceHandle(scm);
            return;
        }

        std::string quotedExePath = "\"" + exePath.u8string() + "\"";
        SC_HANDLE service = CreateService(
            scm,
            Name.data(),
            Name.data(),
            SERVICE_ALL_ACCESS,
            SERVICE_WIN32_OWN_PROCESS,
            SERVICE_AUTO_START,
            SERVICE_ERROR_NORMAL,
            quotedExePath.c_str(),
            nullptr,
            nullptr,
            nullptr,
            nullptr,
            nullptr
        );

        if (service == nullptr)
        {
            Log::Error("Install: Failed to CreateService");
            CloseServiceHandle(scm);
            return;
        }

        Log::Success("Install: '"+ std::string(Name) + "' installed successfully");
        CloseServiceHandle(service);
        CloseServiceHandle(scm);
    }

    void Uninstall()
    {
        SC_HANDLE scm = OpenSCManager(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
        if (scm == nullptr)
        {
            Log::Error("Uninstall: Failed to OpenSCManager");
            return;
        }

        std::string serviceExecutable = "\"" + std::filesystem::current_path().u8string() + "\"";
        SC_HANDLE service = OpenService(
            scm,
            Name.data(),
            DELETE
        );

        if (service == nullptr)
        {
            Log::Error("Uninstall: Failed to OpenService");
        }
        else
        {
            if (!DeleteService(service))
            {
                Log::Error("Uninstall: Failed to DeleteService");
            }
            else
            {
                Log::Success("Uninstall: '" + std::string(Name) + "' uninstalled successfully");
            }
            CloseServiceHandle(service);
        }
        CloseServiceHandle(scm);
    }

    void Execute(bool standalone)
    {
        if (standalone)
        {
            //Simulate Service execution but with threads
            std::thread inputHandler([]() -> void
            {
                std::cout << "Waiting for Server startup...\n";
                //Wait for Server Update + Start
                while (!Server || !Server->IsRunning())
                {
                    using namespace std::chrono_literals;
                    std::this_thread::sleep_for(1s);
                }
                std::cout << "Press <Enter> to simulate service stop...\n";
                std::cin.get();
                ControlHandler(SERVICE_CONTROL_STOP);
            });

            std::thread serviceMain([] () -> void { Main(0, nullptr); });

            inputHandler.join();
            serviceMain.join();
        }
        else
        {
            // Execute as a Windows Service
            SERVICE_TABLE_ENTRY service[] =
            {
                { const_cast<char*>(Service::Name.data()), Service::Main },
                { nullptr, nullptr }
            };

            if (!StartServiceCtrlDispatcher(service))
            {
                Log::Error("Execute: Failed to StartServiceCtrlDispatcher");
            }
        }
    }
}

int main(int argc, char** argv)
{
    popl::OptionParser op("Valid Options");
    auto help_option = op.add<popl::Switch>("h", "help", "produce help message");
    auto install_option = op.add<popl::Switch>("i", "install", "install the service and exit");
    auto uninstall_option = op.add<popl::Switch>("u", "uninstall", "uninstall the service and exit");
    Service::Standalone = op.add<popl::Switch>("s", "standalone", "run the program as a standalone app (by default the app considers itself as a Windows Service)");
    op.parse(argc, argv);

    uint64_t activeOptions = 0;
    if (install_option->is_set()) activeOptions++;
    if (uninstall_option->is_set()) activeOptions++;
    if (Service::Standalone->is_set()) activeOptions++;
    if (help_option->is_set() || activeOptions >= 2)
    {
        std::cout << op << "\n";
        return 1;
    }

    Log::Initialize(Service::Standalone->is_set());

    if (install_option->is_set())
    {
        Service::Install();
    }
    else if (uninstall_option->is_set())
    {
        Service::Uninstall();
    }
    else
    {
        Service::Execute(Service::Standalone->is_set());
    }

    Log::Shutdown();
}