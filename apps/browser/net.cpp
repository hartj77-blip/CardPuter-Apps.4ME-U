// See net.h.
#include "apps/browser/net.h"

#include <dirent.h>
#include <fcntl.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

extern char** environ;

namespace zs::web {

// A browser's name first, because many sites turn away anything else; then
// what this really is, so a site that wants to can send its plain pages.
const char* const kUserAgent = "Mozilla/5.0 (X11; Linux aarch64; ZeroOS) ZeroOS-Browser/0.4 (text; no JavaScript)";

namespace {

NetSetup g_setup;

std::string lower(std::string s) {
    for (auto& ch : s) ch = char(std::tolower((unsigned char)ch));
    return s;
}

void make_dirs(const std::string& path) {
    for (size_t i = 1; i <= path.size(); ++i)
        if (i == path.size() || path[i] == '/') mkdir(path.substr(0, i).c_str(), 0755);
}

uint64_t fnv(const std::string& s) {
    uint64_t h = 1469598103934665603ULL;   // FNV-1a
    for (unsigned char ch : s) h = (h ^ ch) * 1099511628211ULL;
    return h;
}

std::string cache_path(const std::string& key) {
    char name[24];
    std::snprintf(name, sizeof name, "%016llx", (unsigned long long)fnv(key));
    return g_setup.cache_dir + "/" + name;
}

// A value in curl's config: in quotes, with what must be escaped escaped.
std::string curl_quoted(const std::string& s) {
    std::string out = "\"";
    for (char ch : s) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\0': break;
            default: out += ch;
        }
    }
    return out + "\"";
}

// An address as curl takes it: no spaces or control characters, no fragment.
std::string clean_url(const std::string& in) {
    std::string url;
    for (unsigned char ch : in.substr(0, in.find('#'))) {
        if (ch == ' ') url += "%20";
        else if (ch < 0x20 || ch == 0x7F) continue;
        else url += char(ch);
    }
    return url;
}

// What a site is told about where you came from: the whole address on the
// same site, only the site's name on another, nothing from https to http
// (what browsers do).
std::string referer_for(const std::string& from, const std::string& to) {
    if (from.compare(0, 4, "http") != 0) return "";
    bool from_https = from.compare(0, 8, "https://") == 0, to_https = to.compare(0, 8, "https://") == 0;
    if (from_https && !to_https) return "";
    std::string f = clean_url(from);
    if (url_host(from) == url_host(to)) return f;
    size_t p = f.find('/', f.find("://") + 3);
    return f.substr(0, p == std::string::npos ? p : p + 1) + (p == std::string::npos ? "/" : "");
}

// A folder as a page of links.
std::string folder_page(const std::string& path) {
    struct E {
        std::string name;
        bool dir;
    };
    std::vector<E> es;
    if (DIR* d = opendir(path.c_str())) {
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n.empty() || n[0] == '.') continue;
            struct stat st{};
            if (stat((path + "/" + n).c_str(), &st) != 0) continue;
            es.push_back({n, S_ISDIR(st.st_mode)});
        }
        closedir(d);
    }
    std::sort(es.begin(), es.end(), [](const E& a, const E& b) { return a.dir != b.dir ? a.dir : a.name < b.name; });
    std::string md = "# " + path + "\n\n";
    if (path != "/") md += "- [.. (up)](../)\n";
    for (auto& e : es) {
        std::string shown, href;
        for (char ch : e.name) {
            if (std::strchr("\\[]*_`<>&", ch)) shown += '\\';
            shown += ch;
        }
        for (unsigned char ch : e.name) {   // a name is not an address: "50% off?.txt"
            if (ch == '%' || ch == '?' || ch == '#' || ch == '<' || ch == '>') {
                char buf[4];
                std::snprintf(buf, sizeof buf, "%%%02X", ch);
                href += buf;
            } else {
                href += char(ch);
            }
        }
        md += "- [" + shown + (e.dir ? "/" : "") + "](<" + href + (e.dir ? "/" : "") + ">)\n";
    }
    if (es.empty()) md += "\n(empty folder)\n";
    return md;
}

