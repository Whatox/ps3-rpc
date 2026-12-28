#include "discord_ipc.h"
#include "utf8_util.h"
#include <cstring>
#include <sstream>
#include <vector>

namespace {
constexpr uint32_t OP_HANDSHAKE = 0;
constexpr uint32_t OP_FRAME     = 1;
constexpr uint32_t OP_CLOSE     = 2;
constexpr uint32_t OP_PING      = 3;
constexpr uint32_t OP_PONG      = 4;

std::string clamp_discord_field(const std::string& s) {
    if (s.empty()) return {};

    std::string out = s;
    if (out.size() == 1) {
        out.push_back(' ');
    }
    if (out.size() > 125) {
        out.resize(122);

        while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80) {
            out.pop_back();
        }
        out += "...";
    }
    return out;
}
}

DiscordIPC::~DiscordIPC() {
    disconnect();
}

void DiscordIPC::close_pipe_locked() {
    if (pipe_ != INVALID_HANDLE_VALUE) {
        CloseHandle(pipe_);
        pipe_ = INVALID_HANDLE_VALUE;
    }
}

bool DiscordIPC::is_connected() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return pipe_ != INVALID_HANDLE_VALUE;
}

bool DiscordIPC::connect(const std::string& client_id, std::string* error_out) {
    std::lock_guard<std::mutex> lock(mutex_);
    close_pipe_locked();

    if (client_id.empty()) {
        if (error_out) *error_out = "Не указан Discord Application ID";
        return false;
    }

    HANDLE h = INVALID_HANDLE_VALUE;
    for (int i = 0; i < 10; ++i) {
        std::wstring path = L"\\\\.\\pipe\\discord-ipc-" + std::to_wstring(i);
        h = CreateFileW(
            path.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            0,
            nullptr,
            OPEN_EXISTING,
            0,
            nullptr
        );
        if (h != INVALID_HANDLE_VALUE) {
            break;
        }
    }

    if (h == INVALID_HANDLE_VALUE) {
        if (error_out) *error_out = "Discord не запущен (pipe не найден)";
        return false;
    }

    pipe_ = h;
    client_id_ = client_id;

    std::string handshake = "{\"v\":1,\"client_id\":\"" + utf8::json_escape(client_id) + "\"}";
    if (!write_frame(OP_HANDSHAKE, handshake)) {
        close_pipe_locked();
        if (error_out) *error_out = "Ошибка отправки handshake в Discord";
        return false;
    }

    uint32_t op = 0;
    std::string resp;
    if (!read_frame(op, resp)) {
        close_pipe_locked();
        if (error_out) *error_out = "Discord не ответил на handshake";
        return false;
    }

    if (op == OP_CLOSE || resp.find("\"evt\":\"ERROR\"") != std::string::npos) {
        close_pipe_locked();
        if (error_out) *error_out = "Discord отклонил Application ID: " + resp;
        return false;
    }

    return true;
}

void DiscordIPC::disconnect() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (pipe_ != INVALID_HANDLE_VALUE) {
        write_frame(OP_CLOSE, "{}");
        close_pipe_locked();
    }
}

bool DiscordIPC::write_frame(uint32_t opcode, const std::string& payload) {
    if (pipe_ == INVALID_HANDLE_VALUE) return false;

    uint32_t header[2] = { opcode, static_cast<uint32_t>(payload.size()) };
    std::vector<char> buf(sizeof(header) + payload.size());
    std::memcpy(buf.data(), header, sizeof(header));
    if (!payload.empty()) {
        std::memcpy(buf.data() + sizeof(header), payload.data(), payload.size());
    }

    DWORD total_written = 0;
    while (total_written < buf.size()) {
        DWORD written = 0;
        if (!WriteFile(pipe_, buf.data() + total_written, static_cast<DWORD>(buf.size() - total_written), &written, nullptr) || written == 0) {
            return false;
        }
        total_written += written;
    }
    return true;
}

bool DiscordIPC::read_frame(uint32_t& opcode, std::string& payload) {
    if (pipe_ == INVALID_HANDLE_VALUE) return false;

    uint32_t header[2] = { 0, 0 };
    DWORD total_read = 0;
    char* hdr_ptr = reinterpret_cast<char*>(header);
    while (total_read < sizeof(header)) {
        DWORD bytes = 0;
        if (!ReadFile(pipe_, hdr_ptr + total_read, sizeof(header) - total_read, &bytes, nullptr) || bytes == 0) {
            return false;
        }
        total_read += bytes;
    }

    opcode = header[0];
    uint32_t len = header[1];
    if (len > 1024 * 1024) {
        return false;
    }

    payload.resize(len);
    total_read = 0;
    while (total_read < len) {
        DWORD bytes = 0;
        if (!ReadFile(pipe_, payload.data() + total_read, len - total_read, &bytes, nullptr) || bytes == 0) {
            return false;
        }
        total_read += bytes;
    }
    return true;
}

