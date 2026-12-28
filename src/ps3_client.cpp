#include "ps3_client.h"
#include "utf8_util.h"
#include <windows.h>
#include <winhttp.h>
#include <mutex>
#include <regex>
#include <unordered_map>

namespace ps3 {

const std::vector<PS3GamePreset>& builtin_games() {
    static const std::vector<PS3GamePreset> games = {
        { "Alien: Isolation", "BLES01993" },
        { "Assassin's Creed", "BLES00158" },
        { "Assassin's Creed II", "BLES00669" },
        { "Assassin's Creed: Brotherhood", "BLES00909" },
        { "Assassin's Creed: Revelations", "BLES01467" },
        { "Assassin's Creed III", "BLES01667" },
        { "Assassin's Creed IV: Black Flag", "BLES01882" },
        { "Assassin's Creed Rogue", "BLES02061" },
        { "Batman: Arkham Asylum", "BLES00503" },
        { "Batman: Arkham City", "BLES00926" },
        { "Batman: Arkham Origins", "BLES01784" },
        { "Battlefield: Bad Company 2", "BLES00773" },
        { "Battlefield 3", "BLES01275" },
        { "Battlefield 4", "BLES01832" },
        { "Bayonetta", "BLES00599" },
        { "Beyond: Two Souls", "BCES01121" },
        { "BioShock", "BLES00316" },
        { "BioShock 2", "BLES00728" },
        { "BioShock Infinite", "BLES01705" },
        { "Blur", "BLES00759" },
        { "Borderlands", "BLES00697" },
        { "Borderlands 2", "BLES01684" },
        { "Burnout Paradise", "BLES00074" },
        { "Call of Duty 4: Modern Warfare", "BLES00148" },
        { "Call of Duty: World at War", "BLES00354" },
        { "Call of Duty: Modern Warfare 2", "BLES00683" },
        { "Call of Duty: Black Ops", "BLES01031" },
        { "Call of Duty: Modern Warfare 3", "BLES01428" },
        { "Call of Duty: Black Ops II", "BLES01717" },
        { "Call of Duty: Ghosts", "BLES01945" },
        { "Castlevania: Lords of Shadow", "BLES01047" },
        { "Catherine", "BLES01408" },
        { "Crysis 2", "BLES01060" },
        { "Crysis 3", "BLES01649" },
        { "Dante's Inferno", "BLES00713" },
        { "Dark Souls", "BLES01396" },
        { "Dark Souls II", "BLES01959" },
        { "Darksiders", "BLES00705" },
        { "Darksiders II", "BLES01597" },
        { "Dead Island", "BLES00749" },
        { "Dead Space", "BLES00308" },
        { "Dead Space 2", "BLES01040" },
        { "Dead Space 3", "BLES01750" },
        { "Demon's Souls", "BLES00932" },
        { "Deus Ex: Human Revolution", "BLES01150" },
        { "Devil May Cry HD Collection", "BLES01228" },
        { "Devil May Cry 4", "BLES00186" },
        { "DmC: Devil May Cry", "BLES01698" },
        { "Diablo III: Reaper of Souls", "BLES02035" },
        { "DiRT 3", "BLES01287" },
        { "Dishonored", "BLES01675" },
        { "Dragon Age: Origins", "BLES00696" },
        { "Dragon's Dogma: Dark Arisen", "BLES01794" },
        { "Fallout 3", "BLES00333" },
        { "Fallout: New Vegas", "BLES00901" },
        { "Far Cry 2", "BLES00324" },
        { "Far Cry 3", "BLES01137" },
        { "Far Cry 4", "BLES02011" },
        { "FIFA 19", "BLES02258" },
        { "Fight Night Champion", "BLES01045" },
        { "God of War Collection (I & II)", "BCES00791" },
        { "God of War III", "BCES00510" },
        { "God of War: Ascension", "BCES01741" },
        { "Gran Turismo 5", "BCES00569" },
        { "Gran Turismo 6", "BCES01893" },
        { "Grand Theft Auto: San Andreas", "BLES02204" },
        { "Grand Theft Auto IV", "BLES00229" },
        { "Grand Theft Auto V", "BLES01807" },
        { "Heavy Rain", "BCES00797" },
        { "Hitman: Absolution", "BLES01403" },
        { "Infamous", "BCES00609" },
        { "Infamous 2", "BCES01143" },
        { "Injustice: Gods Among Us", "BLES01673" },
        { "Jak and Daxter Collection", "BCES01281" },
        { "Journey", "NPEA00288" },
        { "Killzone 2", "BCES00081" },
        { "Killzone 3", "BCES01007" },
        { "L.A. Noire", "BLES00933" },
        { "LittleBigPlanet", "BCES00141" },
        { "LittleBigPlanet 2", "BCES00850" },
        { "LittleBigPlanet 3", "BCES01663" },
        { "Mafia II", "BLES00521" },
        { "Mass Effect 2", "BLES01133" },
        { "Mass Effect 3", "BLES01462" },
        { "Max Payne 3", "BLES00942" },
        { "Metal Gear Rising: Revengeance", "BLES01750" },
        { "Metal Gear Solid HD Collection", "BLES01419" },
        { "Metal Gear Solid 4: Guns of the Patriots", "BLES00246" },
        { "Metal Gear Solid V: The Phantom Pain", "BLES02102" },
        { "Metro: Last Light", "BLES01867" },
        { "Midnight Club: Los Angeles", "BLES00362" },
        { "Minecraft: PlayStation 3 Edition", "BLES01976" },
        { "Mirror's Edge", "BLES00322" },
        { "Mortal Kombat (2011)", "BLES01132" },
        { "MotorStorm: Apocalypse", "BCES00484" },
        { "Need for Speed: Carbon", "BLES00018" },
        { "Need for Speed: Hot Pursuit", "BLES00949" },
        { "Need for Speed: Most Wanted (2012)", "BLES01659" },
        { "Need for Speed: Rivals", "BLES01894" },
        { "Ni no Kuni: Wrath of the White Witch", "BLES01555" },
        { "NieR", "BLES00826" },
        { "Persona 5", "BLES02247" },
        { "Portal 2", "BLES01222" },
        { "Pro Evolution Soccer 2018", "BLES02252" },
        { "Prototype", "BLES00269" },
        { "Prototype 2", "BLES01532" },
        { "Ratchet & Clank Future: A Crack in Time", "BCES00511" },
        { "Rayman Legends", "BLES01857" },
        { "Red Dead Redemption", "BLES00680" },
        { "Resident Evil 5", "BLES00485" },
        { "Resident Evil 6", "BLES01465" },
        { "Resident Evil: Revelations", "BLES01773" },
        { "Resistance 3", "BCES01118" },
        { "Saints Row: The Third", "BLES01342" },
        { "Shadow of the Colossus & ICO", "BCES01097" },
        { "Silent Hill: Downpour", "BLES01446" },
        { "Silent Hill HD Collection", "BLES01504" },
        { "Skate 3", "BLES00760" },
        { "Sleeping Dogs", "BLES01661" },
        { "Sly Cooper: Thieves in Time", "BCES01284" },
        { "Spec Ops: The Line", "BLES01157" },
        { "Split/Second", "BLES00780" },
        { "Tekken 6", "BLES00635" },
        { "Tekken Tag Tournament 2", "BLES01702" },
        { "Terraria", "BLES01999" },
        { "The Elder Scrolls IV: Oblivion", "BLES00163" },
        { "The Elder Scrolls V: Skyrim", "BLES01329" },
        { "The Evil Within", "BLES01916" },
        { "The Last of Us", "BCES01584" },
        { "The Orange Box (Half-Life 2 / Portal)", "BLES00153" },
        { "Tomb Raider (2013)", "BLES01780" },
        { "UFC Undisputed 3", "BLES01390" },
        { "Uncharted: Drake's Fortune", "BCES00065" },
        { "Uncharted 2: Among Thieves", "BCES00757" },
        { "Uncharted 3: Drake's Deception", "BCES01175" },
        { "Watch Dogs", "BLES01854" },
        { "Wolfenstein: The New Order", "BLES01909" },
        { "Yakuza 3", "BLES00834" },
        { "Yakuza 4", "BLES01081" },
        { "Yakuza 5", "NPEB02228" }
    };
    return games;
}

namespace {
std::string to_lower_utf8_basic(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }

