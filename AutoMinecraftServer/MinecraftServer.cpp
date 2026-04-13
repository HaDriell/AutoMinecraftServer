#include "MinecraftServer.h"

#include "EventLog.h"
#include "httplib.h"
#include "json.hpp"
#include <algorithm>
#include <cstdint>
#include <errhandlingapi.h>
#include <winerror.h>
using json = nlohmann::json;

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <Windows.h>
#include <zip.h>

MinecraftServer::MinecraftServer(std::filesystem::path const& workingDirectory)
    : m_WorkingDirectory(workingDirectory)
    , m_Process(nullptr)
    , m_Stdin(nullptr)
{
}

MinecraftServer::~MinecraftServer()
{
    Stop();
}

void MinecraftServer::Start()
{
    if (IsRunning()) return;

    SECURITY_ATTRIBUTES securityAttributes;
    std::memset(&securityAttributes, 0, sizeof(SECURITY_ATTRIBUTES));
    securityAttributes.nLength = sizeof(SECURITY_ATTRIBUTES);
    securityAttributes.bInheritHandle = true;
    securityAttributes.lpSecurityDescriptor = nullptr;

    HANDLE stdinRead = nullptr;
    HANDLE stdinWrite = nullptr;

    if (!CreatePipe(&stdinRead, &stdinWrite, &securityAttributes, 0))
    {
        Log::Error("Failed CreatePipe: " + std::to_string(GetLastError()));
        return;
    }

    if (!SetHandleInformation(stdinWrite, HANDLE_FLAG_INHERIT, 0))
    {
        Log::Error("Failed SetHandleInformation: " + std::to_string(GetLastError()));
        return;
    }

    PROCESS_INFORMATION processInfo;
    std::memset(&processInfo, 0, sizeof(PROCESS_INFORMATION));

    STARTUPINFO startupInfo;
    std::memset(&startupInfo, 0, sizeof(STARTUPINFO));
    startupInfo.cb = sizeof(STARTUPINFO);
    startupInfo.hStdInput = stdinRead;
    startupInfo.dwFlags |= STARTF_USESTDHANDLES;

    std::filesystem::path exe = m_WorkingDirectory / "bedrock_server.exe";
    std::string quotedExe = "\"" + exe.u8string() + "\"";

    if (!CreateProcess(
        nullptr,
        const_cast<char*>(quotedExe.c_str()),
        nullptr,
        nullptr,
        true,
        0,
        nullptr,
        nullptr,
        &startupInfo,
        &processInfo))
    {
        Log::Error("Failed CreateProcess: " + std::to_string(GetLastError()) + " Tried to launch '" + quotedExe + "'");
        return;
    }
    m_Process = processInfo.hProcess;
    m_Stdin = stdinWrite;
    CloseHandle(processInfo.hThread);
    CloseHandle(stdinRead);
}

