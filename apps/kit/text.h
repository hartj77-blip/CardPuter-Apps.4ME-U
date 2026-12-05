// Text for the screen's font, shared by the apps that show text from
// elsewhere (web pages, a media server's names). The UI font has ASCII,
// Latin-1 and a little punctuation; fold() writes anything else with what it
// has (see text.cpp).
#pragma once

#include <string>

namespace zs::kit {

// "Łódź" -> "Lodz", "Привет" -> "Privet", "Tiếng Việt" -> "Tieng Viet",
// "Nathan Fielder： Love" -> "Nathan Fielder: Love", "日本語" -> "[Chinese characters]".
std::string fold(const std::string& s);

}  // namespace zs::kit
