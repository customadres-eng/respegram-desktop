/*
This file is part of RespeGram Desktop,
the official desktop application for the RespeGram messaging service.

For license and copyright information please follow this link:
https://github.com/respegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "mtproto/mtproto_dc_options.h"

#include "mtproto/details/mtproto_rsa_public_key.h"
#include "mtproto/details/mtproto_domain_resolver.h"
#include "mtproto/details/mtproto_signed_server_txt.h"
#include "mtproto/facade.h"
#include "mtproto/connection_tcp.h"
#include "storage/serialize_common.h"

#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace MTP {
namespace {

constexpr auto kVersion = 2;

using namespace details;

struct BuiltInDc {
	int id;
	const char *ip;
	int port;
};

// RespeGram runs a single, self-hosted MTProto server (gramsrv), not the
// real multi-DC RespeGram backend. Every dc_id below points at the same
// server. Startup never blocks on DNS: the built-in DCs are built with the
// baked-in reserve IPs (all of them are tried in parallel by the session),
// and the signed TXT _cfg.respegram.ru is fetched asynchronously
// afterwards via DNS-over-HTTPS (not system DNS). Only a record whose RSA
// signature verifies against the server identity key is used (same format
// and check as Android, see mtproto_signed_server_txt.h); unsigned A records
// of dc.respegram.ru are never applied, so a spoofed DNS / DoH answer
// cannot move the client to a foreign IP. A verified public IPv4 REPLACES
// every regular IPv4 endpoint, including ones saved from earlier
// dc_options, so the server can move without a client rebuild. If nothing
// verifies, the current addresses stay; after several failed connects in a
// row the lookup is repeated (debounced) and the reserve IPs are re-added.
constexpr auto kRespeGramServerHost = "_cfg.respegram.ru";
constexpr auto kRespeGramServerPort = 2398;
constexpr const char *kRespeGramServerFallbackIps[] = {
	"31.76.79.20",
};
constexpr auto kRespeGramDohTimeoutMs = 5000;
constexpr auto kRespeGramReresolveDebounce = 30 * crl::time(1000);

std::mutex RespeGramResolvedIpMutex;
std::string RespeGramResolvedIp; // Guarded by RespeGramResolvedIpMutex.

[[nodiscard]] std::string ResolvedRespeGramServerIp() {
	std::lock_guard<std::mutex> lock(RespeGramResolvedIpMutex);
	return RespeGramResolvedIp;
}

void RememberRespeGramServerIp(const std::string &ip) {
	std::lock_guard<std::mutex> lock(RespeGramResolvedIpMutex);
	RespeGramResolvedIp = ip;
}

// Resolved IP (if any) first, then the baked-in reserve IPs.
[[nodiscard]] std::vector<std::string> CurrentRespeGramServerIps() {
	auto result = std::vector<std::string>();
	const auto resolved = ResolvedRespeGramServerIp();
	if (!resolved.empty()) {
		result.push_back(resolved);
	}
	for (const auto ip : kRespeGramServerFallbackIps) {
		if (ranges::find(result, std::string(ip)) == end(result)) {
			result.push_back(ip);
		}
	}
	return result;
}

[[nodiscard]] bool IsInIPv4Range(quint32 value, quint32 base, int bits) {
	const auto mask = (bits <= 0)
		? quint32(0)
		: (quint32(0xFFFFFFFFU) << (32 - bits));
	return (value & mask) == (base & mask);
}

[[nodiscard]] constexpr quint32 MakeIPv4(quint32 a, quint32 b, quint32 c) {
	return (a << 24) | (b << 16) | (c << 8);
}

// Normalized address if the text is a usable public IPv4, empty otherwise.
// Cloudflare ranges are rejected too: if the zone is proxied, the A record
// points at Cloudflare, and MTProto on our port does not pass through it.
[[nodiscard]] std::string ValidRespeGramServerIp(const QString &text) {
	auto address = QHostAddress();
	if (!address.setAddress(text.trimmed())
		|| address.protocol() != QAbstractSocket::IPv4Protocol) {
		return {};
	}
	struct Range {
		quint32 base;
		int bits;
	};
	static constexpr Range kRejected[] = {
		{ MakeIPv4(0, 0, 0), 8 },
		{ MakeIPv4(10, 0, 0), 8 },
		{ MakeIPv4(100, 64, 0), 10 },
		{ MakeIPv4(127, 0, 0), 8 },
		{ MakeIPv4(169, 254, 0), 16 },
		{ MakeIPv4(172, 16, 0), 12 },
		{ MakeIPv4(192, 0, 0), 24 },
		{ MakeIPv4(192, 0, 2), 24 },
		{ MakeIPv4(192, 168, 0), 16 },
		{ MakeIPv4(198, 18, 0), 15 },
		{ MakeIPv4(198, 51, 100), 24 },
		{ MakeIPv4(203, 0, 113), 24 },
		{ MakeIPv4(224, 0, 0), 3 }, // Multicast, reserved, broadcast.
		// Cloudflare.
		{ MakeIPv4(104, 16, 0), 13 },
		{ MakeIPv4(104, 24, 0), 14 },
		{ MakeIPv4(172, 64, 0), 13 },
		{ MakeIPv4(188, 114, 96), 20 },
		{ MakeIPv4(162, 158, 0), 15 },
		{ MakeIPv4(141, 101, 64), 18 },
		{ MakeIPv4(108, 162, 192), 18 },
		{ MakeIPv4(190, 93, 240), 20 },
		{ MakeIPv4(197, 234, 240), 22 },
		{ MakeIPv4(198, 41, 128), 17 },
		{ MakeIPv4(173, 245, 48), 20 },
		{ MakeIPv4(103, 21, 244), 22 },
		{ MakeIPv4(103, 22, 200), 22 },
		{ MakeIPv4(103, 31, 4), 22 },
		{ MakeIPv4(131, 0, 72), 22 },
	};
	const auto value = quint32(address.toIPv4Address());
	for (const auto &range : kRejected) {
		if (IsInIPv4Range(value, range.base, range.bits)) {
			return {};
		}
	}
	return address.toString().toStdString();
}

[[nodiscard]] bool IsRespeGramServerEndpoint(
		const DcOptions::Endpoint &endpoint) {
	using Flag = DcOptions::Flag;
	return !isTemporaryDcId(endpoint.id)
		&& !(endpoint.flags & Flag::f_ipv6)
		&& !(endpoint.flags & Flag::f_cdn);
}

void DropDuplicateEndpoints(std::vector<DcOptions::Endpoint> &endpoints) {
	auto unique = std::vector<DcOptions::Endpoint>();
	unique.reserve(endpoints.size());
	for (auto &endpoint : endpoints) {
		const auto duplicate = ranges::any_of(unique, [&](
				const DcOptions::Endpoint &other) {
			return (other.ip == endpoint.ip) && (other.port == endpoint.port);
		});
		if (!duplicate) {
			unique.push_back(std::move(endpoint));
		}
	}
	endpoints = std::move(unique);
}

// Points every regular IPv4 endpoint at the given IP. Returns changed DCs.
std::vector<DcId> ReplaceRespeGramServerIp(
		base::flat_map<DcId, std::vector<DcOptions::Endpoint>> &data,
		const std::string &ip) {
	auto changed = std::vector<DcId>();
	for (auto &[dcId, endpoints] : data) {
		auto moved = false;
		for (auto &endpoint : endpoints) {
			if (IsRespeGramServerEndpoint(endpoint) && endpoint.ip != ip) {
				endpoint.ip = ip;
				moved = true;
			}
		}
		if (moved) {
			DropDuplicateEndpoints(endpoints);
			changed.push_back(dcId);
		}
	}
	return changed;
}

// Adds the reserve IPs to every DC that has a regular IPv4 endpoint.
std::vector<DcId> AddRespeGramFallbackIps(
		base::flat_map<DcId, std::vector<DcOptions::Endpoint>> &data) {
	using Flag = DcOptions::Flag;
	const auto ips = CurrentRespeGramServerIps();
	auto changed = std::vector<DcId>();
	for (auto &[dcId, endpoints] : data) {
		if (!ranges::any_of(endpoints, IsRespeGramServerEndpoint)) {
			continue;
		}
		auto added = false;
		for (const auto &ip : ips) {
			const auto has = ranges::any_of(endpoints, [&](
					const DcOptions::Endpoint &endpoint) {
				return (endpoint.ip == ip)
					&& (endpoint.port == kRespeGramServerPort);
			});
			if (!has) {
				endpoints.emplace_back(
					dcId,
					DcOptions::Flags(Flag::f_static),
					ip,
					kRespeGramServerPort,
					bytes::vector());
				added = true;
			}
		}
		if (added) {
			changed.push_back(dcId);
		}
	}
	return changed;
}

const BuiltInDc kBuiltInDcs[] = {
	{ 1, "", 0 },
	{ 2, "", 0 },
	{ 3, "", 0 },
	{ 4, "", 0 },
	{ 5, "", 0 },
};

const BuiltInDc kBuiltInDcsTest[] = {
	{ 1, "", 0 },
	{ 2, "", 0 },
	{ 3, "", 0 },
};

// RespeGram: no separate IPv4/IPv6 topology for a single self-hosted server.

// RespeGram runs a single self-hosted MTProto server (gramsrv). The list
// below holds the server identity key(s); the client accepts whichever one
// the server advertises in res_pq, so a second key can be added here while
// rotating the server identity without a client rebuild. These keys are
// public by design -- they are the same ones every client ships with.
namespace {

// RespeGram server identity key: 2048-bit RSA in PKCS#1 PEM form.
// SHA-1 fingerprint of its DER (SPKI) encoding:
// 4f2ca7fbda30544e5518526d5b56c4ff42ef988e
// The client accepts whichever key the server advertises in res_pq, so more
// than one entry can be kept here during a key rotation.
static const unsigned char sgServerKey0[] = {
		0x2d, 0x2d, 0x2d, 0x2d, 0x2d, 0x42, 0x45, 0x47, 0x49, 0x4e, 0x20, 0x52,
		0x53, 0x41, 0x20, 0x50, 0x55, 0x42, 0x4c, 0x49, 0x43, 0x20, 0x4b, 0x45,
		0x59, 0x2d, 0x2d, 0x2d, 0x2d, 0x2d, 0x0a, 0x4d, 0x49, 0x49, 0x42, 0x43,
		0x67, 0x4b, 0x43, 0x41, 0x51, 0x45, 0x41, 0x30, 0x73, 0x46, 0x54, 0x6c,
		0x41, 0x73, 0x58, 0x46, 0x7a, 0x66, 0x43, 0x46, 0x37, 0x45, 0x48, 0x73,
		0x54, 0x4b, 0x58, 0x66, 0x54, 0x71, 0x57, 0x72, 0x6f, 0x4a, 0x78, 0x36,
		0x42, 0x5a, 0x4c, 0x42, 0x6c, 0x38, 0x73, 0x31, 0x70, 0x6f, 0x32, 0x63,
		0x4f, 0x52, 0x35, 0x55, 0x4d, 0x4a, 0x43, 0x78, 0x2f, 0x56, 0x59, 0x0a,
		0x4e, 0x43, 0x68, 0x44, 0x63, 0x61, 0x59, 0x30, 0x43, 0x42, 0x48, 0x6f,
		0x45, 0x2b, 0x64, 0x6c, 0x38, 0x6b, 0x33, 0x4b, 0x66, 0x37, 0x33, 0x62,
		0x30, 0x68, 0x76, 0x53, 0x33, 0x45, 0x65, 0x53, 0x75, 0x43, 0x31, 0x2b,
		0x36, 0x71, 0x36, 0x74, 0x2f, 0x50, 0x4c, 0x30, 0x6c, 0x67, 0x53, 0x4f,
		0x4d, 0x62, 0x61, 0x4b, 0x4c, 0x32, 0x5a, 0x36, 0x4e, 0x75, 0x62, 0x41,
		0x55, 0x6e, 0x30, 0x52, 0x0a, 0x63, 0x4e, 0x6b, 0x6c, 0x38, 0x70, 0x69,
		0x75, 0x69, 0x74, 0x70, 0x4e, 0x56, 0x34, 0x73, 0x74, 0x75, 0x4a, 0x69,
		0x4f, 0x6f, 0x63, 0x47, 0x33, 0x64, 0x65, 0x54, 0x79, 0x4c, 0x4e, 0x4e,
		0x71, 0x4e, 0x66, 0x4f, 0x70, 0x32, 0x54, 0x4f, 0x38, 0x73, 0x73, 0x61,
		0x38, 0x73, 0x36, 0x75, 0x52, 0x4e, 0x37, 0x59, 0x62, 0x64, 0x67, 0x30,
		0x49, 0x6b, 0x53, 0x62, 0x70, 0x6a, 0x59, 0x41, 0x6d, 0x0a, 0x53, 0x4e,
		0x58, 0x4d, 0x58, 0x57, 0x6b, 0x35, 0x58, 0x7a, 0x53, 0x34, 0x78, 0x54,
		0x42, 0x64, 0x57, 0x66, 0x62, 0x39, 0x5a, 0x59, 0x58, 0x59, 0x63, 0x68,
		0x75, 0x41, 0x4b, 0x73, 0x6f, 0x48, 0x73, 0x63, 0x63, 0x70, 0x38, 0x35,
		0x46, 0x35, 0x50, 0x50, 0x37, 0x2f, 0x53, 0x63, 0x4e, 0x69, 0x44, 0x63,
		0x6a, 0x34, 0x45, 0x61, 0x71, 0x69, 0x70, 0x58, 0x2b, 0x45, 0x4f, 0x79,
		0x42, 0x30, 0x0a, 0x76, 0x34, 0x2b, 0x32, 0x71, 0x78, 0x43, 0x65, 0x45,
		0x52, 0x44, 0x46, 0x72, 0x6f, 0x6d, 0x52, 0x2f, 0x61, 0x31, 0x6b, 0x4b,
		0x78, 0x48, 0x34, 0x64, 0x65, 0x6c, 0x6f, 0x73, 0x6c, 0x2f, 0x74, 0x65,
		0x4b, 0x36, 0x48, 0x55, 0x76, 0x6a, 0x49, 0x63, 0x6e, 0x79, 0x32, 0x51,
		0x6c, 0x69, 0x53, 0x70, 0x43, 0x45, 0x35, 0x39, 0x50, 0x38, 0x55, 0x53,
		0x6e, 0x4b, 0x6a, 0x68, 0x6f, 0x74, 0x32, 0x0a, 0x54, 0x61, 0x51, 0x6f,
		0x62, 0x4f, 0x59, 0x2f, 0x71, 0x66, 0x58, 0x65, 0x2b, 0x4f, 0x42, 0x46,
		0x76, 0x67, 0x6c, 0x59, 0x6f, 0x46, 0x74, 0x45, 0x42, 0x4d, 0x47, 0x71,
		0x69, 0x6a, 0x58, 0x31, 0x75, 0x51, 0x49, 0x44, 0x41, 0x51, 0x41, 0x42,
		0x0a, 0x2d, 0x2d, 0x2d, 0x2d, 0x2d, 0x45, 0x4e, 0x44, 0x20, 0x52, 0x53,
		0x41, 0x20, 0x50, 0x55, 0x42, 0x4c, 0x49, 0x43, 0x20, 0x4b, 0x45, 0x59,
		0x2d, 0x2d, 0x2d, 0x2d, 0x2d, 0x0a,
};

[[nodiscard]] std::vector<std::string> SgServerPublicKeys() {
	std::vector<std::string> keys;
	keys.emplace_back(
		reinterpret_cast<const char*>(sgServerKey0),
		sizeof(sgServerKey0));
	return keys;
}
} // namespace

} // namespace

class DcOptions::WriteLocker {
public:
	WriteLocker(not_null<DcOptions*> that)
	: _that(that)
	, _lock(&_that->_useThroughLockers) {
	}

	void unlock() {
		_lock.unlock();
	}

	~WriteLocker() {
		_that->computeCdnDcIds();
	}

private:
	not_null<DcOptions*> _that;
	QWriteLocker _lock;

};

class DcOptions::ReadLocker {
public:
	ReadLocker(not_null<const DcOptions*> that)
	: _lock(&that->_useThroughLockers) {
	}

	void unlock() {
		_lock.unlock();
	}

private:
	QReadLocker _lock;

};

DcOptions::DcOptions(Environment environment)
: _environment(environment) {
	constructFromBuiltIn();
}

DcOptions::DcOptions(const DcOptions &other)
: _environment(other._environment)
, _data(other._data)
, _cdnDcIds(other._cdnDcIds)
, _publicKeys(other._publicKeys)
, _cdnPublicKeys(other._cdnPublicKeys)
, _immutable(other._immutable) {
}

DcOptions::~DcOptions() = default;

bool DcOptions::ValidateSecret(bytes::const_span secret) {
	// See also TcpConnection::Protocol::Create.
	return (secret.size() >= 21 && secret[0] == bytes::type(0xEE))
		|| (secret.size() == 17 && secret[0] == bytes::type(0xDD))
		|| (secret.size() == 16)
		|| secret.empty();
}

void DcOptions::readBuiltInPublicKeys() {
	auto keys = SgServerPublicKeys(); // self-hosted server uses the same keys in every environment
	for (auto &key : keys) {
		auto parsed = RSAPublicKey(bytes::make_span(key.data(), key.size()));
		if (parsed.valid()) {
			_publicKeys.emplace(parsed.fingerprint(), std::move(parsed));
		} else {
			LOG(("MTP Error: could not read a built-in public RSA key."));
		}
		volatile char *p = const_cast<volatile char*>(key.data());
		for (auto i = std::size_t(); i != key.size(); ++i) p[i] = 0;
	}
}

Environment DcOptions::environment() const {
	return _environment;
}

bool DcOptions::isTestMode() const {
	return (_environment != Environment::Production);
}

void DcOptions::constructFromBuiltIn() {
	WriteLocker lock(this);
	_data.clear();

	readBuiltInPublicKeys();

	const auto serverIps = CurrentRespeGramServerIps();
	const auto list = isTestMode()
		? gsl::make_span(kBuiltInDcsTest)
		: gsl::make_span(kBuiltInDcs).subspan(0);
	for (const auto &entry : list) {
		const auto flags = Flag::f_static | 0;
		for (const auto &serverIp : serverIps) {
			applyOneGuarded(
				entry.id,
				flags,
				serverIp,
				kRespeGramServerPort,
				{});
			DEBUG_LOG(("MTP Info: adding built in DC %1 connect option: "
				"%2:%3"
				).arg(entry.id
				).arg(QString::fromStdString(serverIp)
				).arg(kRespeGramServerPort));
		}
	}

	// RespeGram: the self-hosted server has no separate IPv6 endpoint.
}

void DcOptions::startBuiltInServerLookup(not_null<QObject*> context) {
	startServerLookup(context, false);
}

void DcOptions::reresolveBuiltInServer(not_null<QObject*> context) {
	if (_immutable || _serverLookupRunning) {
		return;
	}
	const auto now = crl::now();
	if (_serverLookupStartedAt
		&& now - _serverLookupStartedAt < kRespeGramReresolveDebounce) {
		return;
	}
	LOG(("MTP Info: server unreachable, resolving %1 again."
		).arg(kRespeGramServerHost));
	startServerLookup(context, true);
}

void DcOptions::startServerLookup(
		not_null<QObject*> context,
		bool afterFailures) {
	if (_immutable || _serverLookupRunning) {
		return;
	}
	_serverLookupRunning = true;
	_serverLookupStartedAt = crl::now();

	LOG(("MTP Info: fetching signed TXT %1 via DNS-over-HTTPS."
		).arg(kRespeGramServerHost));
	startDohServerLookup(context, afterFailures);
}

void DcOptions::startDohServerLookup(
		not_null<QObject*> context,
		bool afterFailures) {
	struct State {
		int pending = 0;
		bool done = false;
	};
	const auto state = std::make_shared<State>();
	const auto manager = new QNetworkAccessManager(context.get());
	const auto host = QString::fromLatin1(kRespeGramServerHost);
	const auto urls = std::vector<QUrl>{
		QUrl(QStringLiteral(
			"https://cloudflare-dns.com/dns-query?name=%1&type=TXT").arg(host)),
		QUrl(QStringLiteral(
			"https://dns.google/resolve?name=%1&type=TXT").arg(host)),
	};
	const auto finishOne = [=](const std::string &ip) {
		if (!state->done && !ip.empty()) {
			state->done = true;
			finishServerLookup(ip, afterFailures);
		}
		if (--state->pending > 0) {
			return;
		}
		if (!state->done) {
			state->done = true;
			LOG(("MTP Warning: no correctly signed TXT %1 "
				"via DNS-over-HTTPS."
				).arg(kRespeGramServerHost));
			finishServerLookup(std::string(), afterFailures);
		}
		manager->deleteLater();
	};
	for (const auto &url : urls) {
		auto request = QNetworkRequest(url);
		request.setRawHeader("accept", "application/dns-json");
		request.setRawHeader("User-Agent", details::DnsUserAgent());
		const auto reply = manager->get(request);
		++state->pending;
		QObject::connect(reply, &QNetworkReply::finished, manager, [=] {
			auto ip = std::string();
			if (reply->error() == QNetworkReply::NoError) {
				const auto entries = details::ParseDnsResponse(
					reply->readAll(),
					16); // TXT records only.
				const auto key = SgServerPublicKeys().front();
				for (const auto &entry : entries) {
					const auto txt = details::UnquoteDnsTxt(
						entry.data.toStdString());
					const auto signedIp = details::VerifySignedServerTxt(
						txt,
						key,
						kRespeGramServerPort);
					ip = signedIp.empty()
						? std::string()
						: ValidRespeGramServerIp(
							QString::fromStdString(signedIp));
					if (!ip.empty()) {
						break;
					}
					LOG(("MTP Warning: TXT %1 from %2 rejected "
						"(bad signature, format or address)."
						).arg(kRespeGramServerHost
						).arg(reply->url().host()));
				}
			}
			reply->deleteLater();
			finishOne(ip);
		});
	}
	QTimer::singleShot(kRespeGramDohTimeoutMs, manager, [=] {
		for (const auto reply : manager->findChildren<QNetworkReply*>()) {
			if (reply->isRunning()) {
				reply->abort();
			}
		}
	});
}

void DcOptions::finishServerLookup(
		const std::string &ip,
		bool afterFailures) {
	_serverLookupRunning = false;
	if (_immutable) {
		return;
	}
	auto changed = std::vector<DcId>();
	if (!ip.empty() && (!afterFailures || ip != ResolvedRespeGramServerIp())) {
		RememberRespeGramServerIp(ip);
		{
			WriteLocker lock(this);
			changed = ReplaceRespeGramServerIp(_data, ip);
		}
		LOG(("MTP Info: %1 resolved to %2, %3 DC(s) moved to it."
			).arg(kRespeGramServerHost
			).arg(QString::fromStdString(ip)
			).arg(int(changed.size())));
	} else if (afterFailures) {
		// Nothing new from DNS: try the reserve IPs alongside again.
		{
			WriteLocker lock(this);
			changed = AddRespeGramFallbackIps(_data);
		}
		LOG(("MTP Info: no new address for %1, reserve IPs re-added "
			"to %2 DC(s)."
			).arg(kRespeGramServerHost
			).arg(int(changed.size())));
	}
	for (const auto dcId : changed) {
		_changed.fire_copy(dcId);
	}
}

void DcOptions::processFromList(
		const QVector<MTPDcOption> &options,
		bool overwrite) {
	if (options.empty() || _immutable) {
		return;
	}

	auto data = [&] {
		if (overwrite) {
			return base::flat_map<DcId, std::vector<Endpoint>>();
		}
		ReadLocker lock(this);
		return _data;
	}();
	for (auto &mtpOption : options) {
		if (mtpOption.type() != mtpc_dcOption) {
			LOG(("Wrong type in DcOptions: %1").arg(mtpOption.type()));
			continue;
		}

		const auto &option = mtpOption.c_dcOption();
		auto dcId = option.vid().v;
		auto flags = option.vflags().v;
		auto ip = std::string(
			option.vip_address().v.constData(),
			option.vip_address().v.size());
		auto port = option.vport().v;
		auto secret = bytes::make_vector(option.vsecret().value_or_empty());
		ApplyOneOption(data, dcId, flags, ip, port, secret);
	}

	// RespeGram: the domain is the source of truth for the server address,
	// the reserve IPs stay as parallel candidates.
	const auto resolved = ResolvedRespeGramServerIp();
	if (!resolved.empty()) {
		ReplaceRespeGramServerIp(data, resolved);
	}
	AddRespeGramFallbackIps(data);

	const auto difference = [&] {
		WriteLocker lock(this);
		auto result = CountOptionsDifference(_data, data);
		if (!result.empty()) {
			_data = std::move(data);
		}
		return result;
	}();
	for (const auto dcId : difference) {
		_changed.fire_copy(dcId);
	}
}

void DcOptions::setFromList(const MTPVector<MTPDcOption> &options) {
	processFromList(options.v, true);
}

void DcOptions::addFromList(const MTPVector<MTPDcOption> &options) {
	processFromList(options.v, false);
}

void DcOptions::addFromOther(DcOptions &&options) {
	if (this == &options || _immutable) {
		return;
	}

	auto idsChanged = std::vector<DcId>();
	{
		ReadLocker lock(&options);
		if (options._data.empty()) {
			return;
		}

		idsChanged.reserve(options._data.size());
		{
			WriteLocker lock(this);
			const auto changed = [&](const std::vector<Endpoint> &list) {
				auto result = false;
				for (const auto &endpoint : list) {
					const auto dcId = endpoint.id;
					const auto flags = endpoint.flags;
					const auto &ip = endpoint.ip;
					const auto port = endpoint.port;
					const auto &secret = endpoint.secret;
					if (applyOneGuarded(dcId, flags, ip, port, secret)) {
						result = true;
					}
				}
				return result;
			};
			for (const auto &item : base::take(options._data)) {
				if (changed(item.second)) {
					idsChanged.push_back(item.first);
				}
			}
			for (auto &item : options._cdnPublicKeys) {
				for (auto &entry : item.second) {
					_cdnPublicKeys[item.first].insert(std::move(entry));
				}
			}
		}
	}
	for (const auto dcId : idsChanged) {
		_changed.fire_copy(dcId);
	}
}

void DcOptions::constructAddOne(
		int id,
		Flags flags,
		const std::string &ip,
		int port,
		const bytes::vector &secret) {
	WriteLocker lock(this);
	applyOneGuarded(BareDcId(id), flags, ip, port, secret);
}

bool DcOptions::applyOneGuarded(
		DcId dcId,
		Flags flags,
		const std::string &ip,
		int port,
		const bytes::vector &secret) {
	return ApplyOneOption(_data, dcId, flags, ip, port, secret);
}

bool DcOptions::ApplyOneOption(
		base::flat_map<DcId, std::vector<Endpoint>> &data,
		DcId dcId,
		Flags flags,
		const std::string &ip,
		int port,
		const bytes::vector &secret) {
	auto i = data.find(dcId);
	if (i != data.cend()) {
		for (auto &endpoint : i->second) {
			if (endpoint.ip == ip && endpoint.port == port) {
				return false;
			}
		}
		i->second.emplace_back(dcId, flags, ip, port, secret);
	} else {
		data.emplace(dcId, std::vector<Endpoint>(
			1,
			Endpoint(dcId, flags, ip, port, secret)));
	}
	return true;
}

std::vector<DcId> DcOptions::CountOptionsDifference(
		const base::flat_map<DcId, std::vector<Endpoint>> &a,
		const base::flat_map<DcId, std::vector<Endpoint>> &b) {
	auto result = std::vector<DcId>();
	const auto find = [](
			const std::vector<Endpoint> &where,
			const Endpoint &what) {
		for (const auto &endpoint : where) {
			if (endpoint.ip == what.ip && endpoint.port == what.port) {
				return true;
			}
		}
		return false;
	};
	const auto equal = [&](
			const std::vector<Endpoint> &m,
			const std::vector<Endpoint> &n) {
		if (m.size() != n.size()) {
			return false;
		}
		for (const auto &endpoint : m) {
			if (!find(n, endpoint)) {
				return false;
			}
		}
		return true;
	};

	auto i = begin(a);
	auto j = begin(b);
	const auto max = std::numeric_limits<DcId>::max();
	while (i != end(a) || j != end(b)) {
		const auto aId = (i == end(a)) ? max : i->first;
		const auto bId = (j == end(b)) ? max : j->first;
		if (aId < bId) {
			result.push_back(aId);
			++i;
		} else if (bId < aId) {
			result.push_back(bId);
			++j;
		} else {
			if (!equal(i->second, j->second)) {
				result.push_back(aId);
			}
			++i;
			++j;
		}
	}
	return result;
}

QByteArray DcOptions::serialize() const {
	if (_immutable) {
		// Don't write the overriden options to our settings.
		return DcOptions(_environment).serialize();
	}

	ReadLocker lock(this);

	auto size = sizeof(qint32);

	// Dc options.
	auto optionsCount = 0;
	size += sizeof(qint32);
	for (const auto &item : _data) {
		if (isTemporaryDcId(item.first)) {
			continue;
		}
		for (const auto &endpoint : item.second) {
			++optionsCount;
			// id + flags + port
			size += sizeof(qint32) + sizeof(qint32) + sizeof(qint32);
			size += sizeof(qint32) + endpoint.ip.size();
			size += sizeof(qint32) + endpoint.secret.size();
		}
	}

	// CDN public keys.
	auto count = 0;
	for (auto &keysInDc : _cdnPublicKeys) {
		count += keysInDc.second.size();
	}
	struct SerializedPublicKey {
		DcId dcId;
		bytes::vector n;
		bytes::vector e;
	};
	std::vector<SerializedPublicKey> publicKeys;
	publicKeys.reserve(count);
	size += sizeof(qint32);
	for (const auto &keysInDc : _cdnPublicKeys) {
		for (const auto &entry : keysInDc.second) {
			publicKeys.push_back({
				keysInDc.first,
				entry.second.getN(),
				entry.second.getE()
			});
			size += sizeof(qint32)
				+ Serialize::bytesSize(publicKeys.back().n)
				+ Serialize::bytesSize(publicKeys.back().e);
		}
	}

	auto result = QByteArray();
	result.reserve(size);
	{
		QDataStream stream(&result, QIODevice::WriteOnly);
		stream.setVersion(QDataStream::Qt_5_1);
		stream << qint32(-kVersion);

		// Dc options.
		stream << qint32(optionsCount);
		for (const auto &item : _data) {
			if (isTemporaryDcId(item.first)) {
				continue;
			}
			for (const auto &endpoint : item.second) {
				stream << qint32(endpoint.id)
					<< qint32(endpoint.flags)
					<< qint32(endpoint.port)
					<< qint32(endpoint.ip.size());
				stream.writeRawData(endpoint.ip.data(), endpoint.ip.size());
				stream << qint32(endpoint.secret.size());
				stream.writeRawData(
					reinterpret_cast<const char*>(endpoint.secret.data()),
					endpoint.secret.size());
			}
		}

		// CDN public keys.
		stream << qint32(publicKeys.size());
		for (auto &key : publicKeys) {
			stream << qint32(key.dcId)
				<< Serialize::bytes(key.n)
				<< Serialize::bytes(key.e);
		}
	}
	return result;
}

bool DcOptions::constructFromSerialized(const QByteArray &serialized) {
	QDataStream stream(serialized);
	stream.setVersion(QDataStream::Qt_5_1);

	auto minusVersion = qint32(0);
	stream >> minusVersion;
	const auto version = (minusVersion < 0) ? (-minusVersion) : 0;

	auto count = qint32(0);
	if (version > 0) {
		stream >> count;
	} else {
		count = minusVersion;
	}
	if (stream.status() != QDataStream::Ok) {
		LOG(("MTP Error: Bad data for DcOptions::constructFromSerialized()"));
		return false;
	}

	WriteLocker lock(this);
	_data.clear();
	for (auto i = 0; i != count; ++i) {
		qint32 id = 0, flags = 0, port = 0, ipSize = 0;
		stream >> id >> flags >> port >> ipSize;

		// https://stackoverflow.com/questions/1076714/max-length-for-client-ip-address
		constexpr auto kMaxIpSize = 45;
		if (ipSize <= 0 || ipSize > kMaxIpSize) {
			LOG(("MTP Error: Bad data inside DcOptions::constructFromSerialized()"));
			return false;
		}

		auto ip = std::string(ipSize, ' ');
		stream.readRawData(ip.data(), ipSize);

		constexpr auto kMaxSecretSize = 32;
		auto secret = bytes::vector();
		if (version > 0) {
			auto secretSize = qint32(0);
			stream >> secretSize;
			if (secretSize < 0 || secretSize > kMaxSecretSize) {
				LOG(("MTP Error: Bad data inside DcOptions::constructFromSerialized()"));
				return false;
			} else if (secretSize > 0) {
				secret.resize(secretSize);
				stream.readRawData(
					reinterpret_cast<char*>(secret.data()),
					secretSize);
			}
		}

		if (stream.status() != QDataStream::Ok) {
			LOG(("MTP Error: Bad data inside DcOptions::constructFromSerialized()"));
			return false;
		}

		applyOneGuarded(
			DcId(id),
			Flags::from_raw(flags),
			ip,
			port,
			secret);
	}

	// Read CDN config
	if (!stream.atEnd() && version > 1) {
		auto count = qint32(0);
		stream >> count;
		if (stream.status() != QDataStream::Ok) {
			LOG(("MTP Error: Bad data for CDN config in DcOptions::constructFromSerialized()"));
			return false;
		}

		for (auto i = 0; i != count; ++i) {
			qint32 dcId = 0;
			bytes::vector n, e;
			stream >> dcId >> Serialize::bytes(n) >> Serialize::bytes(e);
			if (stream.status() != QDataStream::Ok) {
				LOG(("MTP Error: Bad data for CDN config inside DcOptions::constructFromSerialized()"));
				return false;
			}

			auto key = RSAPublicKey(n, e);
			if (key.valid()) {
				_cdnPublicKeys[dcId].emplace(key.fingerprint(), std::move(key));
			} else {
				LOG(("MTP Error: Could not read valid CDN public key."));
				return false;
			}
		}
	}

	// RespeGram: saved dc_options may hold an old server address, keep the
	// reserve IPs (and the resolved one, if any) as parallel candidates.
	const auto resolved = ResolvedRespeGramServerIp();
	if (!resolved.empty()) {
		ReplaceRespeGramServerIp(_data, resolved);
	}
	AddRespeGramFallbackIps(_data);
	return true;
}

rpl::producer<DcId> DcOptions::changed() const {
	return _changed.events();
}

rpl::producer<> DcOptions::cdnConfigChanged() const {
	return _cdnConfigChanged.events();
}

std::vector<DcId> DcOptions::configEnumDcIds() const {
	auto result = std::vector<DcId>();
	{
		ReadLocker lock(this);
		result.reserve(_data.size());
		for (auto &item : _data) {
			const auto dcId = item.first;
			Assert(!item.second.empty());
			if (!isCdnDc(item.second.front().flags)
				&& !isTemporaryDcId(dcId)) {
				result.push_back(dcId);
			}
		}
	}
	ranges::sort(result);
	return result;
}

DcType DcOptions::dcType(ShiftedDcId shiftedDcId) const {
	if (isTemporaryDcId(shiftedDcId)) {
		return DcType::Temporary;
	}
	ReadLocker lock(this);
	if (_cdnDcIds.find(BareDcId(shiftedDcId)) != _cdnDcIds.cend()) {
		return DcType::Cdn;
	}
	const auto dcId = BareDcId(shiftedDcId);
	if (isMediaClusterDcId(shiftedDcId) && hasMediaOnlyOptionsFor(dcId)) {
		return DcType::MediaCluster;
	}
	return DcType::Regular;
}

void DcOptions::setCDNConfig(const MTPDcdnConfig &config) {
	WriteLocker lock(this);
	_cdnPublicKeys.clear();
	for (const auto &key : config.vpublic_keys().v) {
		key.match([&](const MTPDcdnPublicKey &data) {
			const auto keyBytes = bytes::make_span(data.vpublic_key().v);
			auto key = RSAPublicKey(keyBytes);
			if (key.valid()) {
				_cdnPublicKeys[data.vdc_id().v].emplace(
					key.fingerprint(),
					std::move(key));
			} else {
				LOG(("MTP Error: could not read this public RSA key:"));
				LOG((qs(data.vpublic_key())));
			}
		});
	}
	lock.unlock();

	_cdnConfigChanged.fire({});
}

bool DcOptions::hasCDNKeysForDc(DcId dcId) const {
	ReadLocker lock(this);
	return _cdnPublicKeys.find(dcId) != _cdnPublicKeys.cend();
}

RSAPublicKey DcOptions::getDcRSAKey(
		DcId dcId,
		const QVector<MTPlong> &fingerprints) const {
	const auto findKey = [&](
			const base::flat_map<uint64, RSAPublicKey> &keys) {
		for (const auto &fingerprint : fingerprints) {
			const auto it = keys.find(static_cast<uint64>(fingerprint.v));
			if (it != keys.cend()) {
				return it->second;
			}
		}
		return RSAPublicKey();
	};
	{
		ReadLocker lock(this);
		const auto it = _cdnPublicKeys.find(dcId);
		if (it != _cdnPublicKeys.cend()) {
			return findKey(it->second);
		}
	}
	return findKey(_publicKeys);
}

auto DcOptions::lookup(
		DcId dcId,
		DcType type,
		bool throughProxy) const -> Variants {
	using Flag = Flag;
	auto result = Variants();

	ReadLocker lock(this);
	const auto i = _data.find(dcId);
	if (i == end(_data)) {
		return result;
	}
	for (const auto &endpoint : i->second) {
		const auto flags = endpoint.flags;
		if (type == DcType::Cdn && !(flags & Flag::f_cdn)) {
			continue;
		} else if (type != DcType::MediaCluster
			&& (flags & Flag::f_media_only)) {
			continue;
		} else if (!ValidateSecret(endpoint.secret)) {
			continue;
		}
		const auto address = (flags & Flag::f_ipv6)
			? Variants::IPv6
			: Variants::IPv4;
		result.data[address][Variants::Tcp].push_back(endpoint);
		if (!(flags & (Flag::f_tcpo_only | Flag::f_secret))) {
			result.data[address][Variants::Http].push_back(endpoint);
		}
	}
	if (type == DcType::MediaCluster) {
		FilterIfHasWithFlag(result, Flag::f_media_only);
	}
	if (throughProxy) {
		FilterIfHasWithFlag(result, Flag::f_static);
	}
	return result;
}

bool DcOptions::hasMediaOnlyOptionsFor(DcId dcId) const {
	ReadLocker lock(this);
	const auto i = _data.find(dcId);
	if (i == end(_data)) {
		return false;
	}
	for (const auto &endpoint : i->second) {
		const auto flags = endpoint.flags;
		if (flags & Flag::f_media_only) {
			return true;
		}
	}
	return false;
}

void DcOptions::FilterIfHasWithFlag(Variants &variants, Flag flag) {
	const auto is = [&](const Endpoint &endpoint) {
		return (endpoint.flags & flag) != 0;
	};
	const auto has = [&](const std::vector<Endpoint> &list) {
		return ranges::any_of(list, is);
	};
	for (auto &byAddress : variants.data) {
		for (auto &list : byAddress) {
			if (has(list)) {
				list = ranges::views::all(
					list
				) | ranges::views::filter(
					is
				) | ranges::to_vector;
			}
		}
	}
}

void DcOptions::computeCdnDcIds() {
	_cdnDcIds.clear();
	for (auto &item : _data) {
		Assert(!item.second.empty());
		if (item.second.front().flags & Flag::f_cdn) {
			_cdnDcIds.insert(BareDcId(item.first));
		}
	}
}

bool DcOptions::loadFromFile(const QString &path) {
	QVector<MTPDcOption> options;

	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) {
		LOG(("MTP Error: could not read '%1'").arg(path));
		return false;
	}
	QTextStream stream(&f);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
	stream.setCodec("UTF-8");
#endif // Qt < 6.0.0
	while (!stream.atEnd()) {
		static const auto RegExp = QRegularExpression(R"(\s)");
		auto line = stream.readLine();
		auto components = line.split(RegExp, Qt::SkipEmptyParts);
		if (components.isEmpty() || components[0].startsWith('#')) {
			continue;
		}

		auto error = [line] {
			LOG(("MTP Error: in .tdesktop-endpoints expected 'dcId host port [tcpo_only] [media_only]', got '%1'").arg(line));
			return false;
		};
		if (components.size() < 3) {
			return error();
		}
		auto dcId = components[0].toInt();
		auto ip = components[1];
		auto port = components[2].toInt();
		auto host = QHostAddress();
		if (dcId <= 0 || dcId >= kDcShift || !host.setAddress(ip) || port <= 0) {
			return error();
		}
		auto flags = Flags(0);
		if (host.protocol() == QAbstractSocket::IPv6Protocol) {
			flags |= Flag::f_ipv6;
		}
		for (auto &option : components.mid(3)) {
			if (option.startsWith('#')) {
				break;
			} else if (option == u"tcpo_only"_q) {
				flags |= Flag::f_tcpo_only;
			} else if (option == u"media_only"_q) {
				flags |= Flag::f_media_only;
			} else {
				return error();
			}
		}
		options.push_back(MTP_dcOption(
			MTP_flags(flags),
			MTP_int(dcId),
			MTP_string(ip),
			MTP_int(port),
			MTPbytes()));
	}
	if (options.isEmpty()) {
		LOG(("MTP Error: in .tdesktop-endpoints expected at least one endpoint being provided."));
		return false;
	}

	_immutable = false;
	setFromList(MTP_vector<MTPDcOption>(options));
	_immutable = true;

	return true;
}

bool DcOptions::writeToFile(const QString &path) const {
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly)) {
		return false;
	}
	QTextStream stream(&f);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
	stream.setCodec("UTF-8");
#endif // Qt < 6.0.0

	ReadLocker lock(this);
	for (const auto &item : _data) {
		for (const auto &option : item.second) {
			stream
				<< option.id
				<< ' '
				<< QString::fromStdString(option.ip)
				<< ' ' << option.port;
			if (option.flags & Flag::f_tcpo_only) {
				stream << " tcpo_only";
			}
			if (option.flags & Flag::f_media_only) {
				stream << " media_only";
			}
			stream << '\n';
		}
	}
	return true;
}

} // namespace MTP
