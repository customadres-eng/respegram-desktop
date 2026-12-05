/*
This file is part of RespeGram Desktop,
the official desktop application for the RespeGram messaging service.

For license and copyright information please follow this link:
https://github.com/respegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace twidget {
class SandboxResources;
} // namespace twidget

namespace Tgw {

void PrepareResources(
	Fn<void(std::shared_ptr<twidget::SandboxResources>)> done);
[[nodiscard]] bool StopResources(Fn<void()> stopped);
[[nodiscard]] bool ResourcesFailed();

} // namespace Tgw