void DiscordIPC::drain_incoming() {
    if (pipe_ == INVALID_HANDLE_VALUE) return;
    DWORD avail = 0;
    while (PeekNamedPipe(pipe_, nullptr, 0, nullptr, &avail, nullptr) && avail >= 8) {
        uint32_t op = 0;
        std::string payload;
        if (!read_frame(op, payload)) {
            close_pipe_locked();
            return;
        }
        if (op == OP_PING) {
            write_frame(OP_PONG, payload);
        } else if (op == OP_CLOSE) {
            close_pipe_locked();
            return;
        }
    }
}

bool DiscordIPC::set_activity(const DiscordActivity& activity, std::string* error_out) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (pipe_ == INVALID_HANDLE_VALUE) {
        if (error_out) *error_out = "Нет подключения к Discord";
        return false;
    }

    drain_incoming();
    if (pipe_ == INVALID_HANDLE_VALUE) {
        if (error_out) *error_out = "Соединение с Discord закрыто";
        return false;
    }

    auto build_payload = [&](bool include_name, bool include_platform) {
        std::ostringstream oss;
        oss << "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" << GetCurrentProcessId() << ",\"activity\":{";
        oss << "\"type\":0,\"status_display_type\":" << activity.status_display_type;

        auto add_field = [&](const std::string& key, const std::string& val) {
            std::string clean = clamp_discord_field(val);
            if (clean.empty()) return;
            oss << ",\"" << key << "\":\"" << utf8::json_escape(clean) << "\"";
        };

        if (include_platform && !activity.platform.empty()) {
            oss << ",\"platform\":\"" << utf8::json_escape(activity.platform) << "\"";
        }
        if (include_name) {
            add_field("name", activity.name.empty() ? activity.details : activity.name);
        }
        add_field("details", activity.details);
        add_field("state", activity.state);

        if (activity.start_timestamp > 0) {
            oss << ",\"timestamps\":{\"start\":" << activity.start_timestamp << "}";
        }

        if (!activity.large_image.empty() || !activity.small_image.empty()) {
            oss << ",\"assets\":{";
            bool a_comma = false;
            auto add_asset = [&](const std::string& key, const std::string& val) {
                if (val.empty()) return;
                if (a_comma) oss << ",";
                oss << "\"" << key << "\":\"" << utf8::json_escape(val) << "\"";
                a_comma = true;
            };
            add_asset("large_image", activity.large_image);
            add_asset("large_text", clamp_discord_field(activity.large_text));
            add_asset("small_image", activity.small_image);
            add_asset("small_text", clamp_discord_field(activity.small_text));
            oss << "}";
        }

        oss << "}},\"nonce\":\"" << (nonce_counter_++) << "\"}";
        return oss.str();
    };

    auto try_send = [&](bool include_name, bool include_platform, uint32_t& op_out, std::string& resp_out) -> bool {
        if (!write_frame(OP_FRAME, build_payload(include_name, include_platform))) {
            close_pipe_locked();
            if (error_out) *error_out = "Не удалось отправить статус в Discord";
            return false;
        }
        if (!read_frame(op_out, resp_out)) {
            close_pipe_locked();
            if (error_out) *error_out = "Потеряна связь с Discord";
            return false;
        }
        return true;
    };

    uint32_t op = 0;
    std::string resp;
    if (!try_send(true, true, op, resp)) return false;

    if (op == OP_FRAME && resp.find("\"evt\":\"ERROR\"") != std::string::npos) {
        if (!try_send(true, false, op, resp)) return false;
    }

    if (op == OP_FRAME && resp.find("\"evt\":\"ERROR\"") != std::string::npos) {
        if (!try_send(false, false, op, resp)) return false;
    }

    if (op == OP_CLOSE) {
        close_pipe_locked();
        if (error_out) *error_out = "Discord закрыл соединение";
        return false;
    }
    return true;
}

bool DiscordIPC::clear_activity(std::string* error_out) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (pipe_ == INVALID_HANDLE_VALUE) return true;

    std::ostringstream oss;
    oss << "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" << GetCurrentProcessId()
        << "},\"nonce\":\"" << (nonce_counter_++) << "\"}";

    if (!write_frame(OP_FRAME, oss.str())) {
        close_pipe_locked();
        if (error_out) *error_out = "Ошибка очистки статуса Discord";
        return false;
    }

    uint32_t op = 0;
    std::string resp;
    read_frame(op, resp);
    return true;
}