void MinecraftServer::Stop()
{
    if (!IsRunning()) return;

    SendCommand("stop\n");

    if (WaitForSingleObject(m_Process, 30'000) == WAIT_TIMEOUT)
    {
        Log::Warning("Server process takes too long to shutdown... Terminating process by force now.");
        TerminateProcess(m_Process, 0);
    }

    CloseHandle(m_Stdin);
    CloseHandle(m_Process);

    m_Stdin = nullptr;
    m_Process = nullptr;
}

bool MinecraftServer::IsRunning() const
{
    if (m_Process == nullptr)
    {
        return false;
    }

    if (WaitForSingleObject(m_Process, 0) == WAIT_TIMEOUT)
    {
        return true;
    }

    return false;
}

void MinecraftServer::WaitProcess() const
{
    while (IsRunning())
    {
        if (WaitForSingleObject(m_Process, 1'000) != WAIT_TIMEOUT)
        {
            break;
        }
    }
}

void MinecraftServer::SendCommand(std::string const& command) const
{
    if (m_Stdin == nullptr) return;

    DWORD written = 0;
    while (written < command.size())
    {
        if (!WriteFile(m_Stdin, command.data(), command.size(), &written, nullptr))
        {
            Log::Error("Failed WriteFile: " + std::to_string(GetLastError()));
            break;
        }
    }
}

namespace Private
{
    constexpr std::string_view Scheme("https://");

    bool SplitSchemeAndUrl(std::string const& url, std::string& prefix, std::string& suffix)
    {
        auto index = url.find_first_of('/', Scheme.size());

        if (index == std::string::npos)
        {
            return false;
        }

        prefix = url.substr(0, index);
        suffix = url.substr(index);

        return true;
    }
}

void MinecraftServer::Update()
{
    if (IsRunning())
    {
        return;
    }

    //Query the downloadUrl from official source
    std::string downloadUrl = GetLatestServerUrl();
    if (downloadUrl.empty())
    {
        return;
    }

    std::filesystem::path link(downloadUrl);
    if (!link.has_filename())
    {
        return; // WTF Not a file ?
    }

    std::filesystem::path archivePath = m_WorkingDirectory / link.filename();
    if (std::filesystem::exists(archivePath))
    {
        return; // Latest Server already downloaded
    }
    else
    {
        //Download the latest server
        std::ofstream stream(archivePath, std::ios::binary);
        auto contentReceiver = [&stream] (const char* data, size_t length) -> bool
        {
            stream.write(data, length);
            return stream.good();
        };

        std::string prefix, suffix;
        if (!Private::SplitSchemeAndUrl(downloadUrl, prefix, suffix))
        {
            return; // Should never happen with the previous check ?!
        }

        httplib::Client client(prefix);
        if (!client.Get(suffix, contentReceiver))
        {
            stream.close();
            std::filesystem::remove(archivePath);
            return;   
        }
    }

    zip* archive = zip_open(archivePath.u8string().c_str(), 0, nullptr);

    for (uint64_t index = 0, count = zip_get_num_entries(archive, 0); index < count; index++)
    {
        zip_stat_t stat;
        zip_stat_index(archive, index, 0, &stat);

        std::filesystem::path localPath = stat.name;

        if (!localPath.has_filename())
        {
            continue;
        }

        std::filesystem::path outputPath = m_WorkingDirectory / localPath;

        if (IsFileExcludedFromUpdate(localPath))
        {
            continue; // Don't override files if they exist
        }

        if (outputPath.has_parent_path())
        {
            std::filesystem::create_directories(outputPath.parent_path());
        }

        std::vector<char> buffer(stat.size);

        zip_file* file = zip_fopen(archive, stat.name, 0);
        zip_fread(file, buffer.data(), buffer.size());
        zip_fclose(file);

        std::ofstream stream(outputPath, std::ios::binary);
        stream.write(buffer.data(), buffer.size());
    }

    zip_close(archive);
}

void MinecraftServer::ExcludeFileFromUpdate(std::filesystem::path const& path)
{
    auto found = std::find(m_ExcludedFiles.begin(), m_ExcludedFiles.end(), path);

    if (found != m_ExcludedFiles.end())
    {
        return;
    }

    m_ExcludedFiles.push_back(path);
}

void MinecraftServer::IncludeFileToUpdate(std::filesystem::path const& path)
{
    auto found = std::find(m_ExcludedFiles.begin(), m_ExcludedFiles.end(), path);

    if (found == m_ExcludedFiles.end())
    {
        return;
    }

    m_ExcludedFiles.erase(found);
}

bool MinecraftServer::IsFileExcludedFromUpdate(std::filesystem::path const& path)
{
    auto found = std::find(m_ExcludedFiles.begin(), m_ExcludedFiles.end(), path);

    if (found == m_ExcludedFiles.end())
    {
        return std::filesystem::exists(path);
    }
    
    return false;
}

std::string MinecraftServer::GetLatestServerUrl() const
{
    httplib::Client client("https://net-secondary.web.minecraft-services.net");
    auto response = client.Get("/api/v1.0/download/links");

    if (response->status == httplib::StatusCode::OK_200)
    {
        json body = json::parse(response->body);
        for (auto const& serverInfo : body["result"]["links"])
        {
            if (serverInfo["downloadType"].get<std::string>() == "serverBedrockWindows")
            {
                return serverInfo["downloadUrl"].get<std::string>();
            }
        }

        Log::Error("Failed GetLatestServerUrl: Bedrock Server download link is missing ?!");
    }
    else
    {
        std::string httpStatusMessage(httplib::status_message(response->status));
        Log::Error("Failed GetLatestServerUrl: '" + httpStatusMessage + "': " + response->reason);
    }

    return "";
}