/*
This file is part of RespeGram Desktop, a fork of RespeGram Desktop.

For license and copyright information please follow this link:
https://github.com/respegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "respegram/sg_money_api.h"

namespace Window {
class SessionController;
} // namespace Window

namespace RespeGram::Money {

// The own GRAM / Stars card editor (Android SGCardEditorActivity): the
// background is any own unique gift, stickers are own unique gifts and
// static stickers, moved / scaled / rotated right on the card, up to
// kMaxStickers, saved with sgcard.saveCard. Without a purchase it shows
// the @RespeGramApp purchase prompt instead.
void ShowCardEditor(
	not_null<Window::SessionController*> controller,
	Kind kind);

// Android SGCardsActivity.buildPromo: «Купить в @RespeGramApp».
void ShowCardsPurchaseBox(not_null<Window::SessionController*> controller);

} // namespace RespeGram::Money