    for (size_t i = 0; i + 1 < s.size(); ++i) {
        unsigned char b0 = static_cast<unsigned char>(s[i]);
        unsigned char b1 = static_cast<unsigned char>(s[i + 1]);
        if (b0 == 0xD0 && b1 >= 0x90 && b1 <= 0x9F) {
            s[i + 1] = static_cast<char>(b1 + 0x20);
        } else if (b0 == 0xD0 && b1 >= 0xA0 && b1 <= 0xAF) {
            s[i] = static_cast<char>(0xD1);
            s[i + 1] = static_cast<char>(b1 - 0x20);
        } else if (b0 == 0xD0 && b1 == 0x81) {
            s[i] = static_cast<char>(0xD1);
            s[i + 1] = static_cast<char>(0x91);
        }
    }
    return s;
}

std::string map_russian_alias(const std::string& q) {
    static const std::pair<const char*, const char*> aliases[] = {
        { "gta", "grand theft auto" }, { "tlou", "last of us" }, { "gow", "god of war" },
        { "rdr", "red dead" }, { "cod", "call of duty" }, { "mgs", "metal gear" },
        { "nfs", "need for speed" }, { "bf", "battlefield" }, { "ac", "assassin's creed" },
        { "хеви", "heavy rain" }, { "хэви", "heavy rain" }, { "ливень", "heavy rain" },
        { "гта", "grand theft auto" }, { "ласт", "last of us" }, { "одни из нас", "last of us" },
        { "анчартед", "uncharted" }, { "анч", "uncharted" },
        { "год оф вар", "god of war" }, { "бог войны", "god of war" }, { "гов", "god of war" },
        { "мафия", "mafia" }, { "макс пейн", "max payne" },
        { "скайрим", "skyrim" }, { "обливион", "oblivion" },
        { "фоллаут", "fallout" }, { "фаллаут", "fallout" },
        { "дарк соулс", "dark souls" }, { "демон соулс", "demon's souls" },
        { "ассасин", "assassin" }, { "асасин", "assassin" },
        { "фар край", "far cry" }, { "фаркрай", "far cry" },
        { "батлфилд", "battlefield" }, { "батла", "battlefield" },
        { "колда", "call of duty" }, { "код", "call of duty" },
        { "мортал", "mortal kombat" }, { "мк", "mortal kombat" },
        { "теккен", "tekken" }, { "майнкрафт", "minecraft" },
        { "резидент", "resident evil" }, { "обитель", "resident evil" },
        { "сайлент", "silent hill" }, { "бэтмен", "batman" }, { "бетмен", "batman" },
        { "биошок", "bioshock" }, { "метро", "metro" },
        { "нфс", "need for speed" }, { "гран туризмо", "gran turismo" }, { "гт", "gran turismo" },
        { "метал гир", "metal gear" }, { "мгс", "metal gear" },
        { "персона", "persona" }, { "якудза", "yakuza" },
        { "инфеймос", "infamous" }, { "дурная репутация", "infamous" },
        { "киллзон", "killzone" }, { "дед спейс", "dead space" },
        { "масс эффект", "mass effect" }, { "рдр", "red dead" },
        { "ред дед", "red dead" }, { "за гранью", "beyond: two souls" },
        { "беёнд", "beyond: two souls" }, { "бейонд", "beyond: two souls" },
        { "фифа", "fifa" }, { "пес", "pro evolution" }, { "диабло", "diablo" },
        { "портал", "portal" }, { "халф", "half-life" }, { "томб", "tomb raider" },
        { "хитман", "hitman" }, { "вотч догс", "watch dogs" }, { "крайзис", "crysis" }
    };
    for (const auto& [ru, en] : aliases) {
        if (q.find(ru) != std::string::npos) {
            return en;
        }
    }
    return q;
}
}

