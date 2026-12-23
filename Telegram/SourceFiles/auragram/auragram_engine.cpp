/*
This file is part of AuraGram Desktop (fork of Telegram Desktop).
Maintained by @wmashr (https://github.com/wmashr/auragram-desktop).
GNU GPL v2+ license.
*/
#include "auragram/auragram_engine.h"

#include "base/unixtime.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_peer.h"
#include "data/data_user.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/view/history_view_element.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QStandardPaths>
#include <QtCore/QTextStream>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

namespace AuraGram {
namespace {

constexpr qint64 kCooldown24hSeconds = 24LL * 3600LL;
constexpr qint64 kCooldown48hSeconds = 48LL * 3600LL;
constexpr int kAuditMessageSampleLimit = 10;

[[nodiscard]] qint64 NowEpoch() {
	const auto t = static_cast<qint64>(base::unixtime::now());
	if (t > 1700000000LL) {
		return t;
	}
	return QDateTime::currentSecsSinceEpoch();
}

[[nodiscard]] QNetworkAccessManager &SharedNetwork() {
	static QNetworkAccessManager manager;
	return manager;
}

[[nodiscard]] QStringList CollectLatestMessages(History *history, int limit) {
	QStringList messages;
	if (!history) {
		return messages;
	}
	for (auto bit = history->blocks.rbegin();
			bit != history->blocks.rend() && messages.size() < limit;
			++bit) {
		const auto &block = *bit;
		for (auto mit = block->messages.rbegin();
				mit != block->messages.rend() && messages.size() < limit;
				++mit) {
			const auto item = (*mit)->data();
			if (!item) {
				continue;
			}
			const auto text = item->originalText().text.trimmed();
			if (!text.isEmpty()) {
				messages.append(text.left(280));
			}
		}
	}
	return messages;
}

} // namespace

Engine &Engine::Instance() {
	static Engine instance;
	return instance;
}

Engine::Engine() {
	load();
	loadEducationKeywords();
}

QString Engine::configFilePath() const {
	const auto dir = QStandardPaths::writableLocation(
		QStandardPaths::AppDataLocation);
	QDir().mkpath(dir);
	return dir + u"/auragram_shield.json"_q;
}

qint64 Engine::PeerKey(PeerId peerId) {
	return static_cast<qint64>(peerId.value);
}

QString Engine::HashSecretCode(const QString &raw) {
	const auto normalized = raw.trimmed();
	if (normalized.isEmpty()) {
		return QString();
	}
	const auto digest = QCryptographicHash::hash(
		(u"auragram_vault_v1:"_q + normalized).toUtf8(),
		QCryptographicHash::Sha256);
	return QString::fromLatin1(digest.toHex());
}

void Engine::load() {
	QFile file(configFilePath());
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}
	const auto doc = QJsonDocument::fromJson(file.readAll());
	if (!doc.isObject()) {
		return;
	}
	const auto obj = doc.object();
	_hideSponsoredMessages = obj.value(u"hideSponsoredMessages"_q).toBool(true);
	_hidePremiumUpsells = obj.value(u"hidePremiumUpsells"_q).toBool(true);
	_hidePhoneNumber = obj.value(u"hidePhoneNumber"_q).toBool(true);
	_hideTypingStatus = obj.value(u"hideTypingStatus"_q).toBool(false);
	_hideAllChatsTab = obj.value(u"hideAllChatsTab"_q).toBool(false);
	_folderIconsOnly = obj.value(u"folderIconsOnly"_q).toBool(false);
	_unlimitedPins = obj.value(u"unlimitedPins"_q).toBool(true);
	_geminiApiKey = obj.value(u"geminiApiKey"_q).toString();
	_vaultSecretCodeHash = obj.value(u"vaultSecretCodeHash"_q).toString();

	const auto vaultedObj = obj.value(u"vaultedChats"_q).toObject();
	for (auto it = vaultedObj.begin(); it != vaultedObj.end(); ++it) {
		bool ok = false;
		const auto id = it.key().toLongLong(&ok);
		if (ok) {
			_vaultedChats.insert(id, it.value().toString());
		}
	}

	const auto trustedArr = obj.value(u"trustedGroups"_q).toArray();
	for (const auto &v : trustedArr) {
		const auto item = v.toObject();
		TrustedGroupInfo info;
		info.peerId = item.value(u"peerId"_q).toVariant().toLongLong();
		info.title = item.value(u"title"_q).toString();
		info.reason = item.value(u"reason"_q).toString();
		if (info.peerId != 0) {
			_trustedGroups.insert(info.peerId, info);
		}
	}

