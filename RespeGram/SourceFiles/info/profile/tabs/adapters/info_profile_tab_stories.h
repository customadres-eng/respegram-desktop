/*
This file is part of RespeGram Desktop,
the official desktop application for the RespeGram messaging service.

For license and copyright information please follow this link:
https://github.com/respegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "info/profile/tabs/info_profile_tab_content.h"

namespace Info::Profile {

[[nodiscard]] MediaTabDescriptor MakeStoriesTabDescriptor(
	not_null<PeerData*> peer);

} // namespace Info::Profile