std::vector<PS3GamePreset> filter_games(const std::vector<PS3GamePreset>& all_games, const std::string& query) {
    std::string q = to_lower_utf8_basic(utf8::trim(query));
    if (q.empty()) return all_games;

    std::string mapped = map_russian_alias(q);
    std::vector<PS3GamePreset> out;
    for (const auto& g : all_games) {
        std::string title_low = to_lower_utf8_basic(g.title);
        std::string id_low = to_lower_utf8_basic(g.title_id);
        if (title_low.find(q) != std::string::npos ||
            id_low.find(q) != std::string::npos ||
            title_low.find(mapped) != std::string::npos) {
            out.push_back(g);
        }
    }
    return out;
}

std::string default_ps3_logo_url() {

    return "https://img.icons8.com/color/240/play-station.png";
}

std::string cover_url_for_title_id(const std::string& raw_id) {
    std::string id = utf8::to_upper_ascii(utf8::trim(raw_id));
    if (id.size() != 9) {
        return default_ps3_logo_url();
    }

    for (int i = 0; i < 4; ++i) {
        if (id[i] < 'A' || id[i] > 'Z') return default_ps3_logo_url();
    }
    for (int i = 4; i < 9; ++i) {
        if (id[i] < '0' || id[i] > '9') return default_ps3_logo_url();
    }

    std::string region = "EN";
    char reg_char = id[2];
    if (reg_char == 'U') {
        region = "US";
    } else if (reg_char == 'E') {
        region = "EN";
    } else if (reg_char == 'J') {
        region = "JA";
    } else {
        region = "EN";
    }

    return "https://art.gametdb.com/ps3/coverM/" + region + "/" + id + ".jpg";
}