	const auto cooldownArr = obj.value(u"cooldowns"_q).toArray();
	for (const auto &v : cooldownArr) {
		const auto item = v.toObject();
		CooldownInfo info;
		info.peerId = item.value(u"peerId"_q).toVariant().toLongLong();
		info.title = item.value(u"title"_q).toString();
		info.unlockAt = item.value(u"unlockAt"_q).toVariant().toLongLong();
		info.isFallback48h = item.value(u"isFallback48h"_q).toBool(false);
		if (info.peerId != 0) {
			_cooldowns.insert(info.peerId, info);
		}
	}

	const auto restrictedArr = obj.value(u"restrictedGroups"_q).toArray();
	for (const auto &v : restrictedArr) {
		const auto item = v.toObject();
		RestrictedGroupInfo info;
		info.peerId = item.value(u"peerId"_q).toVariant().toLongLong();
		info.title = item.value(u"title"_q).toString();
		info.reason = item.value(u"reason"_q).toString();
		if (info.peerId != 0) {
			_restrictedGroups.insert(info.peerId, info);
		}
	}
}

void Engine::save() const {
	QJsonObject obj;
	obj.insert(u"hideSponsoredMessages"_q, _hideSponsoredMessages);
	obj.insert(u"hidePremiumUpsells"_q, _hidePremiumUpsells);
	obj.insert(u"hidePhoneNumber"_q, _hidePhoneNumber);
	obj.insert(u"hideTypingStatus"_q, _hideTypingStatus);
	obj.insert(u"hideAllChatsTab"_q, _hideAllChatsTab);
	obj.insert(u"folderIconsOnly"_q, _folderIconsOnly);
	obj.insert(u"unlimitedPins"_q, _unlimitedPins);
	obj.insert(u"geminiApiKey"_q, _geminiApiKey);
	obj.insert(u"vaultSecretCodeHash"_q, _vaultSecretCodeHash);

	QJsonObject vaultedObj;
	for (auto it = _vaultedChats.cbegin(); it != _vaultedChats.cend(); ++it) {
		vaultedObj.insert(QString::number(it.key()), it.value());
	}
	obj.insert(u"vaultedChats"_q, vaultedObj);

	QJsonArray trustedArr;
	for (const auto &info : _trustedGroups) {
		QJsonObject item;
		item.insert(u"peerId"_q, QString::number(info.peerId));
		item.insert(u"title"_q, info.title);
		item.insert(u"reason"_q, info.reason);
		trustedArr.append(item);
	}
	obj.insert(u"trustedGroups"_q, trustedArr);

	QJsonArray cooldownArr;
	for (const auto &info : _cooldowns) {
		QJsonObject item;
		item.insert(u"peerId"_q, QString::number(info.peerId));
		item.insert(u"title"_q, info.title);
		item.insert(u"unlockAt"_q, QString::number(info.unlockAt));
		item.insert(u"isFallback48h"_q, info.isFallback48h);
		cooldownArr.append(item);
	}
	obj.insert(u"cooldowns"_q, cooldownArr);

	QJsonArray restrictedArr;
	for (const auto &info : _restrictedGroups) {
		QJsonObject item;
		item.insert(u"peerId"_q, QString::number(info.peerId));
		item.insert(u"title"_q, info.title);
		item.insert(u"reason"_q, info.reason);
		restrictedArr.append(item);
	}
	obj.insert(u"restrictedGroups"_q, restrictedArr);

	QFile file(configFilePath());
	if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
	}
}

void Engine::loadEducationKeywords() {
	if (_eduLoaded) {
		return;
	}
	_eduLoaded = true;
	QFile file(u":/gui/auragram/edu_keywords.txt"_q);
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		return;
	}
	QTextStream in(&file);
	while (!in.atEnd()) {
		const auto line = in.readLine().trimmed().toLower();
		if (line.size() >= 3 && !line.startsWith(u'#')) {
			_eduKeywords.insert(line);
		}
	}
}

int Engine::educationKeywordCount() const {
	return static_cast<int>(_eduKeywords.size());
}

bool Engine::hideSponsoredMessages() const { return _hideSponsoredMessages; }
void Engine::setHideSponsoredMessages(bool value) {
	_hideSponsoredMessages = value;
	save();
}

bool Engine::hidePremiumUpsells() const { return _hidePremiumUpsells; }
void Engine::setHidePremiumUpsells(bool value) {
	_hidePremiumUpsells = value;
	save();
}

