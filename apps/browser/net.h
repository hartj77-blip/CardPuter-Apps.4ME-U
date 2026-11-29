// The Browser's requests: pages, pictures, forms, uploads and downloads, each
// one run of curl (part of ZeroOS), and the copies kept to read offline. No
// LVGL in here, so it is tested on any machine against a stand-in web server
// (tests/net-test.sh).
//
// What is asked of curl goes to it as a config on its standard input, never
// on its command line: a password typed into a form, or a sign-in, is not
// there for another program on the device to read.
#pragma once

#include <atomic>
#include <string>
#include <vector>

#include "apps/browser/page.h"

namespace zs::web {

constexpr size_t kMaxPageBytes = 4 * 1024 * 1024;   // a page or picture to show; bigger is a download

struct Request {
    std::string url;
    bool is_post = false;
    std::string post;                        // the form's body (application/x-www-form-urlencoded)
    bool multipart = false;                  // a form that sends files: `parts` instead of `post`
    std::vector<Submission::Part> parts;
    std::string referer;                     // the page the link or form was on
    std::string user, password;              // the site asked for a sign-in (HTTP authentication)
    bool picture = false;                    // a picture in a page: asks for the kinds picture.cpp reads
    std::string save_to;                     // a download: the file to write (no size limit)
};

struct Fetched {
    bool ok = false;            // there is something to show (an error page from the site counts)
    int status = 0;             // the HTTP status; 0 for local files and saved copies
    std::string url;            // after redirects
    std::string content_type;
    std::string body;
    std::string error;          // why not, in words for the screen
    bool from_cache = false;
    bool too_big = false;       // more than kMaxPageBytes: save it instead
    bool wants_sign_in = false; // 401: the site asks for a user name and password
    std::string realm;          // ...and calls what you sign in to this
    bool stopped = false;       // the user stopped it
};

// Where things are kept and how the browser introduces itself. Call once.
struct NetSetup {
    std::string cache_dir;    // ~/.cache/zeroos/browser
    std::string cookie_jar;   // ~/.config/zeroos/browser/cookies.txt
    std::string language;     // "en-GB,en;q=0.8" (Accept-Language); empty: not sent
};
void net_setup(const NetSetup& s);
const NetSetup& net_setup();

// The name the browser gives a site.
extern const char* const kUserAgent;

// One request with curl. Blocks: run it off the UI thread. pid: curl's
// process while it runs, so the UI can stop it (kill).
Fetched fetch_http(const Request& r, std::atomic<int>* pid);
// A local file, or a folder as a page of links.
Fetched fetch_file(const std::string& url);
// A page load from start to finish: the saved copy if asked for (Back), else
// the network, else the saved copy with why the network failed.
Fetched load(const Request& r, bool prefer_cache, std::atomic<int>* pid);

// The saved copies. A form's answer is kept under the address and what was sent.
std::string cache_key(const Request& r);
void cache_put(const std::string& key, const Fetched& f);
bool cache_get(const std::string& key, Fetched& f);

// What curl is told for a request (its -K config). For the tests.
std::string curl_config(const Request& r);
// "%41%20b" -> "A b".
std::string url_path_decode(const std::string& s);
// "host.example" from an address.
std::string url_host(const std::string& url);
// A name in `dir` that no file has yet: "report.pdf", "report-1.pdf" ...
std::string free_name(const std::string& dir, const std::string& name);
// Write a file whole or not at all (a temporary file, then a rename).
bool write_file(const std::string& path, const std::string& data, int mode);
// Accept-Language from $LANG ("de_DE.UTF-8" -> "de-DE,de;q=0.9,en;q=0.7").
std::string language_from_env(const char* lang);

}  // namespace zs::web
