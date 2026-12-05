/*
This file is part of RespeGram Desktop,
the official desktop application for the RespeGram messaging service.

For license and copyright information please follow this link:
https://github.com/respegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "base/object_ptr.h"

namespace Ui {
class RpWidget;

[[nodiscard]] object_ptr<RpWidget> CreateScreenReaderBar(
	not_null<QWidget*> parent,
	Fn<void()> disableCallback);

} // namespace Ui