bool Engine::hidePhoneNumber() const { return _hidePhoneNumber; }
void Engine::setHidePhoneNumber(bool value) {
	_hidePhoneNumber = value;
	save();
}

bool Engine::hideTypingStatus() const { return _hideTypingStatus; }
void Engine::setHideTypingStatus(bool value) {
	_hideTypingStatus = value;
	save();
}

bool Engine::hideAllChatsTab() const { return _hideAllChatsTab; }
void Engine::setHideAllChatsTab(bool value) {
	_hideAllChatsTab = value;
	save();
}

bool Engine::folderIconsOnly() const { return _folderIconsOnly; }
void Engine::setFolderIconsOnly(bool value) {
	_folderIconsOnly = value;
	save();
}

bool Engine::unlimitedPins() const { return _unlimitedPins; }
void Engine::setUnlimitedPins(bool value) {
	_unlimitedPins = value;
	save();
}

QString Engine::geminiApiKey() const { return _geminiApiKey; }
void Engine::setGeminiApiKey(const QString &key) {
	_geminiApiKey = key.trimmed();
	save();
}
bool Engine::hasGeminiApiKey() const {
	return !_geminiApiKey.trimmed().isEmpty();
}

bool Engine::isVaulted(PeerId peerId) const {
	return _vaultedChats.contains(PeerKey(peerId));
}

void Engine::setVaulted(PeerId peerId, const QString &title, bool vaulted) {
	const auto key = PeerKey(peerId);
	if (vaulted) {
		_vaultedChats.insert(key, title.isEmpty() ? u"Hidden Chat"_q : title);
	} else {
		_vaultedChats.remove(key);
	}
	save();
}

QMap<qint64, QString> Engine::vaultedChats() const {
	return _vaultedChats;
}

bool Engine::hasVaultSecretCode() const {
	return !_vaultSecretCodeHash.isEmpty();
}

void Engine::setVaultSecretCode(const QString &rawCode) {
	_vaultSecretCodeHash = HashSecretCode(rawCode);
	save();
}

void Engine::clearVaultSecretCode() {
	_vaultSecretCodeHash.clear();
	save();
}

bool Engine::matchesVaultSecretCode(const QString &input) const {
	if (_vaultSecretCodeHash.isEmpty()) {
		return false;
	}
	const auto trimmed = input.trimmed();
	if (trimmed.isEmpty()) {
		return false;
	}
	return HashSecretCode(trimmed) == _vaultSecretCodeHash;
}

bool Engine::isPeerTrusted(PeerId peerId) const {
	const auto key = PeerKey(peerId);
	if (_restrictedGroups.contains(key)) {
		return false;
	}
	if (_trustedGroups.contains(key)) {
		return true;
	}
	const auto it = _cooldowns.constFind(key);
	if (it != _cooldowns.cend() && NowEpoch() >= it->unlockAt) {
		return true;
	}
	return false;
}

bool Engine::isPeerRestricted(PeerId peerId) const {
	return _restrictedGroups.contains(PeerKey(peerId));
}

qint64 Engine::remainingCooldownSeconds(PeerId peerId) const {
	const auto it = _cooldowns.constFind(PeerKey(peerId));
	if (it == _cooldowns.cend()) {
		return 0;
	}
	const auto rem = it->unlockAt - NowEpoch();
	return rem > 0 ? rem : 0;
}

bool Engine::isFallback48hCooldown(PeerId peerId) const {
	const auto it = _cooldowns.constFind(PeerKey(peerId));
	return (it != _cooldowns.cend()) && it->isFallback48h;
}

bool Engine::shouldPauseMedia(not_null<PeerData*> peer) const {
	// 1-on-1 DMs and Saved Messages stay 100% normal & private.
	if (peer->isUser()) {
		return false;
	}
	if (isPeerRestricted(peer->id)) {
		return true;
	}
	return !isPeerTrusted(peer->id);
}

QList<CooldownInfo> Engine::pendingCooldowns() const {
	QList<CooldownInfo> list;
	const auto now = NowEpoch();
	for (const auto &info : _cooldowns) {
		if (info.unlockAt > now && !_restrictedGroups.contains(info.peerId)) {
			list.append(info);
		}
	}
	return list;
}