// Why curl gave up, for the screen.
std::string curl_error(int code) {
    switch (code) {
        case 3: return "That isn't an address the browser can open";
        case 5: case 6: return "Couldn't find that site. Check the name, and that Wi-Fi is on";
        case 7: return "Couldn't connect: the site isn't answering";
        case 28: return "The site took too long to answer";
        case 35: case 51: case 58: case 59: case 60: case 77: case 83: case 90: case 91:
            return "The site's security certificate isn't valid, so the page wasn't loaded";
        case 47: return "The site keeps sending the browser somewhere else (too many redirects)";
        case 52: case 56: return "The connection was lost";
        case 1: return "The browser can't open that kind of address";
        case 23: return "Couldn't write the file (is the card full?)";
        default: return "Couldn't connect (offline?)";
    }
}

std::string http_error(int code) {
    switch (code) {
        case 400: return "The site didn't understand the request (400)";
        case 401: return "You need to sign in to see this (401)";
        case 403: return "The site won't show this page (403)";
        case 404: return "Not found (404)";
        case 410: return "This page is gone (410)";
        case 429: return "The site says: too many requests, try later (429)";
        case 500: case 502: case 503: case 504: return "The site has a problem (" + std::to_string(code) + ")";
        default: return "The server said " + std::to_string(code);
    }
}

}  // namespace

void net_setup(const NetSetup& s) { g_setup = s; }
const NetSetup& net_setup() { return g_setup; }

std::string language_from_env(const char* lang) {
    std::string l = lang ? lang : "";
    l = l.substr(0, l.find_first_of(".@"));
    if (l.empty() || l == "C" || l == "POSIX") return "en";
    std::replace(l.begin(), l.end(), '_', '-');
    for (char ch : l)
        if (!(std::isalnum((unsigned char)ch) || ch == '-')) return "en";
    std::string base = l.substr(0, l.find('-'));
    std::string out = l;
    if (base != l) out += "," + base + ";q=0.9";
    if (base != "en") out += ",en;q=0.7";
    return out;
}

