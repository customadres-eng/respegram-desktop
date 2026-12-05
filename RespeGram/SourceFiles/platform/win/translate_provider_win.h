/*
This file is part of RespeGram Desktop,
the official desktop application for the RespeGram messaging service.

For license and copyright information please follow this link:
https://github.com/respegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "platform/platform_translate_provider.h"

namespace Platform {

inline bool IsTranslateProviderAvailable() {
	return false;
}

inline std::unique_ptr<Ui::TranslateProvider> CreateTranslateProvider() {
	return nullptr;
}

} // namespace Platform
