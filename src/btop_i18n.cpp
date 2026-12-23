#include "btop_i18n.hpp"

#include <cstdlib>
#ifdef __linux__
#include <libintl.h>
#endif

#ifndef BTOP_LOCALEDIR
#define BTOP_LOCALEDIR "/usr/share/locale"
#endif

namespace I18n {
	void init() {
#ifdef __linux__
		const char* locale_dir = std::getenv("BTOP_LOCALEDIR");
		bindtextdomain("btop", locale_dir && *locale_dir ? locale_dir : BTOP_LOCALEDIR);
		bind_textdomain_codeset("btop", "UTF-8");
		textdomain("btop");
#endif
	}

	std::string tr(std::string_view text) {
		if (text.empty()) return {};
#ifdef __linux__
		return gettext(std::string(text).c_str());
#else
		return std::string(text);
#endif
	}
}