QList<TrustedGroupInfo> Engine::trustedGroups() const {
	QList<TrustedGroupInfo> list = _trustedGroups.values();
	const auto now = NowEpoch();
	for (const auto &cd : _cooldowns) {
		if (cd.unlockAt <= now
				&& !_trustedGroups.contains(cd.peerId)
				&& !_restrictedGroups.contains(cd.peerId)) {
			list.append(TrustedGroupInfo{
				cd.peerId,
				cd.title,
				cd.isFallback48h ? u"48h fallback verified"_q : u"24h AI verified"_q,
			});
		}
	}
	return list;
}

QList<RestrictedGroupInfo> Engine::restrictedGroups() const {
	return _restrictedGroups.values();
}

void Engine::revokeTrust(qint64 peerId) {
	_trustedGroups.remove(peerId);
	_cooldowns.remove(peerId);
	save();
}

void Engine::clearRestricted(qint64 peerId) {
	_restrictedGroups.remove(peerId);
	save();
}

bool Engine::containsRestrictedKeyword(const QString &text) const {
	if (text.trimmed().isEmpty()) {
		return false;
	}
	const auto lower = text.toLower();
	static const QStringList kWholeWords = {
		u"nsfw"_q, u"hentai"_q, u"onlyfans"_q, u"pornhub"_q, u"xvideos"_q,
		u"xnxx"_q, u"brazzers"_q, u"chaturbate"_q, u"stripchat"_q, u"camgirl"_q,
		u"nudes"_q, u"nude"_q, u"explicit"_q, u"erotica"_q, u"erotic"_q,
		u"fetish"_q, u"bdsm"_q, u"milf"_q, u"incest"_q, u"blowjob"_q,
		u"handjob"_q, u"threesome"_q, u"gangbang"_q, u"orgasm"_q, u"escort"_q,
		u"hookup"_q, u"sextape"_q, u"sexting"_q, u"upskirt"_q, u"lingerie"_q,
		u"bikini"_q, u"boobs"_q, u"pussy"_q, u"cock"_q, u"dick"_q,
		u"slut"_q, u"whore"_q, u"playboy"_q, u"bhabhi"_q, u"desisex"_q,
		u"xxx"_q, u"18+"_q, u"adult"_q, u"porn"_q, u"porno"_q,
	};
	static const QRegularExpression kTokenSplit(u"[^a-z0-9+]+ "_q.trimmed());
	const auto tokens = lower.split(kTokenSplit, Qt::SkipEmptyParts);
	for (const auto &tok : tokens) {
		if (kWholeWords.contains(tok)) {
			return true;
		}
	}
	static const QStringList kLongExplicit = {
		u"onlyfans"_q, u"pornhub"_q, u"xvideos"_q, u"brazzers"_q,
		u"chaturbate"_q, u"stripchat"_q, u"sextape"_q, u"gangbang"_q,
		u"blowjob"_q, u"hentai"_q,
	};
	QString compact = lower;
	compact.remove(QRegularExpression(u"[^a-z0-9]"_q));
	for (const auto &term : kLongExplicit) {
		if (compact.contains(term)) {
			return true;
		}
	}
	return false;
}

bool Engine::matchesEducationCommunity(
		const QString &title,
		const QString &username,
		const QStringList &sampleMessages) const {
	QString combined = (title + u" "_q + username + u" "_q
		+ sampleMessages.join(u" "_q)).toLower();
	if (containsRestrictedKeyword(combined)) {
		return false;
	}
	static const QRegularExpression kStrongEdu(
		u"\\b(revision|paper\\s*class|past\\s*paper|marking\\s*scheme|combined\\s*maths|physics|chemistry|biology|ict|al\\s*202[4-9]|a/l|202[5-9]\\s*(al|revision|theory|paper)|tuition|syllabus|model\\s*paper|mcq|essay\\s*class|lecture\\s*notes)\\b"_q);
	if (kStrongEdu.match(combined).hasMatch()) {
		return true;
	}
	if (_eduKeywords.isEmpty()) {
		return false;
	}
	static const QRegularExpression kWordSplit(u"[^a-z0-9]+ "_q.trimmed());
	const auto words = combined.split(kWordSplit, Qt::SkipEmptyParts);
	QSet<QString> matched;
	for (int i = 0; i < words.size(); ++i) {
		if (words[i].size() >= 4 && _eduKeywords.contains(words[i])) {
			matched.insert(words[i]);
		}
		if (i + 1 < words.size()) {
			const auto bi = words[i] + u" "_q + words[i + 1];
			if (_eduKeywords.contains(bi)) {
				matched.insert(bi);
			}
		}
		if (matched.size() >= 2) {
			return true;
		}
	}
	return false;
}

