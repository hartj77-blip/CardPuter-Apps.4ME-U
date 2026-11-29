// The Browser's requests (net.h). Alone it checks what curl is told; given a
// stand-in site's address it makes real requests against it:
//   tests/net-test.sh      (starts tests/fake_site.py and runs this with its address)
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

#include "apps/browser/net.h"

using namespace zs::web;

static int failures = 0;
#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                \
        }                                                              \
    } while (0)
#define HAS(text, part)                                                                                  \
    do {                                                                                                 \
        std::string _t = (text);                                                                         \
        if (_t.find(part) == std::string::npos) {                                                        \
            std::printf("FAIL %s:%d  no \"%s\" in:\n%s\n", __FILE__, __LINE__, std::string(part).c_str(), _t.c_str()); \
            ++failures;                                                                                  \
        }                                                                                                \
    } while (0)

static std::string slurp(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static void config_tests() {
    Request r;
    r.url = "https://example.com/a b?q=[1]#frag";
    r.referer = "https://example.com/from?x=1#top";
    std::string c = curl_config(r);
    HAS(c, "url = \"https://example.com/a%20b?q=[1]\"\n");   // no space, no fragment
    HAS(c, "globoff\n");                                       // [1] is not a range to curl
    HAS(c, "referer = \"https://example.com/from?x=1\"\n");
    HAS(c, "proto = \"=http,https\"\n");                       // a redirect can't reach file:// or the like
    HAS(c, "max-filesize = 4194304\n");
    CHECK(c.find("data-binary") == std::string::npos);
    CHECK(c.find("user =") == std::string::npos);

    // Another site is only told which site you came from; an http one, from https, nothing.
    r.url = "https://other.example/";
    HAS(curl_config(r), "referer = \"https://example.com/\"\n");
    r.url = "http://other.example/";
    CHECK(curl_config(r).find("referer") == std::string::npos);

    // A form: its body and a sign-in, quoted so nothing in them is read as an option.
    Request p;
    p.url = "https://example.com/login";
    p.is_post = true;
    p.post = "user=a%40b&note=line1%0D%0Aline2";
    p.user = "ada";
    p.password = "a\"b\\c\nurl = \"http://evil.example/\"";
    c = curl_config(p);
    HAS(c, "data-binary = \"user=a%40b&note=line1%0D%0Aline2\"\n");
    HAS(c, "user = \"ada:a\\\"b\\\\c\\nurl = \\\"http://evil.example/\\\"\"\n");
    CHECK(c.find("\nurl = \"http://evil.example/\"") == std::string::npos);

    // A form with a file: text fields can never name a file, and the file's path is quoted twice over.
    Request m;
    m.url = "https://example.com/upload";
    m.is_post = m.multipart = true;
    m.parts = {{"note", "@/etc/passwd", false}, {"doc", "/home/pi/My \"best\" file.txt", true}};
    c = curl_config(m);
    HAS(c, "form-string = \"note=@/etc/passwd\"\n");
    HAS(c, "form = \"doc=@\\\"/home/pi/My \\\\\\\"best\\\\\\\" file.txt\\\"\"\n");

    // A download: no size limit, written to a .part file.
    Request d;
    d.url = "https://example.com/big.iso";
    d.save_to = "/tmp/Downloads/big.iso";
    c = curl_config(d);
    HAS(c, "output = \"/tmp/Downloads/big.iso.part\"\n");
    CHECK(c.find("max-filesize") == std::string::npos);
    CHECK(c.find("max-time") == std::string::npos);

    CHECK(language_from_env("de_DE.UTF-8") == "de-DE,de;q=0.9,en;q=0.7");
    CHECK(language_from_env("en_GB.UTF-8") == "en-GB,en;q=0.9");
    CHECK(language_from_env("C") == "en");
    CHECK(language_from_env(nullptr) == "en");
    CHECK(language_from_env("x\"; evil") == "en");
    CHECK(url_host("https://User@Example.COM:8080/a?b") == "example.com:8080");
    CHECK(url_path_decode("a%20b%2Fc%zz") == "a b/c%zz");
}

static void site_tests(const std::string& site, const std::string& dir) {
    NetSetup s;
    s.cache_dir = dir + "/cache";
    s.cookie_jar = dir + "/cookies.txt";
    s.language = "en-GB,en;q=0.9";
    net_setup(s);

    // A page, and its copy for later.
    Request r;
    r.url = site + "/page";
    Fetched f = load(r, false, nullptr);
    CHECK(f.ok && f.status == 200 && !f.from_cache);
    HAS(f.body, "<h1>Hello</h1>");
    HAS(f.content_type, "text/html");
    f = load(r, true, nullptr);
    CHECK(f.ok && f.from_cache);
    HAS(f.body, "<h1>Hello</h1>");

    // A redirect is followed, and the address is the one it led to.
    r.url = site + "/redirect";
    f = load(r, false, nullptr);
    CHECK(f.ok && f.url == site + "/page");
    r.url = site + "/loop";
    f = load(r, false, nullptr);
    CHECK(!f.ok);
    HAS(f.error, "too many redirects");

    // What the site is told: who is asking, in what language, from where; and the cookie it set.
    r.url = site + "/cookie";
    CHECK(load(r, false, nullptr).ok);
    struct stat st{};
    CHECK(stat(s.cookie_jar.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);   // sign-ins: only for you
    r.url = site + "/echo";
    r.referer = site + "/page?secret=1";
    f = load(r, false, nullptr);
    HAS(f.body, "method=GET");
    HAS(f.body, "agent=Mozilla/5.0 ");
    HAS(f.body, "ZeroOS-Browser/");
    HAS(f.body, "referer=" + site + "/page?secret=1");
    HAS(f.body, "language=en-GB,en;q=0.9");
    HAS(f.body, "cookie=session=abc123");

    // A form sent with POST, kept for Back under what was sent.
    Request p;
    p.url = site + "/echo";
    p.is_post = true;
    p.post = "q=two+words&n=%C3%A9";
    f = load(p, false, nullptr);
    HAS(f.body, "method=POST");
    HAS(f.body, "type=application/x-www-form-urlencoded");
    HAS(f.body, "body=q=two+words&n=%C3%A9");
    Fetched back = load(p, true, nullptr);
    CHECK(back.from_cache);
    HAS(back.body, "body=q=two+words");
    Request other = p;
    other.post = "q=else";
    CHECK(cache_key(other) != cache_key(p));

    // A form with a file.
    std::string file = dir + "/My \"best\" file.txt";
    std::ofstream(file) << "file contents here";
    Request m;
    m.url = site + "/upload";
    m.is_post = m.multipart = true;
    m.parts = {{"title", "@not a file; type=x", false}, {"doc", file, true}, {"lines", "one\ntwo", false}};
    f = load(m, false, nullptr);
    CHECK(f.ok);
    HAS(f.body, "type=multipart/form-data");
    HAS(f.body, "field title=@not a file; type=x");
    HAS(f.body, "(18 bytes) b'file content'");
    HAS(f.body, "field lines=one");

    // A sign-in: asked for, refused when wrong, let in when right.
    Request a;
    a.url = site + "/private";
    f = load(a, false, nullptr);
    CHECK(f.status == 401 && f.wants_sign_in && f.realm == "The vault");
    a.user = "ada";
    a.password = "wrong";
    f = load(a, false, nullptr);
    CHECK(f.status == 401 && f.wants_sign_in);
    a.password = "lace \"1815\"";
    f = load(a, false, nullptr);
    CHECK(f.ok && f.status == 200);
    HAS(f.body, "Welcome, ada.");

    // Errors: the site's own page when it has one, words when it doesn't; neither is kept.
    Request e;
    e.url = site + "/missing";
    f = load(e, false, nullptr);
    CHECK(f.ok && f.status == 404 && f.error == "Not found (404)");
    HAS(f.body, "No such page");
    Fetched none;
    CHECK(!cache_get(cache_key(e), none));
    e.url = site + "/teapot";
    f = load(e, false, nullptr);
    CHECK(!f.ok && f.status == 418 && f.error == "The server said 418");
    e.url = "http://127.0.0.1:9/";   // nothing listens there
    f = load(e, false, nullptr);
    CHECK(!f.ok && f.status == 0 && !f.error.empty());
    e.url = "http://no-such-host.invalid/";
    f = load(e, false, nullptr);
    CHECK(!f.ok);
    // Offline, a page read before comes from its copy, with why.
    e.url = site + "/page";
    Fetched page;
    CHECK(cache_get(cache_key(e), page));
    cache_put("http://127.0.0.1:9/", page);
    e.url = "http://127.0.0.1:9/";
    f = load(e, false, nullptr);
    CHECK(f.ok && f.from_cache && !f.error.empty());

    // Too big for a page: not fetched, and marked to be saved instead.
    Request big;
    big.url = site + "/big";
    f = load(big, false, nullptr);
    CHECK(!f.ok && f.too_big);

    // A download: the whole file, under its name; a second one beside it; a failed one leaves nothing.
    std::string dl = dir + "/Downloads";
    mkdir(dl.c_str(), 0755);
    Request d;
    d.url = site + "/file.bin";
    std::string name = free_name(dl, download_name(d.url, ""));
    CHECK(name == "file.bin");
    d.save_to = dl + "/" + name;
    f = fetch_http(d, nullptr);
    CHECK(f.ok && f.status == 200);
    std::string saved = slurp(d.save_to);
    CHECK(saved.size() == 256 * 400 && (unsigned char)saved[255] == 255 && saved[256] == 0);
    CHECK(access((d.save_to + ".part").c_str(), F_OK) != 0 && access((d.save_to + ".hdr").c_str(), F_OK) != 0);
    CHECK(free_name(dl, "file.bin") == "file-1.bin");
    big.save_to = dl + "/big";
    f = fetch_http(big, nullptr);   // a download has no size limit
    CHECK(f.ok && slurp(big.save_to).size() == 6u * 1024 * 1024);
    Request gone;
    gone.url = site + "/nothing.zip";
    gone.save_to = dl + "/nothing.zip";
    f = fetch_http(gone, nullptr);
    CHECK(!f.ok && f.status == 404);
    CHECK(access(gone.save_to.c_str(), F_OK) != 0 && access((gone.save_to + ".part").c_str(), F_OK) != 0);

    // A local folder is a page of links, and a file its contents.
    f = fetch_file("file://" + dir + "/Downloads");
    CHECK(f.ok && f.content_type == "text/markdown");
    HAS(f.body, "- [file.bin](<file.bin>)");
    f = fetch_file("file://" + dir + "/My%20%22best%22%20file.txt");
    CHECK(f.ok && f.body == "file contents here");
    CHECK(!fetch_file("file://" + dir + "/nope").ok);
}

int main(int argc, char** argv) {
    config_tests();
    if (argc >= 2) {
        char tmpl[] = "/tmp/zs-net-test-XXXXXX";
        std::string dir = mkdtemp(tmpl);
        site_tests(argv[1], dir);
        std::string rm = "rm -rf '" + dir + "'";
        if (std::system(rm.c_str()) != 0) ++failures;
    }
    std::printf(failures ? "browser_net_test: %d failed\n" : argc >= 2 ? "browser_net_test: all passed\n"
                         : "browser_net_test: what curl is told passed (tests/net-test.sh makes the real requests)\n",
                failures);
    return failures ? 1 : 0;
}
