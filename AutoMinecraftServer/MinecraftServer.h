#pragma once

#include <filesystem>
#include <string>
#include <vector>

class MinecraftServer
{
public:
    MinecraftServer(std::filesystem::path const& workingDirectory);
    ~MinecraftServer();

    void Start();
    void Stop();
    bool IsRunning() const;
    void WaitProcess() const;
    
    void SendCommand(std::string const& command) const;

    bool ShouldUpdate() const;
    void Update();

    void ExcludeFileFromUpdate(std::filesystem::path const& path);
    void IncludeFileToUpdate(std::filesystem::path const& path);
    bool IsFileExcludedFromUpdate(std::filesystem::path const& path);

private:
    std::string GetLatestServerUrl() const;

private:
    std::vector<std::filesystem::path> m_ExcludedFiles;
    std::filesystem::path m_WorkingDirectory;
    void* m_Process{ nullptr };
    void* m_Stdin{ nullptr };
};