void Engine::finalizeAiFallback(
		qint64 peerKey,
		const QString &title,
		const QString &username,
		const QStringList &messages,
		const QString &aiError,
		std::function<void(AuditOutcome, QString)> callback) {
	if (matchesEducationCommunity(title, username, messages)) {
		_restrictedGroups.remove(peerKey);
		_cooldowns.remove(peerKey);
		_trustedGroups.insert(peerKey, TrustedGroupInfo{
			peerKey,
			title,
			u"Offline STEM / Education auto-approved"_q,
		});
		save();
		if (callback) {
			callback(
				AuditOutcome::EduAutoApproved,
				u"AI unavailable (%1). Matched verified STEM / Revision education keywords — media unlocked immediately!"_q.arg(aiError));
		}
		return;
	}

	const auto unlockAt = NowEpoch() + kCooldown48hSeconds;
	_restrictedGroups.remove(peerKey);
	_cooldowns.insert(peerKey, CooldownInfo{
		peerKey,
		title,
		unlockAt,
		true,
	});
	save();
	if (callback) {
		callback(
			AuditOutcome::Fallback48h,
			u"AI unavailable (%1). No restricted terms detected — 48-hour safety cooldown activated."_q.arg(aiError));
	}
}

void Engine::runGroupTrustAudit(
		not_null<PeerData*> peer,
		History *history,
		std::function<void(AuditOutcome, QString)> callback) {
	const auto peerKey = PeerKey(peer->id);
	const auto title = peer->name();
	const auto username = peer->username();
	const auto messages = CollectLatestMessages(history, kAuditMessageSampleLimit);

	const auto localCheckText = title + u" "_q + username + u" "_q
		+ messages.join(u"\n"_q);
	if (containsRestrictedKeyword(localCheckText)) {
		_trustedGroups.remove(peerKey);
		_cooldowns.remove(peerKey);
		_restrictedGroups.insert(peerKey, RestrictedGroupInfo{
			peerKey,
			title,
			u"Flagged by Family-Safe local filter"_q,
		});
		save();
		if (callback) {
			callback(
				AuditOutcome::Restricted,
				u"This community did not pass AuraGram's Family-Safe check. You can re-check later in Settings -> AuraGram Shield."_q);
		}
		return;
	}

	if (!hasGeminiApiKey()) {
		finalizeAiFallback(
			peerKey,
			title,
			username,
			messages,
			u"No Gemini API key configured"_q,
			std::move(callback));
		return;
	}

	QString prompt = u"You are a strict family-safe community moderator. Review the group metadata and latest messages below. Reply ONLY with SAFE or UNSAFE on line 1, followed by a brief 1-sentence reason. Mark UNSAFE if the group shares explicit, adult, suggestive, or age-restricted media. Educational, STEM, news, coding, family, and general study communities are SAFE.\n\n"_q;
	prompt += u"Group Title: "_q + title + u"\n"_q;
	if (!username.isEmpty()) {
		prompt += u"Username: @"_q + username + u"\n"_q;
	}
	prompt += u"Latest Messages:\n"_q;
	if (messages.isEmpty()) {
		prompt += u"(No text messages loaded yet)\n"_q;
	} else {
		for (int i = 0; i < messages.size(); ++i) {
			prompt += QString::number(i + 1) + u". "_q + messages[i] + u"\n"_q;
		}
	}

	QJsonObject textPart;
	textPart.insert(u"text"_q, prompt);
	QJsonArray parts;
	parts.append(textPart);
	QJsonObject content;
	content.insert(u"parts"_q, parts);
	QJsonArray contents;
	contents.append(content);
	QJsonObject body;
	body.insert(u"contents"_q, contents);

	const auto url = QUrl(
		u"https://generativelanguage.googleapis.com/v1beta/models/gemini-2.5-flash-lite:generateContent?key="_q
		+ _geminiApiKey);
	QNetworkRequest req(url);
	req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
	req.setTransferTimeout(15000);

	auto *reply = SharedNetwork().post(
		req,
		QJsonDocument(body).toJson(QJsonDocument::Compact));
	QObject::connect(reply, &QNetworkReply::finished, reply, [=]() {
		reply->deleteLater();
		const auto statusCode = reply->attribute(
			QNetworkRequest::HttpStatusCodeAttribute).toInt();
		if (reply->error() != QNetworkReply::NoError || statusCode < 200 || statusCode >= 300) {
			finalizeAiFallback(
				peerKey,
				title,
				username,
				messages,
				u"HTTP %1"_q.arg(statusCode),
				callback);
			return;
		}
		const auto raw = reply->readAll();
		const auto doc = QJsonDocument::fromJson(raw);
		QString verdictText;
		const auto candidates = doc.object().value(u"candidates"_q).toArray();
		if (!candidates.isEmpty()) {
			const auto cParts = candidates.first().toObject()
				.value(u"content"_q).toObject()
				.value(u"parts"_q).toArray();
			if (!cParts.isEmpty()) {
				verdictText = cParts.first().toObject().value(u"text"_q).toString().trimmed();
			}
		}
		if (verdictText.isEmpty()) {
			finalizeAiFallback(
				peerKey,
				title,
				username,
				messages,
				u"Empty AI response"_q,
				callback);
			return;
		}
		const auto upper = verdictText.toUpper();
		if (upper.startsWith(u"UNSAFE"_q) || upper.contains(u"\nUNSAFE"_q)) {
			_trustedGroups.remove(peerKey);
			_cooldowns.remove(peerKey);
			_restrictedGroups.insert(peerKey, RestrictedGroupInfo{
				peerKey,
				title,
				u"Gemini AI flagged as not family-safe"_q,
			});
			save();
			if (callback) {
				callback(
					AuditOutcome::Restricted,
					u"Gemini AI Audit: Community flagged as not family-safe.\n\n"_q + verdictText);
			}
		} else {
			const auto unlockAt = NowEpoch() + kCooldown24hSeconds;
			_restrictedGroups.remove(peerKey);
			_cooldowns.insert(peerKey, CooldownInfo{
				peerKey,
				title,
				unlockAt,
				false,
			});
			save();
			if (callback) {
				callback(
					AuditOutcome::AiSafe24h,
					u"Gemini AI verified the latest 10 messages as family-safe! 24-hour trust cooldown activated."_q);
			}
		}
	});
}

