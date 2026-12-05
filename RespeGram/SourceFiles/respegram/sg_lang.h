/*
This file is part of RespeGram Desktop, a fork of RespeGram Desktop.

For license and copyright information please follow this link:
https://github.com/respegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace RespeGram {

// The value of a lang key: RespeGram keys get their Russian text when the
// current language is Russian and the language pack does not translate them.
[[nodiscard]] QString LangValue(ushort key, QString value);

} // namespace RespeGram
