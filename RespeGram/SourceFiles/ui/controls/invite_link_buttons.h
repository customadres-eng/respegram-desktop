/*
This file is part of RespeGram Desktop,
the official desktop application for the RespeGram messaging service.

For license and copyright information please follow this link:
https://github.com/respegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Ui {

class AbstractButton;
class VerticalLayout;

void AddCopyShareLinkButtons(
	not_null<VerticalLayout*> container,
	Fn<void()> copyLink,
	Fn<void()> shareLink);

void AddReactivateLinkButton(
	not_null<VerticalLayout*> container,
	Fn<void()> editLink);

void AddDeleteLinkButton(
	not_null<VerticalLayout*> container,
	Fn<void()> deleteLink);

struct JoinedCountContent {
	int count = 0;
	QImage userpics;
};

not_null<AbstractButton*> AddJoinedCountButton(
	not_null<VerticalLayout*> container,
	rpl::producer<JoinedCountContent> content,
	style::margins padding);

} // namespace Ui
