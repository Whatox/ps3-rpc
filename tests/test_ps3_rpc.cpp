#include "ps3_client.h"
#include "utf8_util.h"
#include <cassert>
#include <iostream>

int main() {

    {
        std::string esc = utf8::json_escape("GTA \"V\"\nLine2\\Path");
        assert(esc == "GTA \\\"V\\\"\\nLine2\\\\Path");
    }

    {
        assert(ps3::cover_url_for_title_id("BLES01807") == "https://art.gametdb.com/ps3/coverM/EN/BLES01807.jpg");
        assert(ps3::cover_url_for_title_id("bcus98174") == "https://art.gametdb.com/ps3/coverM/US/BCUS98174.jpg");
        assert(ps3::cover_url_for_title_id("BLJM61082") == "https://art.gametdb.com/ps3/coverM/JA/BLJM61082.jpg");
        assert(ps3::cover_url_for_title_id("") == ps3::default_ps3_logo_url());
        assert(ps3::cover_url_for_title_id("INVALID") == ps3::default_ps3_logo_url());
    }

    {
        const std::string sample_game_html = R"(
            <html><body>
            <h1>webMAN 1.47.46</h1>
            <a class="s" href="/cpursx.ps3">CPU: 63&deg;C &nbsp; RSX: 57&deg;C</a>
            <h2><a href="/dev_hdd0/game/BCES01584"><img src="/dev_hdd0/game/BCES01584/ICON0.PNG"></a>
            <a href="http://google.com/search?q=BCES01584">BCES01584</a> The Last of Us&trade; &nbsp;</h2>
            </body></html>
        )";
        PS3Status st = ps3::parse_webman_cpursx_html(sample_game_html);
        assert(st.online == true);
        assert(st.in_game == true);
        assert(st.title_id == "BCES01584");
        assert(st.game_title == "The Last of Us");
        assert(st.cpu_temp_c == 63);
        assert(st.rsx_temp_c == 57);

        const std::string sample_pid_html = R"(
            <html><body>
            <a class="s" href="/cpursx.ps3">CPU: 60°C RSX: 61°C</a>
            <h2><a href="/dev_hdd0/game/BLES00322">BLES00322</a> Mirror's Edge™ 01.01 pid=01030200</h2>
            </body></html>
        )";
        PS3Status st2 = ps3::parse_webman_cpursx_html(sample_pid_html);
        assert(st2.online == true);
        assert(st2.in_game == true);
        assert(st2.title_id == "BLES00322");
        assert(st2.game_title == "Mirror's Edge");
        assert(st2.cpu_temp_c == 60);
        assert(st2.rsx_temp_c == 61);

        const std::string sample_ru_disc_html = R"(
            <html><body>
            <a class="s" href="/cpursx.ps3">CPU: 53°C RSX: 53°C</a>
            <h2><a href="/dev_hdd0/game/BLES01989">BLES01989</a> South Park: The Stick of Truth (RU Disc) 01.02 pid=01040100</h2>
            </body></html>
        )";
        PS3Status st3 = ps3::parse_webman_cpursx_html(sample_ru_disc_html);
        assert(st3.online == true);
        assert(st3.in_game == true);
        assert(st3.title_id == "BLES01989");
        assert(st3.game_title == "South Park: The Stick of Truth");
    }

    {
        const std::string sample_xmb_html = R"(
            <html><body>
            <h1>webMAN 1.47.46</h1>
            <a class="s" href="/cpursx.ps3">CPU: 54°C RSX: 51°C</a>
            </body></html>
        )";
        PS3Status st = ps3::parse_webman_cpursx_html(sample_xmb_html);
        assert(st.online == true);
        assert(st.in_game == false);
        assert(st.game_title == "XMB");
        assert(st.cpu_temp_c == 54);
        assert(st.rsx_temp_c == 51);
    }

    {
        auto ru_res = ps3::filter_games(ps3::builtin_games(), "хеви");
        assert(ru_res.size() == 1);
        assert(ru_res[0].title == "Heavy Rain");
        assert(ru_res[0].title_id == "BCES00797");

        auto en_res = ps3::filter_games(ps3::builtin_games(), "gta");
        assert(en_res.size() >= 3);
        auto ru_gta = ps3::filter_games(ps3::builtin_games(), "гта");
        assert(ru_gta.size() >= 3);
    }

    std::cout << "All PS3 Discord RPC unit tests passed!" << std::endl;
    return 0;
}
