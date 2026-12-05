/*
This file is part of RespeGram Desktop,
the official desktop application for the RespeGram messaging service.

For license and copyright information please follow this link:
https://github.com/respegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Data {

struct ColorProfileSet {
	std::vector<QColor> palette;
	std::vector<QColor> bg;
	std::vector<QColor> story;
};

struct ColorProfileData {
	ColorProfileSet light;
	ColorProfileSet dark;
};

} // namespace Data
