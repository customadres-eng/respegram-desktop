/*
This file is part of RespeGram Desktop,
the official desktop application for the RespeGram messaging service.

For license and copyright information please follow this link:
https://github.com/respegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace twidget {
class IntlProvider;
class Json;
} // namespace twidget

namespace Tgw {

[[nodiscard]] QString UiLanguageTag();
[[nodiscard]] std::shared_ptr<twidget::IntlProvider> CreateIntl();
[[nodiscard]] std::shared_ptr<twidget::IntlProvider> CreateHostIntl();
[[nodiscard]] bool BasicCanConvert(const twidget::Json &value);

} // namespace Tgw
