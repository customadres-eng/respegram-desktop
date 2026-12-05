/*
This file is part of RespeGram Desktop,
the official desktop application for the RespeGram messaging service.

For license and copyright information please follow this link:
https://github.com/respegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Ui {
enum class TouchScrollState;
} // namespace Ui

namespace HistoryView {

void UpdateTouchSpeed(
	QPoint &speed,
	crl::time &speedTime,
	QPoint &prevPos,
	bool &prevPosValid,
	QPoint pos,
	Ui::TouchScrollState state);

} // namespace HistoryView
