// ORION Media Center - The key page: Xiboca's SteamGridDB key typed on a phone or PC.
// Copyright (C) 2026 BlackBearReloaded
// Copyright (C) 2026 mfrafael
// SPDX-License-Identifier: GPL-3.0-or-later

#include "orion/key_page.hpp"

#include "core/i18n.hpp"
#include "core/save_file.hpp"
#include "core/zip.hpp"
#include "orion/romm.hpp"
#include "orion/shares.hpp"
#include "orion/steamgriddb.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <vector>

namespace hui::orion
{

namespace
{

constexpr std::size_t kMaxRequest = 16u << 10;
constexpr std::size_t kMaxClients = 8;
constexpr std::int64_t kQuietMs = 30000; // a connection that long without a request is dropped

// The logs a bug report wants, from <state_dir>. A list, not a pattern:
// keys.txt and the RomM lists (a whole library) never go out.
constexpr const char *kLogFiles[] = {
    "boot.txt",           "scan.txt",       "launch.txt",
    "launch-helper.txt",  "art.txt",        "art-trace.txt",
    "title-music.txt",    "registered.txt", "system-playtime.txt",
    "retroarch-args.txt", "ftp-port.txt",   "shares.txt",
    "library.json",
};
constexpr std::size_t kMaxLogBytes = 512u << 10; // the newest part of a long log

std::string response(std::string_view status, std::string_view body)
{
    return "HTTP/1.1 " + std::string(status) +
           "\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\n"
           "Connection: close\r\nContent-Length: " +
           std::to_string(body.size()) + "\r\n\r\n" + std::string(body);
}

// The form; `note` says what just happened (empty: nothing yet).
// What the page shows of Xiboca's settings: never a key itself.
struct Shown
{
    bool grid_key = false;
    std::string romm; // the RomM address, or empty
    bool paired = false;
    std::vector<std::string> shares; // the network drives' addresses
};

Shown shown(const std::string &state_dir)
{
    Shown out;
    out.grid_key = !read_service_key(state_dir, kSteamGridDb).empty();
    out.romm = romm_base(read_service_key(state_dir, kRommUrl));
    out.paired = !read_service_key(state_dir, kRommToken).empty();
    for (const Share &share : load_shares(state_dir))
        out.shares.push_back(share_address(share));
    return out;
}

// A file to save, not a page to show.
std::string download(std::string_view type, std::string_view name, std::string_view body)
{
    return "HTTP/1.1 200 OK\r\nContent-Type: " + std::string(type) +
           "\r\nContent-Disposition: attachment; filename=\"" + std::string(name) +
           "\"\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: " +
           std::to_string(body.size()) + "\r\n\r\n" + std::string(body);
}

std::string picture(std::string_view png)
{
    return "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nCache-Control: max-age=86400\r\n"
           "Connection: close\r\nContent-Length: " +
           std::to_string(png.size()) + "\r\n\r\n" + std::string(png);
}

std::string escaped(std::string_view text)
{
    std::string out;
    for (const char c : text)
    {
        if (c == '<')
            out += "&lt;";
        else if (c == '>')
            out += "&gt;";
        else if (c == '&')
            out += "&amp;";
        else if (c == '"')
            out += "&quot;";
        else
            out += c;
    }
    return out;
}

// Its look: the dashboards' own. A silver blade on the Xbox 360's green, a
// tab for each thing, and a button that is the controller's green A.
constexpr const char *kStyle = R"css(
*{box-sizing:border-box}
body{margin:0;min-height:100vh;font:1rem/1.45 "Segoe UI",system-ui,sans-serif;color:#24282a;
background:repeating-radial-gradient(circle at 85% -10%,rgba(255,255,255,.07) 0 2px,transparent 2px 70px),
radial-gradient(130% 90% at 85% -10%,#b9e24d 0,#64a818 34%,#24590a 72%,#0f2c04 100%) fixed}
main{width:min(34rem,calc(100% - 1.5rem));margin:0 auto;padding:1.4rem 0 2.5rem}
header{display:flex;align-items:center;gap:.9rem;margin:0 .2rem 1rem;color:#fff}
header img{width:3.4rem;height:3.4rem;border-radius:.7rem;box-shadow:0 .2rem .7rem rgba(0,0,0,.4)}
h1{font-size:1.7rem;font-weight:400;margin:0;line-height:1.1;text-shadow:0 1px 3px rgba(0,0,0,.45)}
header p{margin:.15rem 0 0;font-size:.92rem;text-shadow:0 1px 2px rgba(0,0,0,.5)}
.blade{border-radius:1.1rem;overflow:hidden;box-shadow:0 .6rem 1.8rem rgba(0,0,0,.45);
background:linear-gradient(#f6f7f7,#dadddd 45%,#c6cacb)}
nav{display:flex;gap:.25rem;padding:.6rem .6rem 0;background:linear-gradient(#5c6163,#8b9092)}
nav a{flex:1;text-align:center;padding:.7rem .4rem;border-radius:.8rem .8rem 0 0;color:#fff;
text-decoration:none;background:linear-gradient(#74797b,#5f6466)}
nav a.on{background:#f6f7f7;color:#24282a;box-shadow:inset 0 3px #6cb41c}
section{display:none;padding:1.2rem 1.2rem 1.5rem}
section.on{display:block}
h2{font-size:1.25rem;font-weight:400;margin:0 0 .3rem}
section p{margin:.3rem 0 .9rem;color:#454b4d}
.row{background:#fff;padding:.65rem .8rem;margin:0 0 .4rem;overflow-wrap:anywhere;
border-bottom:2px solid #8ecb3f;box-shadow:0 1px 3px rgba(0,0,0,.2)}
.row+form{margin-top:1.1rem}
label{display:block;margin:.8rem 0 0;font-size:.92rem}
input{display:block;width:100%;margin-top:.25rem;padding:.75rem;font:inherit;color:#24282a;background:#fff;
border:1px solid #8d9395;border-radius:.4rem;box-shadow:inset 0 1px 3px rgba(0,0,0,.18)}
input:focus,.go:focus-visible,nav a:focus-visible{outline:3px solid #6cb41c;outline-offset:1px}
.go{display:inline-flex;align-items:center;gap:.6rem;margin-top:1.1rem;padding:.5rem 1.2rem .5rem .55rem;
font:inherit;color:#24282a;text-decoration:none;cursor:pointer;border:1px solid #8d9395;border-radius:2rem;
background:linear-gradient(#fff,#d3d7d8)}
.go::before{content:"A";width:1.9rem;height:1.9rem;line-height:1.9rem;border-radius:50%;text-align:center;
font-weight:700;color:#fff;text-shadow:0 1px 2px #1c4a02;
background:radial-gradient(circle at 35% 25%,#cdf58f,#5cab14 50%,#2d6d05)}
.note{margin:1rem 1.2rem 0;padding:.75rem .9rem;border-radius:.4rem;border-left:.4rem solid;background:#fff}
.good{border-color:#5cab14}.bad{border-color:#c62f1d}
)css";

// The page: a tab for each thing it sets, the one asked for open. A link
// names its tab after a "#" (".../#smb"); a form's answer opens the form's
// own. Without scripts every tab shows, one under another. RomM's is there
// once a server is set, or when asked for (/romm).
std::string page(const Shown &now, std::string_view note, bool good, std::string_view tab = "art")
{
    const bool romm = !now.romm.empty() || tab == "romm";
    // English goes into the page's own language; a file's words are text,
    // never markup.
    const auto say = [](std::string_view english) { return escaped(i18n::tr(english)); };
    std::string html = R"(<!doctype html><html lang=")" + say(i18n::kOwnCode) +
                       R"("><head><meta charset="utf-8">)"
                       R"(<meta name="viewport" content="width=device-width,initial-scale=1">)"
                       R"(<meta name="theme-color" content="#64a818">)"
                       R"(<link rel="icon" href="/icon.png"><title>Xiboca</title><style>)" +
                       std::string(kStyle) +
                       "</style><noscript><style>section{display:block}nav{display:none}</style>"
                       "</noscript></head><body data-tab=\"" +
                       std::string(tab) +
                       R"("><main><header><img src="/icon.png" alt="" onerror="this.remove();">)"
                       "<div><h1>Xiboca</h1><p>" +
                       say("For what is easier to type here than on the TV") +
                       R"(</p></div></header><div class="blade"><nav><a href="#smb">)" +
                       say("Games") + R"(</a><a href="#art">)" + say("Covers") + "</a>" +
                       (romm ? R"(<a href="#romm">RomM</a>)" : "") + R"(<a href="#logs">)" +
                       say("Logs") + "</a></nav>";
    if (!note.empty())
        html += std::string("<div role=\"status\" class=\"note ") + (good ? "good" : "bad") +
                "\">" + escaped(note) + "</div>";
    constexpr const char *kField =
        R"(" autocomplete="off" autocapitalize="off" spellcheck="false" placeholder=")";
    html += R"(<section id="smb"><h2>)" + say("Games on your network") + "</h2><p>" +
            say("A shared folder on a computer or a NAS, with a folder in it for each system, "
                "such as PlayStation or SNES.") +
            "</p>";
    for (const std::string &address : now.shares)
        html += "<div class=\"row\">" + escaped(address) + "</div>";
    if (now.shares.empty())
        html += R"(<div class="row">)" + say("No folder added yet") + "</div>";
    html += R"(<form method="post" action="/smb"><label>)" + say("Folder's address") +
            R"(<input name="smb_address)" + kField + R"(\\my-computer\games"></label><label>)" +
            say("User") + R"(<input name="smb_user)" + kField + say("Empty: as a guest") +
            R"("></label><label>)" + say("Password") +
            R"(<input name="smb_password" type="password" autocomplete="off"></label>)"
            R"(<button class="go">)" +
            say("Add folder") + R"(</button></form><p style="margin-top:1.1rem">)" +
            say("On Windows, use your own user and password. A Microsoft account uses its email "
                "address and password, not the PIN. If the computer's name does not work, use its "
                "IP address.") +
            "</p></section>";
    html += R"(<section id="art"><h2>)" + say("Covers from SteamGridDB") + "</h2><p>" +
            say("For games no other source has a cover of. The key is free: at steamgriddb.com, "
                "open Preferences, then API.") +
            "</p><div class=\"row\">SteamGridDB: " +
            say(now.grid_key ? i18n::marked("a key is set") : i18n::marked("no key yet")) +
            R"(</div><form method="post" action="/key"><label>)" + say("Key") +
            R"(<input name="steamgriddb)" + kField + say("Paste it here. Empty removes it") +
            R"("></label><button class="go">)" + say("Save key") + "</button></form></section>";
    if (romm)
        html += R"(<section id="romm"><h2>RomM</h2><p>)" +
                say("Your server, and the code it shows to pair a device (your profile, Client "
                    "tokens, a new token, Pair).") +
                "</p><div class=\"row\">" +
                (now.romm.empty() ? say("No server yet")
                                  : escaped(now.romm) + ", " +
                                        say(now.paired ? i18n::marked("paired.")
                                                       : i18n::marked("not paired yet."))) +
                R"(</div><form method="post" action="/romm"><label>)" +
                say("Address, with the port") + R"(<input name="romm_url)" + kField +
                say("Empty keeps it") + R"("></label><label>)" + say("Pairing code") +
                R"(<input name="romm_code" autocomplete="off" autocapitalize="characters" )"
                R"(spellcheck="false"></label><button class="go">)" +
                say("Save and pair") + "</button></form></section>";
    html += R"(<section id="logs"><h2>)" + say("Logs") + "</h2><p>" +
            say("Something not working? This file says what Xiboca did. It holds no passwords or "
                "keys, but it does show the local addresses of your console and computers.") +
            R"(</p><a class="go" href="/logs">)" + say("Download logs") +
            "</a></section></div></main>"
            "<script>function show(){var t=location.hash.slice(1)||document.body.dataset.tab;"
            "if(!document.getElementById(t))t='smb';"
            "document.querySelectorAll('section').forEach(function(s){s.className=s.id==t?'on':''"
            "});document.querySelectorAll('nav a').forEach(function(a){"
            "a.className=a.getAttribute('href')=='#'+t?'on':''})}"
            "addEventListener('hashchange',show);show()</script></body></html>";
    return html;
}

int hex_digit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

// A header's value in a request's head (names are matched whatever their
// case), trimmed; empty when it is not there.
std::string header_value(std::string_view request, std::string_view name)
{
    const std::size_t head_end = request.find("\r\n\r\n");
    const std::string_view head = request.substr(0, head_end);
    std::size_t at = head.find("\r\n");
    while (at != std::string_view::npos)
    {
        at += 2;
        const std::size_t end = head.find("\r\n", at);
        const std::string_view line =
            head.substr(at, end == std::string_view::npos ? std::string_view::npos : end - at);
        const std::size_t colon = line.find(':');
        if (colon == name.size() &&
            std::equal(name.begin(), name.end(), line.begin(),
                       [](char a, char b)
                       {
                           return std::tolower(static_cast<unsigned char>(a)) ==
                                  std::tolower(static_cast<unsigned char>(b));
                       }))
        {
            std::string_view value = line.substr(colon + 1);
            while (!value.empty() && (value.front() == ' ' || value.front() == '\t'))
                value.remove_prefix(1);
            while (!value.empty() && (value.back() == ' ' || value.back() == '\t'))
                value.remove_suffix(1);
            return std::string(value);
        }
        at = end;
    }
    return {};
}

} // namespace

bool form_from_this_page(std::string_view request)
{
    const std::string origin = header_value(request, "origin");
    // No Origin: not a browser's form from another site (those always say).
    if (origin.empty())
        return true;
    constexpr std::string_view kScheme = "http://";
    if (origin.rfind(kScheme, 0) != 0)
        return false;
    const std::string_view from = std::string_view(origin).substr(kScheme.size());
    // The page is reached by the console's address, in numbers: a name is
    // another site's (or one made to point here).
    const bool numbers =
        !from.empty() && std::all_of(from.begin(), from.end(), [](char c)
                                     { return (c >= '0' && c <= '9') || c == '.' || c == ':'; });
    return numbers && from == header_value(request, "host");
}

std::string logs_zip(const std::string &state_dir)
{
    std::vector<std::pair<std::string, std::string>> files;
    for (const char *name : kLogFiles)
    {
        std::string text;
        if (!save::read_file(state_dir + "/" + name, &text, 64u << 20))
            continue;
        if (text.size() > kMaxLogBytes)
            text = "(the first " + std::to_string(text.size() - kMaxLogBytes) +
                   " bytes are left out)\n" + text.substr(text.size() - kMaxLogBytes);
        files.emplace_back(std::string("xiboca-logs/") + name, std::move(text));
    }
    std::string param;
    if (save::read_file("/app0/sce_sys/param.json", &param, 64u << 10))
        files.emplace_back("xiboca-logs/param.json", std::move(param));
    return zip_files(files);
}

bool request_complete(std::string_view request)
{
    const std::size_t head_end = request.find("\r\n\r\n");
    if (head_end == std::string_view::npos)
        return false;
    std::string head(request.substr(0, head_end));
    for (char &c : head)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const std::size_t at = head.find("content-length:");
    const std::size_t body =
        at == std::string::npos ? 0 : std::strtoul(head.c_str() + at + 15, nullptr, 10);
    return request.size() >= head_end + 4 + std::min(body, kMaxRequest);
}

bool form_value(std::string_view body, std::string_view name, std::string *value)
{
    std::size_t start = 0;
    while (start <= body.size())
    {
        std::size_t end = body.find('&', start);
        if (end == std::string_view::npos)
            end = body.size();
        const std::string_view pair = body.substr(start, end - start);
        start = end + 1;
        const std::size_t equals = pair.find('=');
        if (pair.substr(0, equals) != name)
            continue;
        value->clear();
        const std::string_view raw =
            equals == std::string_view::npos ? std::string_view() : pair.substr(equals + 1);
        for (std::size_t i = 0; i < raw.size(); ++i)
        {
            if (raw[i] == '+')
                *value += ' ';
            else if (raw[i] == '%' && i + 2 < raw.size() && hex_digit(raw[i + 1]) >= 0 &&
                     hex_digit(raw[i + 2]) >= 0)
            {
                *value += static_cast<char>(hex_digit(raw[i + 1]) * 16 + hex_digit(raw[i + 2]));
                i += 2;
            }
            else
                *value += raw[i];
        }
        return true;
    }
    return false;
}

std::string answer_key_request(std::string_view request, const std::string &state_dir, bool *saved,
                               bool *shares, const SmbLister *check)
{
    *saved = false;
    if (shares != nullptr)
        *shares = false;
    // Nothing asked (a connection the browser opened and closed): nothing said.
    if (request.empty())
        return {};
    const std::size_t line_end = request.find("\r\n");
    const std::string_view line = request.substr(0, line_end);
    if (line.rfind("GET /logs ", 0) == 0)
        return download("application/zip", "xiboca-logs.zip", logs_zip(state_dir));
    if (line.rfind("GET ", 0) == 0)
    {
        if (line.rfind("GET / ", 0) == 0)
            return response("200 OK", page(shown(state_dir), "", true, "smb"));
        if (line.rfind("GET /key ", 0) == 0)
            return response("200 OK", page(shown(state_dir), "", true));
        if (line.rfind("GET /icon.png ", 0) == 0)
        {
            std::string icon;
            if (save::read_file("/app0/sce_sys/icon0.png", &icon, 4u << 20))
                return picture(icon);
        }
        if (line.rfind("GET /romm ", 0) == 0)
            return response("200 OK", page(shown(state_dir), "", true, "romm"));
        if (line.rfind("GET /smb ", 0) == 0)
            return response("200 OK", page(shown(state_dir), "", true, "smb"));
        return response("404 Not Found", "<p>Not here: try the address alone.</p>");
    }
    const bool grid = line.rfind("POST /key ", 0) == 0;
    const bool romm = line.rfind("POST /romm ", 0) == 0;
    const bool smb = line.rfind("POST /smb ", 0) == 0;
    if (!grid && !romm && !smb)
        return response("405 Method Not Allowed", "<p>Only the form is taken.</p>");
    // A form another website sent here (a page open in the same browser can
    // post to any address on the home network) changes nothing.
    if (!form_from_this_page(request))
        return response("403 Forbidden", "<p>Only this page's own forms are taken.</p>");
    const std::size_t head_end = request.find("\r\n\r\n");
    const std::string_view body =
        head_end == std::string_view::npos ? std::string_view() : request.substr(head_end + 4);
    if (smb)
    {
        std::string address;
        std::string user;
        std::string password;
        form_value(body, "smb_address", &address);
        form_value(body, "smb_user", &user);
        form_value(body, "smb_password", &password);
        Share share;
        if (!parse_share_address(address, &share))
            return response("200 OK",
                            page(shown(state_dir),
                                 i18n::tr("That is not a share's address: \\\\server\\share, "
                                          "or smb://server/share"),
                                 false, "smb"));
        set_share_user(&share, user);
        // Tried before it is kept: signed in and its folder opened.
        if (check != nullptr && *check)
        {
            const sys::SmbLogin login = share_login_with(share, password);
            std::vector<sys::SmbEntry> entries;
            std::string error;
            const bool opened = (*check)(login, share.folder, 0, 1, &entries, &error);
            log_share(state_dir, "key page: " + share_address(share) + " as " +
                                     (share.user.empty() ? std::string("guest") : share.user) +
                                     (opened ? ": opened" : ": " + error));
            if (!opened)
            {
                const std::string hint = share_hint(error);
                return response("200 OK", page(shown(state_dir),
                                               i18n::trf("Could not open {0}: {1}",
                                                         {share_address(share), error}) +
                                                   (hint.empty() ? "" : ". " + hint + "."),
                                               false, "smb"));
            }
        }
        std::vector<Share> all = load_shares(state_dir);
        const std::string id = add_share(all, share).id;
        if (!save_shares(state_dir, all))
            return response("200 OK",
                            page(shown(state_dir), i18n::tr("Could not save it."), false, "smb"));
        write_service_key(state_dir, share_password_key(id), password);
        if (shares != nullptr)
            *shares = true;
        return response("200 OK", page(shown(state_dir),
                                       i18n::tr("It opened, and it is added. Xiboca is looking "
                                                "for its games now: watch the console."),
                                       true, "smb"));
    }
    if (romm)
    {
        std::string address;
        std::string code;
        const bool has_address = form_value(body, "romm_url", &address) && !address.empty();
        const bool has_code = form_value(body, "romm_code", &code) && !code.empty();
        if (!has_address && !has_code)
            return response("400 Bad Request",
                            page(shown(state_dir), i18n::tr("Nothing was sent."), false, "romm"));
        if (has_address)
        {
            const std::string base = romm_base(address);
            if (base.empty())
                return response("200 OK",
                                page(shown(state_dir),
                                     i18n::tr("That is not an address RomM can be reached at."),
                                     false, "romm"));
            // Another server: the old one's token means nothing there.
            if (base != romm_base(read_service_key(state_dir, kRommUrl)))
                write_service_key(state_dir, kRommToken, "");
            const std::string failed = write_service_key(state_dir, kRommUrl, base);
            if (!failed.empty())
                return response("200 OK",
                                page(shown(state_dir),
                                     i18n::trf("Could not save it: {0}", {failed}), false, "romm"));
        }
        // The code is exchanged by Xiboca itself (it has the network calls):
        // it waits here for it, once.
        if (has_code)
            write_service_key(state_dir, kRommPairCode, code);
        *saved = true;
        return response("200 OK",
                        page(shown(state_dir),
                             has_code ? i18n::tr("Saved. Xiboca is pairing now: watch the console.")
                                      : i18n::tr("Saved."),
                             true, "romm"));
    }
    std::string key;
    if (!form_value(body, "steamgriddb", &key))
        return response("400 Bad Request",
                        page(shown(state_dir), i18n::tr("Nothing was sent."), false));
    const std::string failed = write_service_key(state_dir, kSteamGridDb, key);
    if (!failed.empty())
        return response("200 OK", page(shown(state_dir),
                                       i18n::trf("Could not save the key: {0}", {failed}), false));
    *saved = true;
    const Shown now = shown(state_dir);
    return response("200 OK", page(now,
                                   now.grid_key ? i18n::tr("Saved. Xiboca uses it from now on.")
                                                : i18n::tr("The key is removed."),
                                   true));
}

std::string local_address()
{
    const int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return {};
    sockaddr_in outward = {};
    outward.sin_family = AF_INET;
    outward.sin_port = htons(53);
    outward.sin_addr.s_addr = htonl(0x08080808u); // only routed: nothing is sent
    sockaddr_in self = {};
    socklen_t length = sizeof(self);
    std::string text;
    if (::connect(fd, reinterpret_cast<const sockaddr *>(&outward), sizeof(outward)) == 0 &&
        ::getsockname(fd, reinterpret_cast<sockaddr *>(&self), &length) == 0 &&
        self.sin_addr.s_addr != 0)
    {
        char buffer[INET_ADDRSTRLEN] = "";
        if (::inet_ntop(AF_INET, &self.sin_addr, buffer, sizeof(buffer)) != nullptr)
            text = buffer;
    }
    ::close(fd);
    return text;
}

KeyPage::~KeyPage()
{
    stop();
}

bool KeyPage::start(std::string state_dir, int port)
{
    if (running_.load())
        return true;
    const int listener = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0)
        return false;
    const int on = 1;
    ::setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<std::uint16_t>(port));
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    if (::bind(listener, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0 ||
        ::listen(listener, 4) != 0)
    {
        ::close(listener);
        return false;
    }
    stopping_ = false;
    running_ = true;
    worker_ = std::thread([this, listener, state_dir = std::move(state_dir)]()
                          { serve(listener, state_dir); });
    return true;
}

void KeyPage::stop()
{
    stopping_ = true;
    if (worker_.joinable())
        worker_.join();
    running_ = false;
}

void KeyPage::serve(int listener, std::string state_dir)
{
    // Browsers open a spare connection or two and send nothing on them for
    // a while (to have one ready). Read from every open connection at once,
    // so a quiet one never holds up the request that matters, and close a
    // quiet one without a word: an answer on it would be read as the answer
    // to whatever the browser sends there later.
    struct Client
    {
        int fd = -1;
        std::string request;
        std::int64_t opened = 0; // monotonic ms
    };
    std::vector<Client> clients;
    const auto now_ms = []()
    {
        timespec now = {};
        ::clock_gettime(CLOCK_MONOTONIC, &now);
        return static_cast<std::int64_t>(now.tv_sec) * 1000 + now.tv_nsec / 1000000;
    };
    const auto finish = [&](Client &client)
    {
        bool saved = false;
        bool shares = false;
        const std::string answer = answer_key_request(client.request, state_dir, &saved, &shares,
                                                      check_ ? &check_ : nullptr);
        std::size_t sent = 0;
        while (sent < answer.size())
        {
            const ssize_t put = ::send(client.fd, answer.data() + sent, answer.size() - sent,
#ifdef MSG_NOSIGNAL
                                       MSG_NOSIGNAL
#else
                                       0
#endif
            );
            if (put <= 0)
                break;
            sent += static_cast<std::size_t>(put);
        }
        ::close(client.fd);
        client.fd = -1;
        if (saved)
            saved_ = true;
        if (shares)
            shares_ = true;
    };
    while (!stopping_.load())
    {
        fd_set ready;
        FD_ZERO(&ready);
        FD_SET(listener, &ready);
        int top = listener;
        for (const Client &client : clients)
        {
            FD_SET(client.fd, &ready);
            top = std::max(top, client.fd);
        }
        // A short wait, so stop() is never kept waiting.
        timeval wait = {0, 250 * 1000};
        const int count = ::select(top + 1, &ready, nullptr, nullptr, &wait);
        if (count > 0 && FD_ISSET(listener, &ready))
        {
            const int fd = ::accept(listener, nullptr, nullptr);
            if (fd >= 0 && clients.size() >= kMaxClients)
                ::close(fd);
            else if (fd >= 0)
            {
                timeval limit = {5, 0};
                ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit));
                clients.push_back({fd, std::string(), now_ms()});
            }
        }
        for (Client &client : clients)
        {
            if (client.fd < 0)
                continue;
            if (count > 0 && FD_ISSET(client.fd, &ready))
            {
                char buffer[2048];
                const ssize_t got = ::recv(client.fd, buffer, sizeof(buffer), 0);
                if (got <= 0)
                {
                    // Closed by the browser: an unfinished request is not
                    // answered either.
                    ::close(client.fd);
                    client.fd = -1;
                    continue;
                }
                client.request.append(buffer, static_cast<std::size_t>(got));
                if (request_complete(client.request) || client.request.size() >= kMaxRequest)
                {
                    finish(client);
                    continue;
                }
            }
            if (now_ms() - client.opened > kQuietMs)
            {
                if (client.request.empty())
                {
                    ::close(client.fd);
                    client.fd = -1;
                }
                else
                    finish(client); // half a request: told so
            }
        }
        std::erase_if(clients, [](const Client &client) { return client.fd < 0; });
    }
    for (const Client &client : clients)
        ::close(client.fd);
    ::close(listener);
}

} // namespace hui::orion
