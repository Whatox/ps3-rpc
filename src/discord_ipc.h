#pragma once
#include <cstdint>
#include <mutex>
#include <string>
#include <windows.h>

struct DiscordActivity {
    std::string name;
    std::string details;
    std::string state;
    std::string large_image;
    std::string large_text;
    std::string small_image;
    std::string small_text;
    int64_t start_timestamp = 0;
    int status_display_type = 0;
    std::string platform;
};

class DiscordIPC {
public:
    DiscordIPC() = default;
    ~DiscordIPC();

    DiscordIPC(const DiscordIPC&) = delete;
    DiscordIPC& operator=(const DiscordIPC&) = delete;

    bool connect(const std::string& client_id, std::string* error_out = nullptr);
    void disconnect();
    bool is_connected() const;

    bool set_activity(const DiscordActivity& activity, std::string* error_out = nullptr);
    bool clear_activity(std::string* error_out = nullptr);

private:
    bool write_frame(uint32_t opcode, const std::string& payload);
    bool read_frame(uint32_t& opcode, std::string& payload);
    void drain_incoming();
    void close_pipe_locked();

    mutable std::mutex mutex_;
    HANDLE pipe_ = INVALID_HANDLE_VALUE;
    std::string client_id_;
    uint64_t nonce_counter_ = 1;
};
