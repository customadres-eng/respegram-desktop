/*
This file is part of RespeGram Desktop,
the official desktop application for the RespeGram messaging service.

For license and copyright information please follow this link:
https://github.com/respegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Editor {

struct VideoQualityLevel {
	// Target shorter side, zero means the original resolution is kept.
	int shorterSide = 0;
	QSize resolution;

	friend inline bool operator==(
		const VideoQualityLevel &,
		const VideoQualityLevel &) = default;
};

[[nodiscard]] std::vector<VideoQualityLevel> VideoQualityLevels(QSize edited);

[[nodiscard]] QString VideoQualityLabel(const VideoQualityLevel &level);

} // namespace Editor