namespace {
bool check_https_url_exists(const std::wstring& host, const std::wstring& path, int timeout_ms = 2000) {
    HINTERNET hSession = WinHttpOpen(L"PS3DiscordRPC/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return false;
    WinHttpSetTimeouts(hSession, timeout_ms, timeout_ms, timeout_ms, timeout_ms);

    HINTERNET hConnect = WinHttpConnect(hSession, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return false;
    }

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"HEAD", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    bool ok = false;
    if (hRequest) {
        if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(hRequest, nullptr)) {
            DWORD status = 0;
            DWORD sz = sizeof(status);
            if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX)) {
                ok = (status == 200);
            }
        }
        WinHttpCloseHandle(hRequest);
    }
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return ok;
}
}

std::string resolve_cover_url(const std::string& raw_id) {
    std::string id = utf8::to_upper_ascii(utf8::trim(raw_id));
    if (id.size() != 9) return default_ps3_logo_url();
    for (int i = 0; i < 4; ++i) {
        if (id[i] < 'A' || id[i] > 'Z') return default_ps3_logo_url();
    }
    for (int i = 4; i < 9; ++i) {
        if (id[i] < '0' || id[i] > '9') return default_ps3_logo_url();
    }

    static std::mutex cache_mtx;
    static std::unordered_map<std::string, std::string> cache;
    {
        std::lock_guard<std::mutex> lock(cache_mtx);
        auto it = cache.find(id);
        if (it != cache.end()) return it->second;
    }

    std::vector<std::string> regions;
    char reg_char = id[2];
    if (reg_char == 'U') {
        regions = { "US", "EN", "RU" };
    } else if (reg_char == 'J') {
        regions = { "JA", "EN", "US" };
    } else {
        regions = { "EN", "RU", "US", "FR", "DE", "ES" };
    }

    std::string resolved = default_ps3_logo_url();
    for (const auto& reg : regions) {
        std::string path = "/ps3/coverM/" + reg + "/" + id + ".jpg";
        if (check_https_url_exists(L"art.gametdb.com", utf8::utf8_to_wide(path))) {
            resolved = "https://art.gametdb.com" + path;
            break;
        }
    }

    {
        std::lock_guard<std::mutex> lock(cache_mtx);
        cache[id] = resolved;
    }
    return resolved;
}

PS3Status parse_webman_cpursx_html(const std::string& html) {
    PS3Status st;
    st.online = true;

    try {
        std::regex cpu_re(R"(CPU:\s*([0-9]{1,3}))", std::regex::icase);
        std::smatch m;
        if (std::regex_search(html, m, cpu_re) && m.size() >= 2) {
            st.cpu_temp_c = std::stoi(m[1].str());
        }
        std::regex rsx_re(R"(RSX:\s*([0-9]{1,3}))", std::regex::icase);
        if (std::regex_search(html, m, rsx_re) && m.size() >= 2) {
            st.rsx_temp_c = std::stoi(m[1].str());
        }

        std::regex h2_re(R"(<h2[^>]*>([\s\S]*?)</h2>)", std::regex::icase);
        std::regex tid_re(R"(\b((?:BL|BC|NP|SL|SC)[A-Z]{2}[0-9]{5})\b)");

        auto h2_begin = std::sregex_iterator(html.begin(), html.end(), h2_re);
        auto h2_end   = std::sregex_iterator();
        for (auto it = h2_begin; it != h2_end; ++it) {
            std::string inner = utf8::decode_html_entities(utf8::strip_html_tags((*it)[1].str()));
            inner = utf8::trim(inner);
            if (inner.empty()) continue;

            std::smatch tid_m;
            if (std::regex_search(inner, tid_m, tid_re)) {
                st.in_game = true;
                st.title_id = tid_m[1].str();

                std::string title = inner;
                size_t pos = title.find(st.title_id);
                if (pos != std::string::npos) {
                    title.erase(pos, st.title_id.size());
                }

                std::string collapsed;
                bool prev_space = false;
                for (char c : title) {
                    if (std::isspace(static_cast<unsigned char>(c))) {
                        if (!prev_space) {
                            collapsed.push_back(' ');
                            prev_space = true;
                        }
                    } else {
                        collapsed.push_back(c);
                        prev_space = false;
                    }
                }
                collapsed = utf8::trim(collapsed);

                while (!collapsed.empty() && (collapsed.front() == '-' || collapsed.front() == ':' || collapsed.front() == '|')) {
                    collapsed.erase(collapsed.begin());
                    collapsed = utf8::trim(collapsed);
                }

                collapsed = std::regex_replace(collapsed, std::regex(R"(\s*pid\s*=\s*[0-9A-Fa-f]+.*$)", std::regex::icase), "");
                collapsed = std::regex_replace(collapsed, std::regex(R"(\s+v?[0-9]{1,2}\.[0-9]{2}(?:\.[0-9]+)?\s*$)", std::regex::icase), "");

                collapsed = std::regex_replace(collapsed, std::regex(R"(&trade;|&reg;|&copy;)", std::regex::icase), "");
                auto erase_substr = [&](const std::string& sub) {
                    size_t p = 0;
                    while ((p = collapsed.find(sub, p)) != std::string::npos) {
                        collapsed.erase(p, sub.size());
                    }
                };
                erase_substr("\xE2\x84\xA2");
                erase_substr("\xC2\xAE");

                collapsed = std::regex_replace(
                    collapsed,
                    std::regex(
                        R"(\s*[\(\[]\s*(?:(?:RU|RUS|RUSSIAN|EN|ENG|EU|EUR|US|USA|JP|JPN|ASIA|PAL|NTSC|MULTI\d*|PSN|ISO|PKG|REPACK|RIP|CENSORED|UNCENSORED|DISC|DISK|DVD|BD|CD)(?:[\s/\-_+.:]*(?:RU|RUS|RUSSIAN|EN|ENG|EU|EUR|US|USA|JP|JPN|DISC|DISK|\d+))*)\s*[\)\]])",
                        std::regex::icase
                    ),
                    ""
                );
                collapsed = utf8::trim(collapsed);
                st.game_title = collapsed.empty() ? st.title_id : collapsed;
                break;
            }
        }
    } catch (...) {

    }

    if (!st.in_game) {
        st.game_title = "XMB";
    }
    return st;
}

