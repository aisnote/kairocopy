// lang.hpp — the window's languages: Chinese (as written in the code), English, Japanese. A text is looked up by its
// Chinese form; {1}..{9} in it are filled in order. In English, {s1}..{s9} become "s" unless that argument is "1".
#pragma once
#include <initializer_list>
#include <string>

namespace kc {

enum class Lang { Zh, En, Ja };
extern Lang g_lang;

Lang lang_of_system();                       // the Windows display language: Chinese, Japanese, else English
const wchar_t* lang_code(Lang l);            // "zh", "en", "ja" (the settings)
bool lang_from_code(const std::wstring& code, Lang& l);

std::wstring T(const wchar_t* zh);
std::wstring T(const wchar_t* zh, std::initializer_list<std::wstring> args);

}  // namespace kc