void Engine::translateTextWithGemini(
		const QString &sourceText,
		const QString &targetLanguage,
		std::function<void(bool, QString)> callback) {
	if (!hasGeminiApiKey()) {
		if (callback) {
			callback(
				false,
				u"Add your free Gemini API key in Settings -> AuraGram Shield to enable AI Translation."_q);
		}
		return;
	}
	QJsonObject textPart;
	textPart.insert(
		u"text"_q,
		u"Translate the following message accurately into "_q + targetLanguage
			+ u". Return only the translated text without commentary:\n\n"_q
			+ sourceText);
	QJsonArray parts;
	parts.append(textPart);
	QJsonObject content;
	content.insert(u"parts"_q, parts);
	QJsonArray contents;
	contents.append(content);
	QJsonObject body;
	body.insert(u"contents"_q, contents);

	const auto url = QUrl(
		u"https://generativelanguage.googleapis.com/v1beta/models/gemini-2.5-flash-lite:generateContent?key="_q
		+ _geminiApiKey);
	QNetworkRequest req(url);
	req.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json"_q);
	req.setTransferTimeout(15000);

	auto *reply = SharedNetwork().post(
		req,
		QJsonDocument(body).toJson(QJsonDocument::Compact));
	QObject::connect(reply, &QNetworkReply::finished, reply, [=]() {
		reply->deleteLater();
		const auto statusCode = reply->attribute(
			QNetworkRequest::HttpStatusCodeAttribute).toInt();
		if (reply->error() != QNetworkReply::NoError || statusCode < 200 || statusCode >= 300) {
			if (callback) {
				callback(false, u"Gemini request failed (HTTP %1)."_q.arg(statusCode));
			}
			return;
		}
		const auto doc = QJsonDocument::fromJson(reply->readAll());
		const auto candidates = doc.object().value(u"candidates"_q).toArray();
		QString out;
		if (!candidates.isEmpty()) {
			const auto cParts = candidates.first().toObject()
				.value(u"content"_q).toObject()
				.value(u"parts"_q).toArray();
			if (!cParts.isEmpty()) {
				out = cParts.first().toObject().value(u"text"_q).toString().trimmed();
			}
		}
		if (callback) {
			callback(!out.isEmpty(), out.isEmpty() ? u"Empty translation response."_q : out);
		}
	});
}

QString Engine::FormatDuration(qint64 seconds) {
	if (seconds <= 0) {
		return u"Ready"_q;
	}
	const auto h = seconds / 3600;
	const auto m = (seconds % 3600) / 60;
	if (h > 0) {
		return u"%1h %2m"_q.arg(h).arg(m);
	}
	return u"%1m"_q.arg(std::max<qint64>(1, m));
}

} // namespace AuraGram
