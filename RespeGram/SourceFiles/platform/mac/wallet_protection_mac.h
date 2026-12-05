/*
This file is part of RespeGram Desktop,
the official desktop application for the RespeGram messaging service.

For license and copyright information please follow this link:
https://github.com/respegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Platform {

// Registers the Touch ID Wallet::ProtectionProvider, which wraps the vault
// key to a Secure Enclave key; called once from Platform::start().
void RegisterWalletProtectionProvider();

} // namespace Platform
