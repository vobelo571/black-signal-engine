#pragma once
#include <regex>

namespace black_signal
{
// Invocation-local compiled patterns. Keep their spelling, grammar and default
// flags identical to the upstream unlocalizer; only construction frequency
// changes (four per script, rather than two or more per nonempty line).
struct UnlocalizeRegex
{
    const std::regex function{R"((^local)([\t ]+)(function)([\t ]+)([_a-zA-Z].*)([\t ]*)(\(.*$))"};
    const std::regex variable{R"((^local)([\t ]+)(.*))"};
    const std::regex comment{R"((.*)--.*)"};
    const std::regex missing_value_comment{R"((.*)(--.*))"};
};
}
