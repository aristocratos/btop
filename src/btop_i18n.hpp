#pragma once

#include <string>
#include <string_view>

#define N_(text) text

namespace I18n {
	void init();
	std::string tr(std::string_view text);
}