PS3Status fetch_webman_status(const std::string& ip, int timeout_ms) {
    PS3Status st;
    std::string clean_ip = utf8::trim(ip);
    if (clean_ip.empty()) {
        st.error = "Не указан IP-адрес PS3";
        return st;
    }

    if (clean_ip.rfind("http://", 0) == 0) {
        clean_ip = clean_ip.substr(7);
    } else if (clean_ip.rfind("https://", 0) == 0) {
        clean_ip = clean_ip.substr(8);
    }
    size_t slash = clean_ip.find('/');
    if (slash != std::string::npos) {
        clean_ip = clean_ip.substr(0, slash);
    }

    INTERNET_PORT port = INTERNET_DEFAULT_HTTP_PORT;
    size_t colon = clean_ip.find(':');
    if (colon != std::string::npos) {
        try {
            port = static_cast<INTERNET_PORT>(std::stoi(clean_ip.substr(colon + 1)));
        } catch (...) {
            port = INTERNET_DEFAULT_HTTP_PORT;
        }
        clean_ip = clean_ip.substr(0, colon);
    }

    HINTERNET hSession = WinHttpOpen(
        L"PS3DiscordRPC/1.0",
        WINHTTP_ACCESS_TYPE_NO_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0
    );
    if (!hSession) {
        st.error = "Ошибка инициализации WinHTTP";
        return st;
    }

    WinHttpSetTimeouts(hSession, timeout_ms, timeout_ms, timeout_ms, timeout_ms);

    std::wstring wip = utf8::utf8_to_wide(clean_ip);
    HINTERNET hConnect = WinHttpConnect(hSession, wip.c_str(), port, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        st.error = "Некорректный IP-адрес PS3";
        return st;
    }

    HINTERNET hRequest = WinHttpOpenRequest(
        hConnect,
        L"GET",
        L"/cpursx.ps3",
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        0
    );
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        st.error = "Ошибка создания HTTP-запроса";
        return st;
    }

    BOOL sent = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (!sent || !WinHttpReceiveResponse(hRequest, nullptr)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        st.error = "PS3 не отвечает (выключена или webMAN MOD не установлен)";
        return st;
    }

    DWORD status_code = 0;
    DWORD status_size = sizeof(status_code);
    WinHttpQueryHeaders(
        hRequest,
        WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,
        &status_code,
        &status_size,
        WINHTTP_NO_HEADER_INDEX
    );

    if (status_code != 200) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        st.error = "PS3 вернула HTTP " + std::to_string(status_code);
        return st;
    }

    std::string body;
    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
        std::string chunk(avail, '\0');
        DWORD read_bytes = 0;
        if (WinHttpReadData(hRequest, chunk.data(), avail, &read_bytes) && read_bytes > 0) {
            body.append(chunk.data(), read_bytes);
        } else {
            break;
        }
        if (body.size() > 512 * 1024) break;
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    return parse_webman_cpursx_html(body);
}

}
