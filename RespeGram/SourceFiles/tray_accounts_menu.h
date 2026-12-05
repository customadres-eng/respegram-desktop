/*
This file is part of RespeGram Desktop,
the official desktop application for the RespeGram messaging service.

For license and copyright information please follow this link:
https://github.com/respegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "platform/platform_tray.h"

namespace Core::TrayAccountsMenu {

void SetupChangesSubscription(
	Fn<void()> callback,
	rpl::lifetime &lifetime);
void Fill(Platform::Tray &tray);

} // namespace Core::TrayAccountsMenu
