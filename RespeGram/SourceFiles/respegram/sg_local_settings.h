/*
This file is part of RespeGram Desktop, a fork of RespeGram Desktop.

For license and copyright information please follow this link:
https://github.com/respegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

// RespeGram client-side switches (Android MusicPlayerConfig-like), kept in
// tdata/sg_settings.json, independent of the account.
namespace RespeGram::LocalSettings {

// «Profile» → «Gift bubbles»: pinned gifts orbit the avatar in glass
// bubbles (on) or sit around it the standard way (off).
inline constexpr auto kProfileGiftBubbles = "profile_gift_bubbles";

[[nodiscard]] bool Bool(const QString &key, bool defaultValue);
void SetBool(const QString &key, bool value);

[[nodiscard]] bool ProfileGiftBubbles();
void SetProfileGiftBubbles(bool value);

} // namespace RespeGram::LocalSettings