std::string url_path_decode(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && std::isxdigit((unsigned char)s[i + 1]) &&
            std::isxdigit((unsigned char)s[i + 2])) {
            out += char(std::stoi(s.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

std::string url_host(const std::string& url) {
    size_t c = url.find("://");
    if (c == std::string::npos) return "";
    size_t e = url.find_first_of("/?#", c + 3);
    std::string host = url.substr(c + 3, e == std::string::npos ? e : e - c - 3);
    size_t at = host.rfind('@');
    if (at != std::string::npos) host.erase(0, at + 1);
    return lower(host);
}

bool write_file(const std::string& path, const std::string& data, int mode) {
    std::string tmp = path + ".tmp";
    int fd = open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, mode);
    if (fd < 0) return false;
    size_t done = 0;
    while (done < data.size()) {
        ssize_t n = write(fd, data.data() + done, data.size() - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        done += size_t(n);
    }
    bool ok = done == data.size();
    if (close(fd) != 0) ok = false;
    if (ok && rename(tmp.c_str(), path.c_str()) != 0) ok = false;
    if (!ok) unlink(tmp.c_str());
    return ok;
}

std::string free_name(const std::string& dir, const std::string& name) {
    struct stat st{};
    if (stat((dir + "/" + name).c_str(), &st) != 0 && stat((dir + "/" + name + ".part").c_str(), &st) != 0) return name;
    size_t dot = name.rfind('.');
    // "a.tar.gz" keeps both endings
    if (dot != std::string::npos && dot > 4 && name.compare(dot - 4, 4, ".tar") == 0) dot -= 4;
    std::string stem = dot == std::string::npos || dot == 0 ? name : name.substr(0, dot);
    std::string ext = dot == std::string::npos || dot == 0 ? "" : name.substr(dot);
    for (int n = 1; n < 1000; ++n) {
        std::string cand = stem + "-" + std::to_string(n) + ext;
        if (stat((dir + "/" + cand).c_str(), &st) != 0 && stat((dir + "/" + cand + ".part").c_str(), &st) != 0) return cand;
    }
    return name;
}

std::string cache_key(const Request& r) {
    std::string key = r.url.substr(0, r.url.find('#'));
    if (!r.is_post) return key;
    key += '\x01';
    if (r.multipart) {
        for (auto& p : r.parts) key += p.name + "=" + p.value + "&";
    } else {
        key += r.post;
    }
    return key;
}

void cache_put(const std::string& key, const Fetched& f) {
    if (g_setup.cache_dir.empty()) return;
    make_dirs(g_setup.cache_dir);
    write_file(cache_path(key), f.url + "\n" + f.content_type + "\n" + f.body, 0600);
}

bool cache_get(const std::string& key, Fetched& f) {
    if (g_setup.cache_dir.empty()) return false;
    std::ifstream in(cache_path(key), std::ios::binary);
    if (!in) return false;
    std::string u, ct;
    if (!std::getline(in, u) || !std::getline(in, ct)) return false;
    std::stringstream ss;
    ss << in.rdbuf();
    f = Fetched{};
    f.ok = true;
    f.url = u;
    f.content_type = ct;
    f.body = ss.str();
    f.from_cache = true;
    return true;
}

Fetched fetch_file(const std::string& url) {
    Fetched f;
    f.url = url;
    std::string path = url.substr(7);   // after file://
    path = url_path_decode(path.substr(0, path.find_first_of("?#")));
    struct stat st{};
    if (stat(path.c_str(), &st) != 0) {
        f.error = "No such file";
        return f;
    }
    if (S_ISDIR(st.st_mode)) {
        if (f.url.back() != '/') f.url += '/';
        while (path.size() > 1 && path.back() == '/') path.pop_back();
        f.body = folder_page(path);
        f.content_type = "text/markdown";
        f.ok = true;
        return f;
    }
    if (!S_ISREG(st.st_mode)) {
        f.error = "Not a file";
        return f;
    }
    if (size_t(st.st_size) > kMaxPageBytes) {
        f.error = "Too large to show";
        return f;
    }
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    f.body = ss.str();
    f.ok = bool(in) || !f.body.empty() || st.st_size == 0;
    if (!f.ok) f.error = "Couldn't read the file";
    return f;
}

std::string curl_config(const Request& r) {
    std::string url = clean_url(r.url);
    std::string c = "silent\nshow-error\nlocation\ncompressed\ngloboff\nmax-redirs = 12\nconnect-timeout = 15\n"
                    "proto = \"=http,https\"\nproto-redir = \"=http,https\"\n";
    c += "user-agent = " + curl_quoted(kUserAgent) + "\n";
    if (r.save_to.empty()) {
        c += "max-time = 45\nmax-filesize = " + std::to_string(kMaxPageBytes) + "\n";
    } else {
        // a download may take as long as it takes, unless it stalls for a minute
        c += "speed-limit = 1\nspeed-time = 60\n";
        c += "output = " + curl_quoted(r.save_to + ".part") + "\n";
        c += "dump-header = " + curl_quoted(r.save_to + ".hdr") + "\n";
    }
    if (!g_setup.cookie_jar.empty()) {
        c += "cookie = " + curl_quoted(g_setup.cookie_jar) + "\n";
        if (!r.picture) c += "cookie-jar = " + curl_quoted(g_setup.cookie_jar) + "\n";   // pictures leave the cookies as they are
    }
    if (r.picture) c += "header = \"Accept: image/png,image/jpeg,image/gif;q=0.9,*/*;q=0.1\"\n";
    else if (r.save_to.empty())
        c += "header = \"Accept: text/html,application/xhtml+xml,text/markdown;q=0.9,application/rss+xml;q=0.9,"
             "application/atom+xml;q=0.9,text/plain;q=0.8,*/*;q=0.5\"\n";
    if (!g_setup.language.empty()) c += "header = " + curl_quoted("Accept-Language: " + g_setup.language) + "\n";
    std::string ref = referer_for(r.referer, url);
    if (!ref.empty()) c += "referer = " + curl_quoted(ref) + "\n";
    if (!r.user.empty()) c += "anyauth\nuser = " + curl_quoted(r.user + ":" + r.password) + "\n";
    if (r.is_post && r.multipart) {
        for (auto& p : r.parts) {
            if (p.file) {
                // name=@"path": inside those quotes curl wants \" and \\ once more
                std::string path;
                for (char ch : p.value) {
                    if (ch == '"' || ch == '\\') path += '\\';
                    path += ch;
                }
                c += "form = " + curl_quoted(p.name + "=@\"" + path + "\"") + "\n";
            } else {
                c += "form-string = " + curl_quoted(p.name + "=" + p.value) + "\n";   // never read as "@file"
            }
        }
        if (r.parts.empty()) c += "form-string = \"=\"\n";
    } else if (r.is_post) {
        // form_encode()d, so it can't start with '@' (which would name a file)
        c += "data-binary = " + curl_quoted(r.post) + "\n";
    }
    c += "url = " + curl_quoted(url) + "\n";
    // After the body: what kind of answer it was. \x1f can't be in any of them.
    c += "write-out = \"\\n\x1f%{http_code}\x1f%{content_type}\x1f%{url_effective}\x1f%{exitcode}\x1f"
         "%header{www-authenticate}\"\n";
    return c;
}

Fetched fetch_http(const Request& r, std::atomic<int>* pid_out) {
    Fetched f;
    f.url = r.url;
#ifdef __EMSCRIPTEN__
    (void)pid_out;
    f.error = "The browser demo can't load pages";
    return f;
#else
    std::string config = curl_config(r);
    if (!r.save_to.empty()) {
        unlink((r.save_to + ".part").c_str());
        unlink((r.save_to + ".hdr").c_str());
    }
    int in[2], out[2];
    if (pipe2(in, O_CLOEXEC) != 0) {
        f.error = "Couldn't start curl";
        return f;
    }
    if (pipe2(out, O_CLOEXEC) != 0) {
        close(in[0]);
        close(in[1]);
        f.error = "Couldn't start curl";
        return f;
    }
    // -q first: no ~/.curlrc. Everything else is the config on its standard input.
    const char* argv[] = {"curl", "-q", "-K", "-", nullptr};
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, in[0], 0);
    posix_spawn_file_actions_adddup2(&fa, out[1], 1);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    pid_t pid = 0;
    int rc = posix_spawnp(&pid, "curl", &fa, nullptr, const_cast<char* const*>(argv), environ);
    posix_spawn_file_actions_destroy(&fa);
    close(in[0]);
    close(out[1]);
    std::string body;
    int status = -1;
    if (rc == 0) {
        if (pid_out) pid_out->store(pid);
        // The config is far smaller than a pipe holds, so this never waits on curl.
        size_t done = 0;
        while (done < config.size()) {
            ssize_t n = write(in[1], config.data() + done, config.size() - done);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            done += size_t(n);
        }
    }
    close(in[1]);
    if (rc == 0) {
        char buf[8192];
        ssize_t n;
        while ((n = read(out[0], buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR)) {
            if (n > 0) body.append(buf, size_t(n));
            if (body.size() > kMaxPageBytes + 4096) {   // no Content-Length, and it kept coming
                f.too_big = true;
                kill(pid, SIGTERM);
                break;
            }
        }
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
        if (pid_out) pid_out->store(0);
        if (!r.picture && !g_setup.cookie_jar.empty()) chmod(g_setup.cookie_jar.c_str(), 0600);   // sign-ins: only for you
    }
    close(out[0]);
    auto drop_download = [&] {
        if (r.save_to.empty()) return;
        unlink((r.save_to + ".part").c_str());
        unlink((r.save_to + ".hdr").c_str());
    };
    if (rc != 0) {
        f.error = "curl is missing";
        return f;
    }
    if (f.too_big) {
        f.error = "Too large to show";
        return f;
    }
    size_t m = body.rfind("\n\x1f");
    if (m == std::string::npos) {
        f.stopped = WIFSIGNALED(status);
        f.error = f.stopped ? "Stopped" : "Couldn't connect (offline?)";
        drop_download();
        return f;
    }
    std::vector<std::string> tail;
    for (size_t p = m + 2; p <= body.size();) {
        size_t e = body.find('\x1f', p);
        if (e == std::string::npos) e = body.size();
        tail.push_back(body.substr(p, e - p));
        p = e + 1;
    }
    body.erase(m);
    tail.resize(5);
    f.status = std::atoi(tail[0].c_str());
    f.content_type = tail[1];
    if (!tail[2].empty()) f.url = tail[2];
    int exit_code = std::atoi(tail[3].c_str());
    if (exit_code == 63) {   // the site said how big it is, and it is more than a page
        f.too_big = true;
        f.error = "Too large to show";
        drop_download();
        return f;
    }
    if (exit_code != 0 || f.status == 0) {
        f.error = curl_error(exit_code);
        drop_download();
        return f;
    }
    if (f.status == 401) {
        std::string www = tail[4], lw = lower(www);
        if (lw.find("basic") != std::string::npos || lw.find("digest") != std::string::npos) {
            f.wants_sign_in = true;
            size_t rp = lw.find("realm=\"");
            if (rp != std::string::npos) f.realm = www.substr(rp + 7, www.find('"', rp + 7) - rp - 7);
        }
    }
    if (f.status < 200 || f.status >= 300) {
        f.error = http_error(f.status);
        drop_download();
        // The site's own error page is worth showing if it says something.
        if (r.save_to.empty() && !r.picture && body.size() > 200 && lower(f.content_type).find("html") != std::string::npos) {
            f.body = std::move(body);
            f.ok = true;
        }
        return f;
    }
    if (!r.save_to.empty()) {
        unlink((r.save_to + ".hdr").c_str());
        if (rename((r.save_to + ".part").c_str(), r.save_to.c_str()) != 0) {
            f.error = "Couldn't write the file (is the card full?)";
            unlink((r.save_to + ".part").c_str());
            return f;
        }
    }
    f.body = std::move(body);
    f.ok = true;
    return f;
#endif
}

Fetched load(const Request& r, bool prefer_cache, std::atomic<int>* pid) {
    if (r.url.compare(0, 7, "file://") == 0) return fetch_file(r.url);
    std::string key = cache_key(r);
    Fetched cached;
    bool have = cache_get(key, cached);
    if (prefer_cache && have) return cached;
    Fetched f = fetch_http(r, pid);
    // A folder on GitHub ("apps/battery" from a README): try its README.
    if (f.status == 404 && !r.is_post && r.url.find("raw.githubusercontent.com/") != std::string::npos) {
        std::string path = r.url.substr(0, r.url.find_first_of("?#"));
        std::string last = path.substr(path.rfind('/') + 1);
        if (last.find('.') == std::string::npos) {
            Request alt = r;
            alt.url = path + (path.back() == '/' ? "" : "/") + "README.md";
            Fetched g = fetch_http(alt, pid);
            if (g.ok && g.status < 300) {
                cache_put(key, g);
                return g;
            }
        }
    }
    if (f.ok && f.status >= 200 && f.status < 300) {
        cache_put(key, f);
        return f;
    }
    // Offline (not: the site answered with an error): the saved copy, and why.
    if (have && f.status == 0 && !f.stopped && !f.too_big && !r.is_post) {
        cached.error = f.error;
        return cached;
    }
    return f;
}

}  // namespace zs::web
